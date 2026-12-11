#pragma once

#include <Geode/Geode.hpp>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace replaymod {

    struct Action {
        int frame = 0;
        int button = 1;
        bool player1 = true;
        bool down = false;
    };

    struct Clip {
        int levelID = 0;
        std::string levelName;
        float percent = 0.f;
        int endFrame = 0;
        bool complete = false;
        long long time = 0;
        std::vector<Action> actions;
        std::filesystem::path file;
    };

    class ReplayBot {
    public:
        static ReplayBot& get();

        // --- state ---
        bool watching = false;      // a clip is being played back
        bool recording = false;     // the current attempt is being recorded
        bool crossed = false;       // reached the minimum percent this attempt
        bool injecting = false;     // true while WE send inputs
        bool restartPending = false;
        float maxPercent = 0.f;
        int frame = 0;
        size_t playIndex = 0;
        int clicks = 0;
        std::vector<Action> attempt;
        std::map<int, bool> held;
        Clip watchClip;

        // --- UI refs ---
        geode::WeakRef<cocos2d::CCNode> overlayRoot;
        geode::WeakRef<cocos2d::extension::CCScale9Sprite> pad;
        geode::WeakRef<cocos2d::CCLabelBMFont> padLabel;
        geode::WeakRef<cocos2d::CCLabelBMFont> countLabel;
        geode::WeakRef<cocos2d::CCLabelBMFont> hud;

        // --- attempt flow ---
        void beginAttempt(PlayLayer* pl);
        void commitAttempt(PlayLayer* pl, bool complete);
        void onReset(PlayLayer* pl);
        void tick(PlayLayer* pl);
        void record(int button, bool player1, bool down);
        void applyFrame(GJBaseGameLayer* layer);

        // --- watching ---
        void startWatching(PlayLayer* pl, Clip clip);
        void stopWatching(std::string const& message);

        // --- UI ---
        void buildUi(PlayLayer* pl);
        void onClick(bool down);

        // --- files ---
        static std::filesystem::path clipsDir();
        static std::vector<Clip> listClips(int levelID);
        static bool loadClip(std::filesystem::path const& path, Clip& out, std::string& error);
        static bool saveClip(Clip& clip);
        static void pruneClips(int levelID);
        static std::string timeString(long long t);
    };

}
