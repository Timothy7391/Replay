#include "ReplayPopup.hpp"
#include "ReplayBot.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace replaymod {

    // Closes the pause menu and restarts the level from the start.
    static void restartFromPause() {
        if (auto scene = CCScene::get()) {
            if (auto pause = scene->getChildByType<PauseLayer>(0)) {
                pause->onRestart(nullptr);
            }
        }
    }

    ReplayPopup* ReplayPopup::create() {
        auto ret = new ReplayPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    void ReplayPopup::closeMenu() {
        this->onClose(nullptr);
    }

    bool ReplayPopup::init() {
        if (!Popup::init(330.f, 290.f)) return false;

        this->setTitle("REPLAY");

        auto size = m_mainLayer->getContentSize();
        auto pl = PlayLayer::get();
        auto& bot = ReplayBot::get();

        // ---- Row 1: record-from percent  [-]  25%  [+] ----
        auto minusSpr = ButtonSprite::create("-", 30, true, "goldFont.fnt", "GJ_button_02.png", 28.f, 0.8f);
        auto minusBtn = CCMenuItemSpriteExtra::create(minusSpr, this, menu_selector(ReplayPopup::onMinus));
        m_buttonMenu->addChildAtPosition(minusBtn, Anchor::Center, { -110, 98 });

        auto plusSpr = ButtonSprite::create("+", 30, true, "goldFont.fnt", "GJ_button_01.png", 28.f, 0.8f);
        auto plusBtn = CCMenuItemSpriteExtra::create(plusSpr, this, menu_selector(ReplayPopup::onPlus));
        m_buttonMenu->addChildAtPosition(plusBtn, Anchor::Center, { 110, 98 });

        m_pctLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_pctLabel->setScale(0.45f);
        m_mainLayer->addChildAtPosition(m_pctLabel, Anchor::Center, { 0, 98 });

        // ---- Row 2: toggles ----
        auto overlaySpr = ButtonSprite::create("Overlay", 130, true, "bigFont.fnt", "GJ_button_04.png", 26.f, 0.5f);
        auto overlayBtn = CCMenuItemSpriteExtra::create(overlaySpr, this, menu_selector(ReplayPopup::onToggleOverlay));
        m_buttonMenu->addChildAtPosition(overlayBtn, Anchor::Center, { -75, 66 });

        auto hudSpr = ButtonSprite::create("Status", 130, true, "bigFont.fnt", "GJ_button_04.png", 26.f, 0.5f);
        auto hudBtn = CCMenuItemSpriteExtra::create(hudSpr, this, menu_selector(ReplayPopup::onToggleHud));
        m_buttonMenu->addChildAtPosition(hudBtn, Anchor::Center, { 75, 66 });

        m_overlayLabel = CCLabelBMFont::create("", "chatFont.fnt");
        m_overlayLabel->setScale(0.6f);
        m_mainLayer->addChildAtPosition(m_overlayLabel, Anchor::Center, { -75, 46 });

        m_hudLabel = CCLabelBMFont::create("", "chatFont.fnt");
        m_hudLabel->setScale(0.6f);
        m_mainLayer->addChildAtPosition(m_hudLabel, Anchor::Center, { 75, 46 });

        // ---- Clip list ----
        CCSize listSize { 290.f, 105.f };

        auto bg = CCScale9Sprite::create("square02b_001.png", { 0, 0, 80, 80 });
        bg->setColor({ 0, 0, 0 });
        bg->setOpacity(110);
        bg->setContentSize(listSize);
        m_mainLayer->addChildAtPosition(bg, Anchor::Center, { 0, -42 });

        auto heading = CCLabelBMFont::create("Clips for this level", "bigFont.fnt");
        heading->setScale(0.35f);
        heading->setOpacity(200);
        m_mainLayer->addChildAtPosition(heading, Anchor::Center, { 0, 22 });

        std::vector<Clip> clips;
        if (pl) clips = ReplayBot::listClips(pl->m_level->m_levelID.value());

        if (!pl) {
            auto lbl = CCLabelBMFont::create("Open a level to see and\nwatch your clips.", "chatFont.fnt");
            lbl->setAlignment(kCCTextAlignmentCenter);
            m_mainLayer->addChildAtPosition(lbl, Anchor::Center, { 0, -42 });
        } else if (clips.empty()) {
            auto lbl = CCLabelBMFont::create(
                "No clips for this level yet.\nReach the record percent and\nyour attempt shows up here!",
                "chatFont.fnt"
            );
            lbl->setAlignment(kCCTextAlignmentCenter);
            m_mainLayer->addChildAtPosition(lbl, Anchor::Center, { 0, -42 });
        } else {
            auto scroll = ScrollLayer::create(listSize);
            scroll->setPosition({ (size.width - listSize.width) / 2.f, size.height / 2.f - 42.f - listSize.height / 2.f });
            scroll->m_contentLayer->setLayout(
                ColumnLayout::create()
                    ->setAxisReverse(true)
                    ->setAutoGrowAxis(listSize.height)
                    ->setGap(4.f)
            );

            for (auto const& clip : clips) {
                auto row = CCMenu::create();
                row->setContentSize({ listSize.width, 32.f });

                std::string text = clip.complete
                    ? fmt::format("COMPLETE  -  {}", ReplayBot::timeString(clip.time))
                    : fmt::format("{}%  -  {}", static_cast<int>(clip.percent), ReplayBot::timeString(clip.time));

                auto watchSpr = ButtonSprite::create(text.c_str(), 210, true, "bigFont.fnt", "GJ_button_04.png", 28.f, 0.5f);
                auto watchBtn = CCMenuItemSpriteExtra::create(watchSpr, this, menu_selector(ReplayPopup::onWatch));
                watchBtn->setUserObject("path", CCString::create(clip.file.string()));
                row->addChildAtPosition(watchBtn, Anchor::Center, { -30, 0 });

                auto delSpr = ButtonSprite::create("X", 28, true, "bigFont.fnt", "GJ_button_06.png", 28.f, 0.6f);
                auto delBtn = CCMenuItemSpriteExtra::create(delSpr, this, menu_selector(ReplayPopup::onDelete));
                delBtn->setUserObject("path", CCString::create(clip.file.string()));
                row->addChildAtPosition(delBtn, Anchor::Center, { 120, 0 });

                scroll->m_contentLayer->addChild(row);
            }
            scroll->m_contentLayer->updateLayout();
            scroll->moveToTop();
            m_mainLayer->addChild(scroll);
        }

        // ---- Footer ----
        if (bot.watching) {
            auto stopSpr = ButtonSprite::create("Stop Watching", 150, true, "goldFont.fnt", "GJ_button_02.png", 30.f, 0.7f);
            auto stopBtn = CCMenuItemSpriteExtra::create(stopSpr, this, menu_selector(ReplayPopup::onStop));
            m_buttonMenu->addChildAtPosition(stopBtn, Anchor::Bottom, { 0, 24 });
        } else {
            auto tip = CCLabelBMFont::create("Press Right Shift to open / close this menu", "chatFont.fnt");
            tip->setScale(0.6f);
            tip->setOpacity(160);
            m_mainLayer->addChildAtPosition(tip, Anchor::Bottom, { 0, 22 });
        }

        this->refreshLabels();
        return true;
    }

    void ReplayPopup::refreshLabels() {
        auto mod = Mod::get();
        int pct = static_cast<int>(mod->getSettingValue<double>("min-percent") + 0.5);
        m_pctLabel->setString(fmt::format("Record from {}%", pct).c_str());
        m_overlayLabel->setString(mod->getSettingValue<bool>("overlay-live") ? "Click overlay: ON" : "Click overlay: OFF");
        m_hudLabel->setString(mod->getSettingValue<bool>("show-hud") ? "Status label: ON" : "Status label: OFF");
    }

    void ReplayPopup::onMinus(CCObject*) {
        double v = Mod::get()->getSettingValue<double>("min-percent");
        v = std::clamp(v - 5.0, 0.0, 100.0);
        Mod::get()->setSettingValue<double>("min-percent", v);
        this->refreshLabels();
    }

    void ReplayPopup::onPlus(CCObject*) {
        double v = Mod::get()->getSettingValue<double>("min-percent");
        v = std::clamp(v + 5.0, 0.0, 100.0);
        Mod::get()->setSettingValue<double>("min-percent", v);
        this->refreshLabels();
    }

    void ReplayPopup::onToggleOverlay(CCObject*) {
        bool v = Mod::get()->getSettingValue<bool>("overlay-live");
        Mod::get()->setSettingValue<bool>("overlay-live", !v);
        this->refreshLabels();
    }

    void ReplayPopup::onToggleHud(CCObject*) {
        bool v = Mod::get()->getSettingValue<bool>("show-hud");
        Mod::get()->setSettingValue<bool>("show-hud", !v);
        this->refreshLabels();
    }

    void ReplayPopup::onWatch(CCObject* sender) {
        auto node = static_cast<CCNode*>(sender);
        auto str = static_cast<CCString*>(node->getUserObject("path"));
        auto pl = PlayLayer::get();
        if (!str || !pl) return;

        Clip clip;
        std::string error;
        if (!ReplayBot::loadClip(std::filesystem::path(std::string(str->getCString())), clip, error)) {
            FLAlertLayer::create("REPLAY", error.c_str(), "OK")->show();
            return;
        }

        ReplayBot::get().startWatching(pl, std::move(clip));
        Notification::create("REPLAY: watching clip (practice mode)", NotificationIcon::Success)->show();

        this->onClose(nullptr);
        restartFromPause();
    }

    void ReplayPopup::onDelete(CCObject* sender) {
        auto node = static_cast<CCNode*>(sender);
        auto str = static_cast<CCString*>(node->getUserObject("path"));
        if (!str) return;

        std::error_code ec;
        std::filesystem::remove(std::filesystem::path(std::string(str->getCString())), ec);

        // reopen to refresh the list
        this->onClose(nullptr);
        if (auto popup = ReplayPopup::create()) popup->show();
    }

    void ReplayPopup::onStop(CCObject*) {
        ReplayBot::get().stopWatching("Stopped watching");
        this->onClose(nullptr);
    }

}
