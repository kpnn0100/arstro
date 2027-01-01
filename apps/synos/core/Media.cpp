#include "Media.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace arstro
{
namespace shell
{
    namespace
    {
        const char *const kDot = " \xC2\xB7 ";

        std::string fmt(const char *f, double v)
        {
            char b[48];
            std::snprintf(b, sizeof b, f, v);
            return b;
        }
        std::string kilo(double hz) { return fmt("%.4g", hz / 1000.0); }  // 48, 44.1

        bool missing(const ServiceState &s, const char *program, CardText &out)
        {
            if (s.running && s.available) return false;
            out.quiet = true;
            out.value = s.running ? "Not available" : "Not running";
            out.detail = s.running ? s.reason : program;
            return true;
        }
    }

    std::string elapsedText(double seconds)
    {
        const long t = (long)std::clamp(seconds, 0.0, 3.6e6);
        char b[48];
        if (t >= 3600) std::snprintf(b, sizeof b, "%ld:%02ld:%02ld", t / 3600, t / 60 % 60, t % 60);
        else std::snprintf(b, sizeof b, "%02ld:%02ld", t / 60, t % 60);
        return b;
    }

    int beatsPerBar(const std::string &signature)
    {
        const int n = std::atoi(signature.c_str());
        return n < 1 ? 4 : std::min(n, 16);
    }

    void beatAt(const BeatAnchor &a, double nowMs, int &bar, int &beat)
    {
        const size_t slash = a.signature.find('/');
        const int num = beatsPerBar(a.signature);
        const int den = slash == std::string::npos ? 4 : std::max(1, std::atoi(a.signature.c_str() + slash + 1));
        const double unit = den / 4.0;  // beats of the signature in one quarter note
        const double from = a.quarters * unit;
        const double to = from + std::max(0.0, nowMs - a.atMs) / 60000.0 * a.bpm * unit;
        const long gone = (long)(std::floor(to + 1e-9) - std::floor(from + 1e-9));
        const long index = std::max(0L, (long)a.beat - 1 + gone);
        bar = a.bar + (int)(index / num);
        beat = 1 + (int)(index % num);
    }

    CardText audioCard(const Model &m)
    {
        CardText c;
        if (missing(m.audio, "synos-audio", c)) return c;
        c.value = m.audio.output.empty() ? "No output" : m.audio.output;
        c.detail = kilo(m.audio.rate) + " kHz" + (m.audio.quantum > 0 ? kDot + fmt("%.0f", m.audio.quantum) + " frames" + kDot + fmt("%.1f", m.audio.latencyMs) + " ms" : "");
        c.badge = m.audio.xruns > 0 ? dropoutStatus(m) : "0 drop-outs";
        c.alert = m.audio.xruns > 0;
        return c;
    }

    CardText videoCard(const Model &m)
    {
        CardText c;
        if (missing(m.video, "synos-video", c)) return c;
        c.value = m.video.source.empty() ? "No source" : m.video.source;
        if (m.video.height > 0)
        {
            c.detail = std::to_string(m.video.width) + " \xC3\x97 " + std::to_string(m.video.height);
            if (m.video.fps > 0) c.detail += std::string(kDot) + fmt("%.4g", m.video.fps) + " fps";
        }
        else c.detail = "No signal";
        c.badge = m.video.recording ? elapsedText(m.video.elapsedS) : "Ready";
        c.alert = m.video.recording;
        return c;
    }

    CardText clockCard(const Model &m)
    {
        CardText c;
        if (missing(m.clock, "synos-clock", c)) return c;
        c.value = fmt("%.1f", m.clock.bpm) + " BPM";
        c.detail = m.clock.playing ? "Bar " + std::to_string(m.clock.bar) + kDot + "beat " + std::to_string(m.clock.beat)
                                   : "Stopped" + std::string(kDot) + m.clock.signature;
        return c;
    }

    std::string audioStatus(const Model &m, bool brief)
    {
        if (!m.audio.running || !m.audio.available || m.audio.rate <= 0) return "";
        if (m.audio.quantum <= 0) return kilo(m.audio.rate) + "k";
        const std::string s = kilo(m.audio.rate) + "k" + kDot + fmt("%.0f", m.audio.quantum);
        return brief ? s : s + kDot + fmt("%.1f", m.audio.latencyMs) + " ms";
    }

    std::string dropoutStatus(const Model &m)
    {
        if (!m.audio.running || m.audio.xruns <= 0) return "";
        return std::to_string(m.audio.xruns) + (m.audio.xruns == 1 ? " drop-out" : " drop-outs");
    }

    std::string tempoStatus(const Model &m)
    {
        return m.clock.running && m.clock.playing ? fmt("%.1f", m.clock.bpm) + " BPM" : "";
    }
}
}
