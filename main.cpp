#include <Geode/Geode.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include "ReplayBot.hpp"
#include "ReplayPopup.hpp"

using namespace geode::prelude;
using namespace replaymod;

static bool isPlayLayerInstance(GJBaseGameLayer* layer) {
    auto pl = PlayLayer::get();
    return pl && static_cast<GJBaseGameLayer*>(pl) == layer;
}

// ----------------------------------------------------------------------
// Right Shift opens / closes the REPLAY menu
// ----------------------------------------------------------------------
class $modify(ReplayKeys, CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double timestamp) {
        if (down && !repeat && key == enumKeyCodes::KEY_RightShift) {
            auto scene = CCScene::get();
            if (scene) {
                if (auto existing = scene->getChildByType<ReplayPopup>(0)) {
                    existing->closeMenu();
                } else {
                    // In a level: pause first so the game isn't running behind the menu.
                    auto pl = PlayLayer::get();
                    if (pl && !scene->getChildByType<PauseLayer>(0)) {
                        pl->pauseGame(false);
                    }
                    if (auto popup = ReplayPopup::create()) popup->show();
                }
            }
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
    }
};

// ----------------------------------------------------------------------
// Game layer: frame counting, input recording / playback, status updates
// ----------------------------------------------------------------------
class $modify(ReplayGameLayer, GJBaseGameLayer) {
    void update(float dt) {
        GJBaseGameLayer::update(dt);

        if (isPlayLayerInstance(this)) {
            ReplayBot::get().tick(PlayLayer::get());
        }
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto& bot = ReplayBot::get();
        bool active = (bot.watching || bot.recording) && isPlayLayerInstance(this);
        bool alive = active && m_player1 && !m_player1->m_isDead;

        // Watching: send this frame's inputs before the physics step runs.
        if (alive && bot.watching) {
            bot.applyFrame(this);
        }

        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

        if (alive) bot.frame++;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto& bot = ReplayBot::get();

        if (isPlayLayerInstance(this)) {
            // While a clip plays, ignore the real player's presses.
            if (bot.watching && !bot.injecting && down) {
                return;
            }
            if (!bot.watching && bot.recording && m_player1 && !m_player1->m_isDead) {
                bot.record(button, isPlayer1, down);
            }
            if (button == 1 && isPlayer1) {
                bot.onClick(down);
            }
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

// ----------------------------------------------------------------------
// PlayLayer: setup, respawns, level end, quit
// ----------------------------------------------------------------------
class $modify(ReplayPlayLayer, PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        ReplayBot::get().buildUi(this);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        ReplayBot::get().onReset(this);
    }

    void levelComplete() {
        auto& bot = ReplayBot::get();
        if (bot.watching) {
            bot.stopWatching("Replay finished");
        } else {
            bot.commitAttempt(this, true);
        }
        PlayLayer::levelComplete();
    }

    void onQuit() {
        auto& bot = ReplayBot::get();
        if (bot.watching) {
            bot.stopWatching("");
        } else {
            bot.commitAttempt(this, false);
        }
        PlayLayer::onQuit();
    }
};
