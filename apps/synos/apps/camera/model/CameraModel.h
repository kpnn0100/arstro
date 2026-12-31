/*
 *  synos.camera — CameraModel: synos-video's lines in, a page out; a touch in, a command line out
 *  (R-CAM-1, R-CAM-17). No window, no socket, no clock of its own.
 *
 *  The truth is the service's last `state --full`. A `setting.changed` and a `job.progress` are taken over at
 *  once; every other event only says that it is time to read the state again. What is kept besides that: what was
 *  asked for and not answered yet, the files of each take (`take show`), the question on the screen, and the
 *  few choices that are the app's own because they only draw on the picture (guides, histogram, ...).
 */
#pragma once
#include "ServiceFeed.h"
#include <map>
#include <set>
#include <string>
#include <vector>

namespace arstro
{
namespace camera
{
    enum class Mode { Photo, Video, Raw };
    enum class Tab { Settings, Look, Monitor };
    constexpr int kTabs = 3;

    struct Option
    {
        std::string value, label;
        bool enabled = true;
    };

    /** One line of the side panel. */
    struct Row
    {
        enum class Kind { Text, Choice, Chips, Slider, Switch, Button, Buffer, Sound, Field };
        std::string id, title;
        Kind kind = Kind::Text;
        std::string sub;               // the small words under the title
        std::string value;             // the words at its right end; for a Button its label, for a Field its text
        std::string current;           // the chosen option, "true" for a switch that is on
        std::vector<Option> options;
        double min = 0, max = 1, step = 1, number = 0;
        bool log = false;              // the slider's travel is even in ratios, not in steps
        bool enabled = true;
        bool pending = false;          // it shows what was asked for, the service has not answered
        std::string placeholder;
        int maxLength = 0;
        bool digits = false;
    };

    struct Live
    {
        Mode mode = Mode::Video;
        bool modeLocked = false;       // a take is recorded
        bool recording = false, finishing = false, photoBusy = false;
        std::string button;            // the words on the large button
        bool buttonEnabled = false;
        std::string source, format;    // "HDMI in", "3840 × 2160 · 60 · NV12"
        std::string clock;             // timecode
        std::string elapsed;           // "0:12" while recording
        std::string room, dropped, dataRate;  // "33 min", "0", "8.8 MB/s" (empty for a photo)
        std::string thumb;             // the newest take's little picture, a file
        std::string look;              // "Look: S-Log3 · viewfinder only"; empty when there is none
        std::string blocked;           // why there is no picture, in words; empty when there should be one
        std::string previewPath;
        std::string overlay;           // off, false_color, zebra, peaking
        // drawn by the app (R-CAM-8)
        double guide = 0;              // width : height, 0 = none
        bool safe = false, grid = false, histogram = false, waveform = false, sound = false, tally = true;  // sound: only when there is some
        double buffer = 0;             // 0..1
    };

    struct Version
    {
        std::string kind, label, size;
        bool checked = false;
    };
    struct JobLine
    {
        int id = 0;
        std::string text;
        double progress = 0;
        bool running = false, failed = false;
    };
    struct Take
    {
        std::string name, info, note, thumb, more;
        bool good = false, recording = false, photo = false;
        std::vector<Version> versions;
        std::vector<JobLine> jobs;
        std::vector<std::string> markers;
        bool canCopy = false;          // the design's "Lossless copy" button
        bool canCheck = false;
        std::string day;               // "Today", "27 December": the heading it stands under
    };

    /** The take that is played (R-CAM-29…33). */
    struct Playing
    {
        bool on = false;
        std::string take, state;       // loading, playing, paused, ended
        std::string version, note;     // "MagicYUV"; why it is not as it was recorded
        bool photo = false, choice = false;  // choice: there is another version of it
        int64_t frames = 0;
        double fps = 0;
        bool runs() const { return state == "playing"; }
        double seconds(int64_t frame) const { return fps > 0 ? (double)frame / fps : 0.0; }
    };

    struct Notice
    {
        std::string text;
        bool error = false;
        unsigned serial = 0;
    };

    class CameraModel : public feed::Model
    {
    public:
        // ── the service ──────────────────────────────────────────────────────────────────────
        void opened(const std::string &service) override;
        void missing(const std::string &service) override;
        void event(const std::string &service, const svc::Event &e) override;
        void reply(const std::string &service, const std::string &line, const svc::Result &r) override;
        void tick(double nowMs) override;
        std::vector<feed::Ask> take() override;
        unsigned revision() const override { return mRevision; }
        /** Goes up when only a running number moved: the timecode, the drops, the room left. It is not worth waking the
         *  app five times a second; the next picture shows it. */
        unsigned ticks() const { return mTicks; }

        // ── the page ─────────────────────────────────────────────────────────────────────────
        enum class Service { Unknown, Absent, Ready };
        Service service() const { return mService; }
        Live live() const;
        std::vector<Row> panel(Tab t) const;
        std::vector<Take> gallery() const;
        /** The words under a sheet's name. */
        std::string about(Tab t) const;
        bool jobsHeld() const { return flag("jobs_held"); }
        bool recording() const { return flag("recording"); }
        /** Good news since the last call, for the shell's toast. Never while a take is recorded (R-CAM-7). */
        std::vector<std::string> toasts();
        /** What stands on the app's own page: a refusal in the service's words, or news during a take. It leaves by
         *  itself after a while. `serial` 0: nothing. */
        const Notice &strip() const { return mStrip; }
        void dismiss() { if (mStrip.serial) { mStrip = {}; changed(); } }
        /** The question to put on the screen now, once. Never while a take is recorded (R-CAM-7). */
        bool question(app::Context::Question &out);

