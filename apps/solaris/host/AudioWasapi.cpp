#include "AudioWasapi.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <propidl.h>
#include <propsys.h>

// Windows 7 SDK names; newer headers have them
#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif

namespace arstro
{
namespace solaris_host
{
    namespace
    {
        // the ids spelled out here, so nothing links against libuuid's copies
        const CLSID kEnumeratorClass = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
        const IID kEnumeratorIid = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
        const IID kClientIid = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
        const IID kRenderIid = {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};
        const IID kCaptureIid = {0xC8ADBD64, 0xE71E, 0x48A0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
        const IID kEndpointIid = {0x1BE09788, 0x6894, 0x4089, {0x85, 0x86, 0x9A, 0x2A, 0x6C, 0x26, 0x5A, 0xC5}};
        const PROPERTYKEY kFriendlyName = {{0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 14};

        /** COM joined once per thread that touches a stream; a thread already in another mode is left as it is (the
         *  audio interfaces are free-threaded either way). */
        void joinCom()
        {
            thread_local bool joined = false;
            if (joined) return;
            joined = true;
            (void)CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        }

        template <class T> void release(T *&p)
        {
            if (p) p->Release();
            p = nullptr;
        }

        std::string hr(HRESULT h)
        {
            switch (h)
            {
            case (HRESULT)0x88890004: return "the device was unplugged or disabled";           // AUDCLNT_E_DEVICE_INVALIDATED
            case (HRESULT)0x8889000A: return "the device is in use by another application";    // AUDCLNT_E_DEVICE_IN_USE
            case (HRESULT)0x88890008: return "the device does not take this format";          // AUDCLNT_E_UNSUPPORTED_FORMAT
            case (HRESULT)0x80070490: return "no such device";                                // E_NOTFOUND
            default: break;
            }
            char b[32];
            std::snprintf(b, sizeof b, "error 0x%08lX", (unsigned long)h);
            return b;
        }

        std::wstring wide(const std::string &s)
        {
            if (s.empty()) return std::wstring();
            const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
            std::wstring w((size_t)n, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
            return w;
        }

        std::string narrow(const wchar_t *w)
        {
            if (!w || !*w) return std::string();
            const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
            std::string s((size_t)std::max(0, n - 1), '\0');
            if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
            return s;
        }

        /** The endpoint `id` ("" = the default of `flow`), activated as an audio client. */
        IAudioClient *activate(const std::string &id, EDataFlow flow, std::string &err)
        {
            IMMDeviceEnumerator *en = nullptr;
            HRESULT h = CoCreateInstance(kEnumeratorClass, nullptr, CLSCTX_ALL, kEnumeratorIid, (void **)&en);
            if (FAILED(h)) { err = "cannot reach Windows audio: " + hr(h); return nullptr; }
            IMMDevice *dev = nullptr;
            if (id.empty()) h = en->GetDefaultAudioEndpoint(flow, eConsole, &dev);
            else h = en->GetDevice(wide(id).c_str(), &dev);
            release(en);
            const std::string which = id.empty() ? (flow == eRender ? "the default output" : "the default input") : id;
            if (FAILED(h)) { err = "cannot open " + which + ": " + hr(h); return nullptr; }
            IAudioClient *client = nullptr;
            h = dev->Activate(kClientIid, CLSCTX_ALL, nullptr, (void **)&client);
            release(dev);
            if (FAILED(h)) { err = "cannot open " + which + ": " + hr(h); return nullptr; }
            return client;
        }

        /** Float at `rate` × `channels`, converted by Windows to the device's mix format. */
        bool initialize(IAudioClient *client, int rate, int channels, int bufferFrames, HANDLE event, const std::string &which, std::string &err)
        {
            WAVEFORMATEX wf{};
            wf.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
            wf.nChannels = (WORD)channels;
            wf.nSamplesPerSec = (DWORD)rate;
            wf.wBitsPerSample = 32;
            wf.nBlockAlign = (WORD)(channels * sizeof(float));
            wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;
            // two of the setting's buffers, never under 10 ms (shared mode's own period is about that)
            const double seconds = std::max(0.010, 2.0 * bufferFrames / std::max(1, rate));
            const REFERENCE_TIME duration = (REFERENCE_TIME)(seconds * 1e7);
            const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
            HRESULT h = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, duration, 0, &wf, nullptr);
            if (FAILED(h)) { err = "cannot open " + which + ": " + hr(h); return false; }
            h = client->SetEventHandle(event);
            if (FAILED(h)) { err = "cannot open " + which + ": " + hr(h); return false; }
            return true;
        }

        double streamLatency(IAudioClient *client)
        {
            REFERENCE_TIME t = 0;
            return SUCCEEDED(client->GetStreamLatency(&t)) ? (double)t / 1e7 : 0.0;
        }
    }

    // ── output ──────────────────────────────────────────────────────────────────────────────────

    AudioOutWasapi::~AudioOutWasapi() { close(); }

    void AudioOutWasapi::close()
    {
        if (mClient && mStarted) mClient->Stop();
        mStarted = false;
        release(mRender);
        release(mClient);
        if (mEvent) CloseHandle((HANDLE)mEvent);
        mEvent = nullptr;
    }

    bool AudioOutWasapi::open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err)
    {
        close();
        joinCom();
        mChannels = std::max(1, channels);
        mRate = rate;
        mClient = activate(device, eRender, err);
        if (!mClient) return false;
        mEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        const std::string which = device.empty() ? "the default output" : device;
        if (!initialize(mClient, rate, mChannels, bufferFrames, (HANDLE)mEvent, which, err)) { close(); return false; }
        UINT32 frames = 0;
        HRESULT h = mClient->GetBufferSize(&frames);
        if (SUCCEEDED(h)) h = mClient->GetService(kRenderIid, (void **)&mRender);
        if (FAILED(h)) { err = "cannot open " + which + ": " + hr(h); close(); return false; }
        mBufferFrames = frames;
        mStreamLatency = streamLatency(mClient);
        mXruns.store(0);
        return true;
    }

