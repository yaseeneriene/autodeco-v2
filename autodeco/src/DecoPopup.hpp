#pragma once
#include <Geode/Geode.hpp>
#include "Deco.hpp"

using namespace geode::prelude;

// Scissor-clipped container used for the live preview window.
class ClipNode : public CCNode {
public:
    static ClipNode* create(CCSize size);
    void visit() override;
};

class DecoPopup : public Popup {
protected:
    EditorUI*  m_editor = nullptr;
    deco::Grid m_grid;
    size_t     m_sourceObjects = 0;
    int        m_blockId = 0;          // most common solid block id in the selection

    int      m_style   = 0;
    float    m_vDensity = .43f, m_vSize = .40f, m_vHue = 0.f;   // slider positions 0..1
    uint32_t m_seed    = 1;
    bool     m_ready   = false;

    std::vector<CCNode*> m_frames;
    CCDrawNode*          m_blockNode = nullptr;
    CCDrawNode*          m_addNode   = nullptr;
    CCLabelBMFont*       m_info      = nullptr;
    CCLabelBMFont*       m_styleLbl  = nullptr;

    bool init(EditorUI* ui);
    void keyDown(enumKeyCodes key, double timestamp) override;

    deco::Params params(size_t cap) const;
    void refresh();
    void drawPreview();

    void onStyle(CCObject* sender);
    void onSlider(CCObject* sender);
    void onReroll(CCObject*);
    void onApply(CCObject*);
    void markReady();

public:
    static DecoPopup* create(EditorUI* ui);
    static void open(EditorUI* ui);
};
