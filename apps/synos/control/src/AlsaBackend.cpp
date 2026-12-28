/*
 *  synos-control — the ALSA sequencer.
 *
 *  A route is a subscription between two ports of others: the kernel carries the messages and keeps the
 *  subscription when we are gone. Two clients of our own: "synos-control" (receiving, testing) and
 *  "synos-clock-out" (used by the clock thread alone, since one alsa-lib handle is not for two threads).
 *  Their ports have no SUBS right, so no other program offers to connect them.
 */
#include "Backend.h"
#include "clock/Page.h"
#include <alsa/asoundlib.h>
#include <algorithm>
#include <map>
#include <poll.h>
#include <set>

namespace arstro
{
namespace control
{
namespace
{
    std::string idOf(int client, int port) { return std::to_string(client) + ":" + std::to_string(port); }
    snd_seq_addr_t addrOf(const std::string &id)
    {
        snd_seq_addr_t a{};
        const size_t c = id.find(':');
        a.client = (unsigned char)std::atoi(id.c_str());
        a.port = (unsigned char)std::atoi(id.c_str() + c + 1);
        return a;
    }
    std::string trimmed(const char *s)
    {
        std::string t = s ? s : "";
        while (!t.empty() && t.back() == ' ') t.pop_back();
        return t;
    }
    void quiet(const char *, int, const char *, int, const char *, ...) {}

    bool fill(snd_seq_event_t &e, const Message &m)
    {
        const unsigned char ch = (unsigned char)std::max(0, m.channel - 1);
        snd_seq_ev_clear(&e);
        switch (m.kind)
        {
        case Kind::NoteOn: snd_seq_ev_set_noteon(&e, ch, m.number, m.value); return true;
        case Kind::NoteOff: snd_seq_ev_set_noteoff(&e, ch, m.number, m.value); return true;
        case Kind::KeyPressure: snd_seq_ev_set_keypress(&e, ch, m.number, m.value); return true;
        case Kind::Cc: snd_seq_ev_set_controller(&e, ch, m.number, m.value); return true;
        case Kind::Program: snd_seq_ev_set_pgmchange(&e, ch, m.number); return true;
        case Kind::Pressure: snd_seq_ev_set_chanpress(&e, ch, m.value); return true;
        case Kind::Bend: snd_seq_ev_set_pitchbend(&e, ch, m.value); return true;
        case Kind::Start: e.type = SND_SEQ_EVENT_START; break;
        case Kind::Stop: e.type = SND_SEQ_EVENT_STOP; break;
        case Kind::Continue: e.type = SND_SEQ_EVENT_CONTINUE; break;
        case Kind::Clock: e.type = SND_SEQ_EVENT_CLOCK; break;
        case Kind::Position: e.type = SND_SEQ_EVENT_SONGPOS; e.data.control.value = m.value; break;
        case Kind::Other: return false;
        }
        snd_seq_ev_set_fixed(&e);
        return true;
    }
    Message read(const snd_seq_event_t &e)
    {
        Message m;
        const auto note = [&](Kind k) { m = {k, e.data.note.channel + 1, e.data.note.note, e.data.note.velocity}; };
        const auto control = [&](Kind k, int number) { m = {k, e.data.control.channel + 1, number, e.data.control.value}; };
        switch (e.type)
        {
        case SND_SEQ_EVENT_NOTEON: note(e.data.note.velocity ? Kind::NoteOn : Kind::NoteOff); break;
        case SND_SEQ_EVENT_NOTEOFF: note(Kind::NoteOff); break;
        case SND_SEQ_EVENT_KEYPRESS: note(Kind::KeyPressure); break;
        case SND_SEQ_EVENT_CONTROLLER: control(Kind::Cc, (int)e.data.control.param); break;
        case SND_SEQ_EVENT_PGMCHANGE: control(Kind::Program, e.data.control.value); m.value = -1; break;
        case SND_SEQ_EVENT_CHANPRESS: control(Kind::Pressure, -1); break;
        case SND_SEQ_EVENT_PITCHBEND: control(Kind::Bend, -1); break;
        case SND_SEQ_EVENT_START: m.kind = Kind::Start; break;
        case SND_SEQ_EVENT_STOP: m.kind = Kind::Stop; break;
        case SND_SEQ_EVENT_CONTINUE: m.kind = Kind::Continue; break;
        case SND_SEQ_EVENT_CLOCK: m.kind = Kind::Clock; break;
        case SND_SEQ_EVENT_SONGPOS: m.kind = Kind::Position; m.value = e.data.control.value; break;
        default: break;
        }
        return m;
    }

