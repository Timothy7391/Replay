#include "ReplayBot.hpp"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <system_error>

using namespace geode::prelude;

namespace replaymod {

    ReplayBot& ReplayBot::get() {
        static ReplayBot instance;
        return instance;
    }

    static int keyFor(int button, bool p1) { return button * 2 + (p1 ? 1 : 0); }

    static float minPercent() {
        return static_cast<float>(Mod::get()->getSettingValue<double>("min-percent"));
    }

    // ------------------------------------------------------------------
    // Files
    // ------------------------------------------------------------------

    std::filesystem::path ReplayBot::clipsDir() {
        std::error_code ec;
        return std::filesystem::current_path(ec) / "replay_clips";
    }

    std::string ReplayBot::timeString(long long t) {
        std::time_t tt = static_cast<std::time_t>(t);
        std::tm tmv{};
#ifdef _WIN32
        localtime_s(&tmv, &tt);
#else
        localtime_r(&tt, &tmv);
#endif
        char buf[48];
        std::strftime(buf, sizeof(buf), "%b %d %H:%M", &tmv);
        return std::string(buf);
    }

    static std::string sanitize(std::string const& in) {
        std::string out;
        for (char c : in) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
                out.push_back(c);
            } else if (c == ' ') {
                out.push_back('_');
            }
        }
        if (out.empty()) out = "level";
        return out;
    }

    static bool parseFile(std::filesystem::path const& path, Clip& out, bool withActions, std::string& error) {
        std::ifstream in(path);
        if (!in) {
            error = "Could not open the clip file.";
            return false;
        }

        std::string magic;
        int version = 0;
        in >> magic >> version;
        if (magic != "REPLAY") {
            error = "Not a valid REPLAY clip.";
            return false;
        }

        Clip c;
        std::string line;
        std::getline(in, line);
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("level=", 0) == 0) c.levelID = std::atoi(line.c_str() + 6);
            else if (line.rfind("name=", 0) == 0) c.levelName = line.substr(5);
            else if (line.rfind("percent=", 0) == 0) c.percent = static_cast<float>(std::atof(line.c_str() + 8));
            else if (line.rfind("end=", 0) == 0) c.endFrame = std::atoi(line.c_str() + 4);
            else if (line.rfind("complete=", 0) == 0) c.complete = std::atoi(line.c_str() + 9) != 0;
            else if (line.rfind("time=", 0) == 0) c.time = std::atoll(line.c_str() + 5);
            else if (line == "actions") break;
        }

        if (withActions) {
            int frame, button, p1, down;
            while (in >> frame >> button >> p1 >> down) {
                Action a;
                a.frame = frame;
                a.button = button;
                a.player1 = p1 != 0;
                a.down = down != 0;
                c.actions.push_back(a);
            }
            if (c.actions.empty()) {
                error = "The clip has no inputs.";
                return false;
            }
            std::stable_sort(c.actions.begin(), c.actions.end(), [](Action const& a, Action const& b) {
                return a.frame < b.frame;
            });
        }

        c.file = path;
        out = std::move(c);
        return true;
    }

    bool ReplayBot::saveClip(Clip& clip) {
        std::error_code ec;
        auto dir = clipsDir();
        std::filesystem::create_directories(dir, ec);

        clip.file = dir / fmt::format("{}_{}_{}pct_{}.rpl", sanitize(clip.levelName), clip.levelID, static_cast<int>(clip.percent), clip.time);

        std::ofstream out(clip.file, std::ios::trunc);
        if (!out) return false;

        out << "REPLAY 1\n";
        out << "level=" << clip.levelID << "\n";
        out << "name=" << clip.levelName << "\n";
        out << "percent=" << fmt::format("{:.2f}", clip.percent) << "\n";
        out << "end=" << clip.endFrame << "\n";
        out << "complete=" << (clip.complete ? 1 : 0) << "\n";
        out << "time=" << clip.time << "\n";
        out << "actions\n";
        for (auto const& a : clip.actions) {
            out << a.frame << " " << a.button << " " << (a.player1 ? 1 : 0) << " " << (a.down ? 1 : 0) << "\n";
        }
        return static_cast<bool>(out);
    }

    std::vector<Clip> ReplayBot::listClips(int levelID) {
        std::vector<Clip> clips;
        std::error_code ec;
        auto dir = clipsDir();
        if (!std::filesystem::exists(dir, ec)) return clips;

        for (auto const& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            if (entry.path().extension() != ".rpl") continue;
            Clip c;
            std::string err;
            if (parseFile(entry.path(), c, false, err) && c.levelID == levelID) {
                clips.push_back(std::move(c));
            }
        }

        std::sort(clips.begin(), clips.end(), [](Clip const& a, Clip const& b) {
            return a.time > b.time;
        });
        return clips;
    }

    bool ReplayBot::loadClip(std::filesystem::path const& path, Clip& out, std::string& error) {
        return parseFile(path, out, true, error);
    }

    void ReplayBot::pruneClips(int levelID) {
        auto clips = listClips(levelID);
        auto maxClips = static_cast<size_t>(std::max<int64_t>(1, Mod::get()->getSettingValue<int64_t>("max-clips")));
        std::error_code ec;
        for (size_t i = maxClips; i < clips.size(); i++) {
            std::filesystem::remove(clips[i].file, ec);
        }
    }

    // ------------------------------------------------------------------
    // Attempt flow
    // ------------------------------------------------------------------

    void ReplayBot::beginAttempt(PlayLayer* pl) {
        attempt.clear();
        held.clear();
        frame = 0;
        playIndex = 0;
        crossed = false;
        maxPercent = 0.f;
        clicks = 0;
        // Only normal attempts are recorded (practice mode has checkpoints).
        recording = !watching && pl && !pl->m_isPracticeMode;

        if (auto c = countLabel.lock()) c->setString("0");
    }

    void ReplayBot::commitAttempt(PlayLayer* pl, bool complete) {
        if (!recording) return;
        recording = false;
        if (watching || !pl) return;

        if (complete) maxPercent = 100.f;
        if (maxPercent < minPercent() || attempt.empty()) return;

        Clip c;
        c.levelID = pl->m_level->m_levelID.value();
        c.levelName = std::string(pl->m_level->m_levelName);
        c.percent = maxPercent;
        c.endFrame = frame;
        c.complete = complete;
        c.time = static_cast<long long>(std::time(nullptr));
        c.actions = attempt;

        if (saveClip(c)) {
            pruneClips(c.levelID);
            Notification::create(
                fmt::format("REPLAY: saved clip ({}%)", static_cast<int>(c.percent)),
                NotificationIcon::Success
            )->show();
        }
    }

    void ReplayBot::onReset(PlayLayer* pl) {
        if (watching) {
            if (restartPending || frame <= 5) {
                // (re)starting the clip
                restartPending = false;
                frame = 0;
                playIndex = 0;
                held.clear();
                clicks = 0;
                if (auto c = countLabel.lock()) c->setString("0");
            } else {
                // the clip ended (the player died where the original run did)
                stopWatching("Replay finished");
                beginAttempt(pl);
            }
            return;
        }

        commitAttempt(pl, false);
        beginAttempt(pl);
    }

    void ReplayBot::record(int button, bool player1, bool down) {
        int key = keyFor(button, player1);
        bool cur = held.count(key) ? held[key] : false;
        if (cur == down) return;
        held[key] = down;

        Action a;
        a.frame = frame;
        a.button = button;
        a.player1 = player1;
        a.down = down;
        attempt.push_back(a);
    }

    void ReplayBot::applyFrame(GJBaseGameLayer* layer) {
        auto const& actions = watchClip.actions;
        while (playIndex < actions.size() && actions[playIndex].frame <= frame) {
            auto const a = actions[playIndex++];
            injecting = true;
            layer->handleButton(a.down, a.button, a.player1);
            injecting = false;
        }
    }

    // ------------------------------------------------------------------
    // Watching
    // ------------------------------------------------------------------

    void ReplayBot::startWatching(PlayLayer* pl, Clip clip) {
        watchClip = std::move(clip);
        watching = true;
        recording = false;
        restartPending = true;
        frame = 0;
        playIndex = 0;
        clicks = 0;
        held.clear();

        // Replays always run in practice mode so nothing is submitted.
        if (!pl->m_isPracticeMode) pl->togglePracticeMode(true);
        pl->removeAllCheckpoints();
    }

    void ReplayBot::stopWatching(std::string const& message) {
        if (!watching) return;
        watching = false;
        restartPending = false;
        held.clear();
        if (!message.empty()) {
            Notification::create("REPLAY: " + message, NotificationIcon::Info)->show();
        }
    }

    // ------------------------------------------------------------------
    // UI
    // ------------------------------------------------------------------

    void ReplayBot::buildUi(PlayLayer* pl) {
        watching = false;
        auto winSize = CCDirector::get()->getWinSize();

        // Click overlay (bottom right)
        auto root = CCNode::create();
        root->setPosition({ winSize.width - 70.f, 42.f });
        root->setVisible(false);
        pl->m_uiLayer->addChild(root, 100);
        overlayRoot = root;

        auto padSpr = CCScale9Sprite::create("square02b_001.png", { 0, 0, 80, 80 });
        padSpr->setContentSize({ 90.f, 44.f });
        padSpr->setColor({ 70, 70, 70 });
        padSpr->setOpacity(150);
        root->addChild(padSpr);
        pad = padSpr;

        auto label = CCLabelBMFont::create("CLICK", "bigFont.fnt");
        label->setScale(0.45f);
        root->addChild(label, 2);
        padLabel = label;

        auto count = CCLabelBMFont::create("0", "bigFont.fnt");
        count->setScale(0.3f);
        count->setPosition({ 0.f, -32.f });
        count->setOpacity(190);
        root->addChild(count, 2);
        countLabel = count;

        // Status label (top left)
        auto status = CCLabelBMFont::create("", "bigFont.fnt");
        status->setScale(0.3f);
        status->setAnchorPoint({ 0.f, 1.f });
        status->setOpacity(190);
        status->setVisible(false);
        status->setPosition({ 6.f, winSize.height - 6.f });
        pl->m_uiLayer->addChild(status, 100);
        hud = status;

        beginAttempt(pl);
    }

    void ReplayBot::onClick(bool down) {
        auto p = pad.lock();
        auto root = overlayRoot.lock();
        if (!p || !root) return;

        if (down) {
            clicks++;
            p->setColor({ 80, 255, 140 });
            p->setOpacity(255);
            if (auto l = padLabel.lock()) l->setColor({ 0, 0, 0 });
            if (auto c = countLabel.lock()) c->setString(std::to_string(clicks).c_str());

            // expanding pulse
            auto pulse = CCScale9Sprite::create("square02b_001.png", { 0, 0, 80, 80 });
            pulse->setContentSize(p->getContentSize());
            pulse->setColor({ 120, 255, 170 });
            pulse->setOpacity(200);
            root->addChild(pulse, 1);
            pulse->runAction(CCSequence::createWithTwoActions(
                CCSpawn::createWithTwoActions(CCScaleTo::create(0.3f, 1.7f), CCFadeTo::create(0.3f, 0)),
                CCRemoveSelf::create()
            ));
        } else {
            p->setColor({ 70, 70, 70 });
            p->setOpacity(150);
            if (auto l = padLabel.lock()) l->setColor({ 255, 255, 255 });
        }
    }

    void ReplayBot::tick(PlayLayer* pl) {
        if (!pl) return;

        float pct = pl->getCurrentPercent();
        bool alive = pl->m_player1 && !pl->m_player1->m_isDead;

        if (recording && !watching && alive) {
            if (pct > maxPercent) maxPercent = pct;
            if (!crossed && pct >= minPercent()) crossed = true;
        }

        if (auto root = overlayRoot.lock()) {
            bool show = watching || Mod::get()->getSettingValue<bool>("overlay-live");
            root->setVisible(show);
        }

        if (auto label = hud.lock()) {
            if (!Mod::get()->getSettingValue<bool>("show-hud") || (!watching && !recording)) {
                label->setVisible(false);
            } else {
                label->setVisible(true);
                if (watching) {
                    label->setColor({ 120, 220, 255 });
                    label->setString(fmt::format("REPLAY | WATCHING | {}%", static_cast<int>(pct)).c_str());
                } else if (crossed) {
                    label->setColor({ 255, 90, 90 });
                    label->setString(fmt::format("REPLAY | REC | {}%", static_cast<int>(pct)).c_str());
                } else {
                    label->setColor({ 255, 255, 255 });
                    label->setString(fmt::format("REPLAY | recording from {}% | {}%", static_cast<int>(minPercent()), static_cast<int>(pct)).c_str());
                }
            }
        }
    }

}
