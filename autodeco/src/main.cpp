#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include "DecoPopup.hpp"

using namespace geode::prelude;

class $modify(AutoDecoEditorUI, EditorUI) {
    bool init(LevelEditorLayer* lel) {
        if (!EditorUI::init(lel)) return false;

        // small "DECO" button: goes into the editor's undo menu if node-ids is installed,
        // otherwise floats on the left edge.
        auto bg = CCScale9Sprite::create("square02b_001.png");
        bg->setContentSize({52.f, 26.f});
        bg->setColor(ccc3(20, 24, 40));
        auto lbl = CCLabelBMFont::create("DECO", "goldFont.fnt");
        lbl->setScale(.5f);
        lbl->setPosition({26.f, 13.f});
        bg->setPosition({26.f, 13.f});
        auto node = CCNode::create();
        node->setContentSize({52.f, 26.f});
        node->setAnchorPoint({.5f, .5f});
        node->addChild(bg);
        node->addChild(lbl);

        auto btn = CCMenuItemSpriteExtra::create(node, nullptr, this, menu_selector(AutoDecoEditorUI::onAutoDeco));
        btn->setID("auto-deco-button"_spr);

        if (auto undoMenu = this->getChildByID("undo-menu")) {
            undoMenu->addChild(btn);
            undoMenu->updateLayout();
        } else {
            auto floatMenu = CCMenu::create();
            floatMenu->setPosition({0.f, 0.f});
            auto ws = CCDirector::get()->getWinSize();
            btn->setPosition({34.f, ws.height * .62f});
            floatMenu->addChild(btn);
            this->addChild(floatMenu, 50);
        }
        return true;
    }

    void onAutoDeco(CCObject*) { DecoPopup::open(this); }

    void keyDown(enumKeyCodes key, double timestamp) {
        if (key == KEY_K) {
            auto scene = CCDirector::get()->getRunningScene();
            // don't steal K while any popup / text prompt is open
            if (scene && !scene->getChildByType<FLAlertLayer>(0)) {
                DecoPopup::open(this);
                return;
            }
        }
        EditorUI::keyDown(key, timestamp);
    }
};