        // ── the finger ───────────────────────────────────────────────────────────────────────
        void setMode(Mode m);
        void press();                                              // the large button
        void marker();
        void pick(const std::string &row, const std::string &value);  // a row of the panel
        // the player
        Playing playing() const;
        void play(const std::string &take, const std::string &variant = "", double from = 0, bool paused = false);
        void playOrPause();
        void step(int frames);
        /** A finger on the bar: Begin holds the picture, Move shows the place, End goes on as before. */
        enum class Scrub { Begin, Move, End };
        void scrub(Scrub phase, double seconds);
        void playStop();
        void hush() { if (playing().runs()) send("play pause"); }  // the app goes away
        /** Which version? Another one goes on at `seconds`. */
        void askVersion(double seconds);

        /** play, rename, note, good, copy, check, convert, export, remove; retry, cancel with the job's id. */
        void act(const std::string &take, const std::string &what, int job = 0);
        void releaseJobs() { send("jobs hold false"); }
        void answered(const std::string &name, const std::string &answer);
        void answeredText(const std::string &name, const std::string &text);
        /** What is looked at: live, what changes by itself is read (timecode, room left, buffer); in the gallery the
         *  whole state too, slowly, because the service has no event for a job that begins to wait. */
        enum class Front { Nothing, Live, Gallery };
        void front(Front f) { mFront = f; }

        /** A page came to the front. The service says nothing when another client adds a LUT or holds the jobs, so
         *  what is about to be looked at is read again. */
        void refresh() { if (mService == Service::Ready) readState(false); }

        /** Local date as 2026-12-28, for the headings; a test sets its own. */
        std::string today;

    private:
        struct Files
        {
            bool asked = false, known = false, stale = false;
            std::string source;
            std::vector<svc::Record> variants, markers;
        };
        struct Wanted { std::string value, next; bool hasNext = false; };

        std::string text(const std::string &key) const;
        double number(const std::string &key) const;
        bool flag(const std::string &key) const { return text(key) == "true"; }
        std::vector<svc::Record> &rows(const std::string &list) { return mLists[list]; }
        const std::vector<svc::Record> &rows(const std::string &list) const;
        const svc::Record *row(const std::string &list, const std::string &key, const std::string &value) const;
        std::string sourceName(const std::string &id) const;

        void changed() { ++mRevision; }
        void send(const std::string &line);
        void set(const std::string &key, const std::string &value, const std::string &also = "");
        void say(const std::string &text, bool error = false);
        void readState(bool again) { mStateDue = true; if (again) mAgain = true; }
        void takeOverState(const std::vector<std::string> &lines);
        void ask(const app::Context::Question &q);
        void askRemove(const std::string &variant);

        Row choice(const std::string &id, const std::string &title, std::vector<Option> options, const std::string &sub = "") const;
        Row slider(const std::string &id, const std::string &title, double lo, double hi, double step, const std::string &unit) const;
        Row toggle(const std::string &id, const std::string &title, const std::string &sub = "") const;
        std::string shown(const std::string &key, bool *pending = nullptr) const;
        void settingsRows(std::vector<Row> &r) const;
        void lookRows(std::vector<Row> &r) const;
        void monitorRows(std::vector<Row> &r) const;
        Take takeOf(const svc::Record &t) const;

        Service mService = Service::Unknown;
        unsigned mRevision = 1, mTicks = 0;
        std::map<std::string, std::string> mValues;                 // fields and settings
        std::map<std::string, std::vector<svc::Record>> mLists;
        std::vector<svc::Record> mModes;                            // `source show` of the chosen source
        std::string mModesOf;
        std::map<std::string, Files> mFiles;
        std::map<std::string, Wanted> mWanted;                      // set, and not answered
        std::map<std::string, std::string> mOwn{{"guide", "off"}, {"safe", "false"}, {"grid", "false"}, {"histogram", "false"},
                                                {"waveform", "false"}, {"sound", "true"}, {"tally", "true"}};
        std::vector<feed::Ask> mAsks;
        std::vector<std::string> mToasts;
        Notice mStrip;
        unsigned mSaid = 0;
        double mStripUntil = 0;
        bool mPhoto = false, mPhotoBusy = false;
        bool mStateDue = false, mStateAsked = false, mAgain = false;
        Front mFront = Front::Nothing;
        double mNow = 0, mAgainAt = -1, mFastAt = -1e9, mSlowAt = -1e9, mListAt = -1e9;
        int mFastOpen = 0, mShowsOpen = 0;
        std::string mSame;                                          // the last state, without its running numbers
        std::string mSavedTake;                                     // its sound is still to be judged
        std::string mPressed;                                       // a start or stop that is not answered

        app::Context::Question mQuestion;
        bool mAskNow = false;
        std::string mAbout, mAboutVariant;                          // the take a question is about
        std::vector<std::string> mAnswers;                          // what each choice of the question stands for
        std::string mFolder;                                        // the last export folder

        std::string mPlayAsked;                                     // `play start` that is not answered
        bool mScrubbing = false, mScrubRan = false, mSeekOpen = false;
        double mSeekNext = -1, mPlayAt = 0;                         // of many places only the last is asked for
        void seek(double seconds);
    };

    // small words the tests check too
    std::string bytesText(double bytes);
    std::string roomText(double seconds);
    std::string durationText(double seconds);
    std::string versionName(const std::string &kind);
    std::string sizeText(const std::string &wxh);
}
}
