#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

// This first scaffold intentionally performs no level edits, deletions, or
// online requests. The cleaner will remain read-only until backup and restore
// have been implemented and tested independently.
class $modify(LevelManagerMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto* bottomMenu = this->getChildByID("bottom-menu");
        if (!bottomMenu) {
            log::warn("Level Manager: could not find the main menu button row");
            return true;
        }

        auto* sprite = ButtonSprite::create(
            "Level Manager", 100, true, "goldFont.fnt",
            "GJ_button_01.png", 30.f, 0.7f
        );
        if (!sprite) return true;

        auto* item = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(LevelManagerMenuLayer::onOpenLevelManager)
        );
        if (!item) return true;

        item->setID("level-manager-button");
        bottomMenu->addChild(item);
        bottomMenu->updateLayout();
        return true;
    }

    void onOpenLevelManager(CCObject*) {
        FLAlertLayer::create(
            "Level Manager",
            "Welcome!\n\n"
            "Empty Level Cleaner: safety-first development\n"
            "Follower Counter: planned\n"
            "Pinned User Levels: planned\n\n"
            "The cleaner is currently read-only. It will not delete or modify "
            "any levels in this version.",
            "OK"
        )->show();
    }
};
