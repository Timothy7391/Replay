#pragma once

#include <Geode/Geode.hpp>

namespace replaymod {

    // The REPLAY menu (opened with Right Shift): settings + clips for the current level.
    class ReplayPopup : public geode::Popup {
    protected:
        cocos2d::CCLabelBMFont* m_pctLabel = nullptr;
        cocos2d::CCLabelBMFont* m_overlayLabel = nullptr;
        cocos2d::CCLabelBMFont* m_hudLabel = nullptr;

        bool init();
        void refreshLabels();

        void onMinus(cocos2d::CCObject*);
        void onPlus(cocos2d::CCObject*);
        void onToggleOverlay(cocos2d::CCObject*);
        void onToggleHud(cocos2d::CCObject*);
        void onWatch(cocos2d::CCObject* sender);
        void onDelete(cocos2d::CCObject* sender);
        void onStop(cocos2d::CCObject*);

    public:
        static ReplayPopup* create();
        void closeMenu();
    };

}