    class AlsaBackend : public Backend
    {
    public:
        ~AlsaBackend() override
        {
            if (mClock) snd_seq_close(mClock);
            if (mSeq) snd_seq_close(mSeq);
        }
        std::string name() const override { return "alsa"; }

        bool open(std::string &error) override
        {
            snd_lib_error_set_handler(quiet);  // it prints; we give reasons
            const auto failed = [&](const std::string &what, int rc) { error = what + ": " + snd_strerror(rc); return false; };
            int rc = snd_seq_open(&mSeq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK);
            if (rc < 0) { mSeq = nullptr; return failed("no ALSA sequencer (/dev/snd/seq)", rc); }
            rc = snd_seq_open(&mClock, "default", SND_SEQ_OPEN_OUTPUT, SND_SEQ_NONBLOCK);
            if (rc < 0) { mClock = nullptr; return failed("no second ALSA sequencer client", rc); }
            snd_seq_set_client_name(mSeq, "synos-control");
            snd_seq_set_client_name(mClock, "synos-clock-out");
            const unsigned type = SND_SEQ_PORT_TYPE_APPLICATION;
            mIn = snd_seq_create_simple_port(mSeq, "in", SND_SEQ_PORT_CAP_WRITE, type);
            mOut = snd_seq_create_simple_port(mSeq, "test", SND_SEQ_PORT_CAP_READ, type);
            mClockPort = snd_seq_create_simple_port(mClock, "MIDI clock", SND_SEQ_PORT_CAP_READ, type);
            for (int p : {mIn, mOut, mClockPort})
                if (p < 0) return failed("cannot make a sequencer port", p);
            rc = snd_seq_connect_from(mSeq, mIn, SND_SEQ_CLIENT_SYSTEM, SND_SEQ_PORT_SYSTEM_ANNOUNCE);
            if (rc < 0) return failed("the sequencer does not say when a device comes or goes", rc);
            mQueue = snd_seq_alloc_named_queue(mSeq, "synos-control arrival times");
            return true;
        }

        std::vector<int> fds() const override
        {
            pollfd p[4];
            const int n = snd_seq_poll_descriptors(mSeq, p, 4, POLLIN);
            std::vector<int> out;
            for (int i = 0; i < n; ++i) out.push_back(p[i].fd);
            return out;
        }

        std::vector<Port> ports() override
        {
            std::vector<Port> out;
            snd_seq_client_info_t *c;
            snd_seq_port_info_t *p;
            snd_seq_client_info_alloca(&c);
            snd_seq_port_info_alloca(&p);
            snd_seq_client_info_set_client(c, -1);
            while (snd_seq_query_next_client(mSeq, c) >= 0)
            {
                const int client = snd_seq_client_info_get_client(c);
                if (client == SND_SEQ_CLIENT_SYSTEM || own(client)) continue;
                const std::string who = trimmed(snd_seq_client_info_get_name(c));
                snd_seq_port_info_set_client(p, client);
                snd_seq_port_info_set_port(p, -1);
                while (snd_seq_query_next_port(mSeq, p) >= 0)
                {
                    const unsigned caps = snd_seq_port_info_get_capability(p);
                    const auto has = [&](unsigned want) { return (caps & want) == want; };
                    Port x;
                    x.gives = has(SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ);
                    x.takes = has(SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE);
                    if ((!x.gives && !x.takes) || (caps & SND_SEQ_PORT_CAP_NO_EXPORT)) continue;
                    x.id = idOf(client, snd_seq_port_info_get_port(p));
                    const std::string port = trimmed(snd_seq_port_info_get_name(p));
                    // "KeyStep 32" + "KeyStep 32 MIDI 1" is said once.
                    x.name = port.compare(0, who.size(), who) == 0 ? port : who + ":" + port;
                    out.push_back(x);
                }
            }
            return out;
        }