    bool AudioOutWasapi::write(const float *interleaved, int frames)
    {
        if (!mClient || !mRender || frames <= 0) return false;
        joinCom();
        int done = 0;
        while (done < frames)
        {
            UINT32 padding = 0;
            if (FAILED(mClient->GetCurrentPadding(&padding))) return false; // unplugged: the service reopens
            if (mStarted && padding == 0) mXruns.fetch_add(1); // it ran dry before this block came (R-DEV-5)
            const UINT32 room = mBufferFrames > padding ? mBufferFrames - padding : 0;
            if (room == 0)
            {
                if (!mStarted) { mClient->Start(); mStarted = true; } // full: let it play, then wait for room
                WaitForSingleObject((HANDLE)mEvent, 200);
                continue;
            }
            const UINT32 n = std::min<UINT32>(room, (UINT32)(frames - done));
            BYTE *dst = nullptr;
            if (FAILED(mRender->GetBuffer(n, &dst))) return false;
            std::memcpy(dst, interleaved + (size_t)done * (size_t)mChannels, (size_t)n * (size_t)mChannels * sizeof(float));
            mRender->ReleaseBuffer(n, 0);
            done += (int)n;
        }
        if (!mStarted) { mClient->Start(); mStarted = true; }
        return true;
    }

    double AudioOutWasapi::latency()
    {
        if (!mClient) return 0.0;
        UINT32 padding = 0;
        if (FAILED(mClient->GetCurrentPadding(&padding))) padding = 0;
        return (double)padding / std::max(1, mRate) + mStreamLatency;
    }

    void AudioOutWasapi::flush()
    {
        if (!mClient) return;
        joinCom();
        if (mStarted) mClient->Stop();
        mStarted = false;
        mClient->Reset(); // what was queued is dropped; the next write starts it again
    }

    // ── capture ─────────────────────────────────────────────────────────────────────────────────

    AudioInWasapi::~AudioInWasapi() { close(); }

    void AudioInWasapi::close()
    {
        mRun.store(false);
        if (mEvent) SetEvent((HANDLE)mEvent); // wake the thread now, not at its timeout
        if (mThread.joinable()) mThread.join();
        if (mClient) mClient->Stop();
        release(mCapture);
        release(mClient);
        if (mEvent) CloseHandle((HANDLE)mEvent);
        mEvent = nullptr;
    }