        std::vector<Link> links() override
        {
            std::vector<Link> out;
            snd_seq_query_subscribe_t *q;
            snd_seq_query_subscribe_alloca(&q);
            for (const Port &p : ports())
            {
                if (!p.gives) continue;
                const snd_seq_addr_t root = addrOf(p.id);
                snd_seq_query_subscribe_set_root(q, &root);
                snd_seq_query_subscribe_set_type(q, SND_SEQ_QUERY_SUBS_READ);
                for (int i = 0;; ++i)
                {
                    snd_seq_query_subscribe_set_index(q, i);
                    if (snd_seq_query_port_subscribers(mSeq, q) < 0) break;
                    const snd_seq_addr_t *to = snd_seq_query_subscribe_get_addr(q);
                    if (!own(to->client)) out.push_back({p.id, idOf(to->client, to->port)});
                }
            }
            return out;
        }

        bool connect(const std::string &from, const std::string &to, std::string &error) override { return subscribe(mSeq, addrOf(from), addrOf(to), true, false, error); }
        bool disconnect(const std::string &from, const std::string &to, std::string &error) override { return subscribe(mSeq, addrOf(from), addrOf(to), false, false, error); }

        bool listen(const std::string &from, bool on, std::string &error) override
        {
            if (on && mListen.empty() && mQueue >= 0)
            {
                // Only while it is needed: a running queue is a thousand timer interrupts a second.
                snd_seq_start_queue(mSeq, mQueue, nullptr);
                snd_seq_drain_output(mSeq);
                mOffsetAt = 0;
            }
            const bool good = subscribe(mSeq, addrOf(from), {(unsigned char)snd_seq_client_id(mSeq), (unsigned char)mIn}, on, on && mQueue >= 0, error);
            if (on && good) mListen.insert(from);
            if (!on) mListen.erase(from);
            if (mListen.empty() && mQueue >= 0)
            {
                snd_seq_stop_queue(mSeq, mQueue, nullptr);
                snd_seq_drain_output(mSeq);
            }
            return good;
        }

        bool send(const std::string &to, const Message &m, std::string &error) override
        {
            // A hardware port is only opened by a subscription; without one the message would be lost.
            if (!mSendTo.count(to))
            {
                if (!subscribe(mSeq, {(unsigned char)snd_seq_client_id(mSeq), (unsigned char)mOut}, addrOf(to), true, false, error)) return false;
                mSendTo.insert(to);
            }
            snd_seq_event_t e;
            if (!fill(e, m)) { error = "that message cannot be sent"; return false; }
            const snd_seq_addr_t a = addrOf(to);
            snd_seq_ev_set_source(&e, mOut);
            snd_seq_ev_set_dest(&e, a.client, a.port);
            snd_seq_ev_set_direct(&e);
            const int rc = snd_seq_event_output_direct(mSeq, &e);
            if (rc < 0) { error = snd_strerror(rc); return false; }
            return true;
        }

        bool clockTo(const std::string &to, bool on, std::string &error) override
        {
            // On the clock thread's handle, because only a port's owner may connect one that is closed to
            // others. This is one ioctl and touches none of the handle's buffers.
            return subscribe(mClock, {(unsigned char)mClockClient(), (unsigned char)mClockPort}, addrOf(to), on, false, error);
        }
        void sendClock(const Message &m) override
        {
            snd_seq_event_t e;
            if (!fill(e, m)) return;
            snd_seq_ev_set_source(&e, mClockPort);
            snd_seq_ev_set_subs(&e);
            snd_seq_ev_set_direct(&e);
            snd_seq_event_output_direct(mClock, &e);
        }

        void pump() override
        {
            bool changed = false;
            std::vector<std::string> gone;
            for (int n = 0; n < 4096; ++n)
            {
                snd_seq_event_t *e = nullptr;
                const int rc = snd_seq_event_input(mSeq, &e);
                if (rc == -ENOSPC) { changed = true; continue; }  // the kernel's buffer ran over: look at everything again
                if (rc < 0 || !e) break;
                if (e->source.client == SND_SEQ_CLIENT_SYSTEM)
                {
                    if (e->type == SND_SEQ_EVENT_PORT_EXIT)
                    {
                        const std::string id = idOf(e->data.addr.client, e->data.addr.port);
                        gone.push_back(id);
                        mListen.erase(id);
                        mSendTo.erase(id);
                    }
                    changed = changed || (e->type >= SND_SEQ_EVENT_CLIENT_START && e->type <= SND_SEQ_EVENT_PORT_UNSUBSCRIBED);
                    continue;
                }
                if (onMessage) onMessage(idOf(e->source.client, e->source.port), read(*e), arrival(*e));
            }
            if (changed && onChange) onChange(gone);
        }

    private:
        int mClockClient() const { return snd_seq_client_id(mClock); }
        bool own(int client) const { return client == snd_seq_client_id(mSeq) || client == mClockClient(); }

        bool subscribe(snd_seq_t *seq, snd_seq_addr_t from, snd_seq_addr_t to, bool on, bool stamped, std::string &error)
        {
            snd_seq_port_subscribe_t *s;
            snd_seq_port_subscribe_alloca(&s);
            snd_seq_port_subscribe_set_sender(s, &from);
            snd_seq_port_subscribe_set_dest(s, &to);
            if (stamped)
            {
                snd_seq_port_subscribe_set_queue(s, mQueue);
                snd_seq_port_subscribe_set_time_update(s, 1);
                snd_seq_port_subscribe_set_time_real(s, 1);
            }
            const int rc = on ? snd_seq_subscribe_port(seq, s) : snd_seq_unsubscribe_port(seq, s);
            if (rc < 0) error = rc == -EBUSY ? "it is connected already" : rc == -ENOENT ? "it is not connected" : snd_strerror(rc);
            return rc >= 0;
        }

        /** The kernel wrote the queue's time on the event when it arrived, so it does not matter when this
         *  thread got to it. What the queue's zero is on CLOCK_MONOTONIC is measured once a second. */
        int64_t arrival(const snd_seq_event_t &e)
        {
            const int64_t now = clock::monotonicNs();
            if (mQueue < 0 || e.queue != mQueue || !snd_seq_ev_is_real(&e)) return now;
            if (now - mOffsetAt > 1000000000)
            {
                snd_seq_queue_status_t *st;
                snd_seq_queue_status_alloca(&st);
                int64_t best = INT64_MAX;
                for (int i = 0; i < 5; ++i)  // the quickest question has the most certain answer
                {
                    const int64_t a = clock::monotonicNs();
                    if (snd_seq_get_queue_status(mSeq, mQueue, st) < 0) return now;
                    const int64_t b = clock::monotonicNs();
                    if (b - a >= best) continue;
                    best = b - a;
                    const snd_seq_real_time_t *t = snd_seq_queue_status_get_real_time(st);
                    mOffset = (a + b) / 2 - ((int64_t)t->tv_sec * 1000000000 + t->tv_nsec);
                }
                mOffsetAt = now;
            }
            const int64_t at = (int64_t)e.time.time.tv_sec * 1000000000 + e.time.time.tv_nsec + mOffset;
            return at > now || now - at > 1000000000 ? now : at;
        }

        snd_seq_t *mSeq = nullptr, *mClock = nullptr;
        int mIn = -1, mOut = -1, mClockPort = -1, mQueue = -1;
        std::set<std::string> mListen, mSendTo;
        int64_t mOffset = 0, mOffsetAt = 0;
    };
}

    std::unique_ptr<Backend> makeAlsaBackend() { return std::make_unique<AlsaBackend>(); }
}
}