    bool AudioInWasapi::open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err)
    {
        close();
        joinCom();
        mChannels = std::clamp(channels, 1, 2);
        mRate = rate;
        const int buffer = std::max(32, bufferFrames);
        mClient = activate(device, eCapture, err);
        if (!mClient) return false;
        mEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        const std::string which = device.empty() ? "the default input" : device;
        if (!initialize(mClient, rate, mChannels, buffer, (HANDLE)mEvent, which, err)) { close(); return false; }
        HRESULT h = mClient->GetService(kCaptureIid, (void **)&mCapture);
        if (SUCCEEDED(h)) h = mClient->Start();
        if (FAILED(h)) { err = "cannot open " + which + ": " + hr(h); close(); return false; }
        mStreamLatency = streamLatency(mClient);
        mRing.reset(mChannels, std::max(8 * buffer, rate / 2)); // half a second between the device and the player
        mMissed.store(0);
        mRun.store(true);
        mThread = std::thread([this] {
            joinCom();
            std::vector<float> silence;
            while (mRun.load())
            {
                WaitForSingleObject((HANDLE)mEvent, 100);
                UINT32 packet = 0;
                while (mRun.load() && SUCCEEDED(mCapture->GetNextPacketSize(&packet)) && packet > 0)
                {
                    BYTE *data = nullptr;
                    UINT32 n = 0;
                    DWORD flags = 0;
                    if (FAILED(mCapture->GetBuffer(&data, &n, &flags, nullptr, nullptr))) { mRun.store(false); break; }
                    if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) mMissed.fetch_add(n);
                    if (flags & AUDCLNT_BUFFERFLAGS_SILENT)
                    {
                        silence.assign((size_t)n * (size_t)mChannels, 0.0f);
                        mRing.push(silence.data(), (int)n);
                    }
                    else mRing.push(reinterpret_cast<const float *>(data), (int)n);
                    mCapture->ReleaseBuffer(n);
                    mStamp.mark((int)n); // R-DEV-2: when it landed
                }
            }
        });
        return true;
    }

    int AudioInWasapi::read(float *interleaved, int frames)
    {
        const int got = mRing.read(interleaved, frames); // what is missing is silence
        if (got < frames && mRing.xruns() > 0) mMissed.fetch_add(frames - got);
        return got;
    }

    double AudioInWasapi::latency() { return mStreamLatency + (double)mRing.filled() / std::max(1, mRate); }

    // ── the list ────────────────────────────────────────────────────────────────────────────────

    bool listDevicesWasapi(std::vector<solaris::DeviceInfo> &out, std::string &err)
    {
        joinCom();
        IMMDeviceEnumerator *en = nullptr;
        HRESULT h = CoCreateInstance(kEnumeratorClass, nullptr, CLSCTX_ALL, kEnumeratorIid, (void **)&en);
        if (FAILED(h)) { err = "cannot reach Windows audio: " + hr(h); return false; }
        IMMDeviceCollection *all = nullptr;
        h = en->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE, &all);
        release(en);
        if (FAILED(h)) { err = "cannot list Windows audio devices: " + hr(h); return false; }
        UINT count = 0;
        all->GetCount(&count);
        for (UINT i = 0; i < count; ++i)
        {
            IMMDevice *dev = nullptr;
            if (FAILED(all->Item(i, &dev))) continue;
            solaris::DeviceInfo d;
            LPWSTR id = nullptr;
            if (SUCCEEDED(dev->GetId(&id))) { d.id = narrow(id); CoTaskMemFree(id); }
            IMMEndpoint *ep = nullptr;
            EDataFlow flow = eRender;
            if (SUCCEEDED(dev->QueryInterface(kEndpointIid, (void **)&ep))) { ep->GetDataFlow(&flow); release(ep); }
            d.dir = flow == eCapture ? "in" : "out";
            IPropertyStore *props = nullptr;
            if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &props)))
            {
                PROPVARIANT v;
                PropVariantInit(&v);
                if (SUCCEEDED(props->GetValue(kFriendlyName, &v)) && v.vt == VT_LPWSTR) d.name = narrow(v.pwszVal);
                PropVariantClear(&v);
                release(props);
            }
            IAudioClient *client = nullptr;
            if (SUCCEEDED(dev->Activate(kClientIid, CLSCTX_ALL, nullptr, (void **)&client)))
            {
                WAVEFORMATEX *mix = nullptr;
                if (SUCCEEDED(client->GetMixFormat(&mix)) && mix)
                {
                    d.channels = mix->nChannels;
                    d.rate = (int)mix->nSamplesPerSec;
                    CoTaskMemFree(mix);
                }
                release(client);
            }
            release(dev);
            if (d.name.empty()) d.name = d.id;
            if (!d.id.empty()) out.push_back(d);
        }
        release(all);
        return true;
    }
}
}
