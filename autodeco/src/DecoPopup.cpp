#include "DecoPopup.hpp"
#include <Geode/ui/Notification.hpp>
#include <Geode/binding/UndoObject.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/Slider.hpp>
#include <Geode/binding/SliderThumb.hpp>
#include <Geode/binding/ButtonSprite.hpp>
#include <algorithm>
#include <map>
#include <cstdlib>
#include <ctime>

// ------------------------------------------------------------ ClipNode ------
ClipNode* ClipNode::create(CCSize size) {
    auto ret = new ClipNode();
    if (ret->init()) {
        ret->setContentSize(size);
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

void ClipNode::visit() {
    glEnable(GL_SCISSOR_TEST);
    auto bl = this->convertToWorldSpace({0.f, 0.f});
    auto tr = this->convertToWorldSpace({this->getContentSize().width, this->getContentSize().height});
    CCEGLView::get()->setScissorInPoints(bl.x, bl.y, tr.x - bl.x, tr.y - bl.y);
    CCNode::visit();
    glDisable(GL_SCISSOR_TEST);
}

// ------------------------------------------------------ selection -> grid ---
static size_t collectGrid(EditorUI* ui, deco::Grid& grid, int& dominantId) {
    grid = deco::Grid();
    dominantId = 0;
    std::map<int, int> tally;
    auto arr = ui->getSelectedObjects();
    if (!arr || arr->count() == 0) return 0;
    bool solidOnly = Mod::get()->getSettingValue<bool>("solid-only");
    size_t used = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (auto obj : CCArrayExt<GameObject*>(arr)) {
            if (!obj || obj->m_isTrigger) continue;
            auto t = obj->m_objectType;
            if (pass == 0 && solidOnly && t != GameObjectType::Solid && t != GameObjectType::Slope) continue;

            CCRect rect = obj->getObjectRect();
            CCPoint pos = obj->getPosition();
            if (rect.size.width < 6.f || rect.size.height < 6.f)
                rect = CCRect(pos.x - 15.f, pos.y - 15.f, 30.f, 30.f);
            int x0 = int(std::floor((rect.origin.x + 2.f) / deco::U));
            int x1 = int(std::floor((rect.origin.x + rect.size.width - 2.f) / deco::U));
            int y0 = int(std::floor((rect.origin.y + 2.f) / deco::U));
            int y1 = int(std::floor((rect.origin.y + rect.size.height - 2.f) / deco::U));
            x1 = std::max(x1, x0); y1 = std::max(y1, y0);
            if ((x1 - x0 + 1) * (y1 - y0 + 1) > 400) { x1 = x0; y1 = y0; }
            for (int x = x0; x <= x1; ++x)
                for (int y = y0; y <= y1; ++y) grid.add(x, y);
            if (t == GameObjectType::Solid && (x1 - x0) == 0 && (y1 - y0) == 0) ++tally[obj->m_objectID];
            ++used;
        }
        if (used > 0 || !solidOnly) break;   // nothing solid selected -> fall back to everything
    }
    int best = 0;
    for (auto& kv : tally) if (kv.second > best) { best = kv.second; dominantId = kv.first; }
    return used;
}

// ----------------------------------------------------------------- popup ----
DecoPopup* DecoPopup::create(EditorUI* ui) {
    auto ret = new DecoPopup();
    if (ret->init(ui)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

void DecoPopup::open(EditorUI* ui) {
    if (!ui) return;
    if (auto p = DecoPopup::create(ui)) p->show();
}

deco::Params DecoPopup::params(size_t cap) const {
    deco::Params p;
    p.density = .25f + m_vDensity * 1.75f;
    p.size    = .6f + m_vSize * 1.0f;
    p.hue     = m_vHue * 360.f;
    p.seed    = m_seed;
    p.cap     = cap;
    return p;
}

bool DecoPopup::init(EditorUI* ui) {
    if (!Popup::init(440.f, 300.f)) return false;
    m_editor = ui;
    this->setID("auto-deco-popup"_spr);
    this->setTitle("Auto Decorate");

    m_style    = std::clamp(int(Mod::get()->getSavedValue<int64_t>("style", 0)), 0, int(deco::styles().size()) - 1);
    m_vDensity = float(Mod::get()->getSavedValue<double>("v-density", .43));
    m_vSize    = float(Mod::get()->getSavedValue<double>("v-size", .40));
    m_vHue     = float(Mod::get()->getSavedValue<double>("v-hue", 0.));
    m_seed     = uint32_t(std::time(nullptr)) ^ 0x9e3779b9u;

    m_sourceObjects = collectGrid(ui, m_grid, m_blockId);

    // ---- style cards (2 x 4 grid) ----
    const auto& list = deco::styles();
    for (int i = 0; i < int(list.size()); ++i) {
        int col = i % 2, row = i / 2;
        float cx = 64.f + col * 104.f, cy = 226.f - row * 48.f;
        auto& st = list[i];
        auto p0 = st.palette[0];

        auto card = CCNode::create();
        card->setContentSize({98.f, 42.f});
        card->setAnchorPoint({.5f, .5f});

        auto frame = CCScale9Sprite::create("square02b_001.png");
        frame->setContentSize({104.f, 48.f});
        frame->setPosition({49.f, 21.f});
        frame->setColor(ccc3(GLubyte(p0.r), GLubyte(p0.g), GLubyte(p0.b)));
        card->addChild(frame, 0);
        m_frames.push_back(frame);

        auto bg = CCScale9Sprite::create("square02b_001.png");
        bg->setContentSize({96.f, 40.f});
        bg->setPosition({49.f, 21.f});
        bg->setColor(ccc3(16, 18, 28));
        bg->setOpacity(240);
        card->addChild(bg, 1);

        auto name = CCLabelBMFont::create(st.name, "bigFont.fnt");
        name->limitLabelWidth(88.f, .42f, .2f);
        name->setPosition({49.f, 31.f});
        card->addChild(name, 2);

        auto tag = CCLabelBMFont::create(st.tag, "chatFont.fnt");
        tag->setScale(.5f);
        tag->setColor(ccc3(150, 158, 185));
        tag->setPosition({49.f, 19.f});
        card->addChild(tag, 2);

        for (size_t k = 0; k < st.palette.size() && k < 6; ++k) {
            auto c = st.palette[k];
            auto sw = CCLayerColor::create(ccc4(GLubyte(c.r), GLubyte(c.g), GLubyte(c.b), 255), 12.f, 5.f);
            sw->setPosition({8.f + k * 14.f, 6.f});
            card->addChild(sw, 2);
        }

        auto item = CCMenuItemSpriteExtra::create(card, nullptr, this, menu_selector(DecoPopup::onStyle));
        item->setTag(i);
        m_buttonMenu->addChildAtPosition(item, Anchor::BottomLeft, {cx, cy});
    }

    // ---- reroll button in the 8th grid slot ----
    {
        auto spr = ButtonSprite::create("Reroll", 80, true, "bigFont.fnt", "GJ_button_02.png", 34.f, .6f);
        auto btn = CCMenuItemSpriteExtra::create(spr, nullptr, this, menu_selector(DecoPopup::onReroll));
        m_buttonMenu->addChildAtPosition(btn, Anchor::BottomLeft, {168.f, 82.f});
    }

    auto hint = CCLabelBMFont::create("Select blocks, then press K", "chatFont.fnt");
    hint->setScale(.5f);
    hint->setColor(ccc3(150, 158, 185));
    m_mainLayer->addChildAtPosition(hint, Anchor::BottomLeft, {116.f, 38.f});

    // ---- live preview window ----
    {
        auto panel = ClipNode::create({196.f, 120.f});
        panel->setAnchorPoint({0.f, 0.f});

        auto bg = CCScale9Sprite::create("square02b_001.png");
        bg->setContentSize({196.f, 120.f});
        bg->setPosition({98.f, 60.f});
        bg->setColor(ccc3(6, 7, 14));
        panel->addChild(bg, 0);

        m_blockNode = CCDrawNode::create();
        panel->addChild(m_blockNode, 1);
        m_addNode = CCDrawNode::create();
        panel->addChild(m_addNode, 2);

        m_mainLayer->addChildAtPosition(panel, Anchor::BottomLeft, {232.f, 148.f});

        m_styleLbl = CCLabelBMFont::create("", "goldFont.fnt");
        m_styleLbl->setScale(.45f);
        m_styleLbl->setAnchorPoint({1.f, .5f});
        m_mainLayer->addChildAtPosition(m_styleLbl, Anchor::BottomLeft, {426.f, 262.f}, false);
        m_styleLbl->setZOrder(10);
    }

    // ---- sliders ----
    auto addSlider = [&](char const* label, float y, int tag, float value) {
        auto lbl = CCLabelBMFont::create(label, "bigFont.fnt");
        lbl->setScale(.36f);
        lbl->setAnchorPoint({0.f, .5f});
        m_mainLayer->addChildAtPosition(lbl, Anchor::BottomLeft, {232.f, y});
        auto sl = Slider::create(this, menu_selector(DecoPopup::onSlider), .5f);
        sl->setValue(value);
        sl->getThumb()->setTag(tag);
        m_mainLayer->addChildAtPosition(sl, Anchor::BottomLeft, {350.f, y});
    };
    addSlider("Density", 124.f, 0, m_vDensity);
    addSlider("Size",    100.f, 1, m_vSize);
    addSlider("Hue",      76.f, 2, m_vHue);

    // ---- info + apply ----
    m_info = CCLabelBMFont::create("", "chatFont.fnt");
    m_info->setScale(.55f);
    m_info->setAnchorPoint({0.f, .5f});
    m_mainLayer->addChildAtPosition(m_info, Anchor::BottomLeft, {232.f, 52.f});

    auto applySpr = ButtonSprite::create("Decorate!", 110, true, "goldFont.fnt", "GJ_button_01.png", 32.f, .8f);
    auto applyBtn = CCMenuItemSpriteExtra::create(applySpr, nullptr, this, menu_selector(DecoPopup::onApply));
    m_buttonMenu->addChildAtPosition(applyBtn, Anchor::BottomLeft, {350.f, 24.f});

    this->refresh();

    // ignore the very K press that opened us
    this->runAction(CCSequence::create(
        CCDelayTime::create(.25f),
        CCCallFunc::create(this, callfunc_selector(DecoPopup::markReady)),
        nullptr
    ));
    return true;
}

void DecoPopup::markReady() { m_ready = true; }

void DecoPopup::keyDown(enumKeyCodes key, double timestamp) {
    if (key == KEY_K) { if (m_ready) this->onClose(nullptr); return; }
    if (key == KEY_Enter) { this->onApply(nullptr); return; }
    Popup::keyDown(key, timestamp);
}

void DecoPopup::onStyle(CCObject* sender) {
    m_style = static_cast<CCNode*>(sender)->getTag();
    Mod::get()->setSavedValue<int64_t>("style", m_style);
    this->refresh();
}

void DecoPopup::onSlider(CCObject* sender) {
    auto thumb = static_cast<SliderThumb*>(sender);
    float v = thumb->getValue();
    switch (thumb->getTag()) {
        case 0: m_vDensity = v; Mod::get()->setSavedValue<double>("v-density", v); break;
        case 1: m_vSize    = v; Mod::get()->setSavedValue<double>("v-size", v);    break;
        case 2: m_vHue     = v; Mod::get()->setSavedValue<double>("v-hue", v);     break;
        default: break;
    }
    this->refresh();
}

void DecoPopup::onReroll(CCObject*) {
    m_seed = m_seed * 1664525u + 1013904223u + uint32_t(std::rand());
    this->refresh();
}

void DecoPopup::refresh() {
    for (size_t i = 0; i < m_frames.size(); ++i) m_frames[i]->setVisible(int(i) == m_style);
    m_styleLbl->setString(deco::styles()[m_style].name);
    this->drawPreview();

    if (m_grid.empty()) {
        m_info->setString("Nothing selected - select blocks first");
        m_info->setColor(ccc3(255, 150, 120));
    } else {
        size_t cap = size_t(Mod::get()->getSettingValue<int64_t>("max-objects"));
        auto res = deco::generate(m_style, m_grid, params(cap));
        std::string s = std::to_string(m_grid.size()) + " cells  >  " + std::to_string(res.pieces.size() + res.palette.size()) + " objects";
        if (res.capped) s += " (capped)";
        m_info->setString(s.c_str());
        m_info->setColor(res.capped ? ccc3(255, 210, 110) : ccc3(170, 235, 190));
    }
}

void DecoPopup::drawPreview() {
    static const deco::Grid demo = [] {
        deco::Grid g;
        for (int x = 0; x < 9; ++x) g.add(x, 0);
        g.add(3, 1); g.add(4, 1); g.add(7, 1); g.add(7, 2);
        return g;
    }();

    auto res = deco::generate(m_style, demo, params(1800));
    std::stable_sort(res.pieces.begin(), res.pieces.end(), [](auto& a, auto& b) {
        return a.z != b.z ? a.z < b.z : a.zo < b.zo;
    });
    m_blockNode->clear();
    m_addNode->clear();

    const float ps = .42f, PW = 196.f, PH = 120.f;
    auto tx = [&](float x) { return PW * .5f + (x - 135.f) * ps; };
    auto ty = [&](float y) { return 34.f + y * ps; };

    for (auto& c : demo.list()) {
        float x0 = tx(c.first * deco::U), x1 = tx((c.first + 1) * deco::U), y0 = ty(c.second * deco::U), y1 = ty((c.second + 1) * deco::U);
        CCPoint v[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
        m_blockNode->drawPolygon(v, 4, ccc4f(.10f, .11f, .16f, 1.f), .7f, ccc4f(.42f, .46f, .58f, 1.f));
    }

    // One draw node, painter's order. Premultiplied colours: alpha 0 => additive glow, alpha 1 => solid.
    for (auto& q : res.pieces) {
        float cx = tx(q.x), cy = ty(q.y);
        float ext = std::max(q.w, q.h) * .5f * ps;
        if (cx < -ext || cx > PW + ext || cy < -ext || cy > PH + ext) continue;
        auto& col = res.palette[size_t(q.col)];
        float a = std::clamp(col.a, 0.f, 1.f);
        float r = col.r / 255.f, g = col.g / 255.f, b = col.b / 255.f;
        float th = deco::rad(q.rot), ct = std::cos(th), st = std::sin(th);
        auto place = [&](float px, float py) { return CCPoint{cx + (px * ct + py * st) * ps, cy + (-px * st + py * ct) * ps}; };

        if (q.kind == deco::K_DOT) {
            constexpr int N = 12;
            CCPoint v[N];
            for (int k = 0; k < N; ++k) {
                float t = 2.f * deco::PI * k / N;
                v[k] = place(std::cos(t) * q.w * .5f, std::sin(t) * q.h * .5f);
            }
            ccColor4F c = col.blend ? ccc4f(r * a, g * a, b * a, .004f) : ccc4f(r, g, b, 1.f);
            m_addNode->drawPolygon(v, N, c, 0.f, ccc4f(0.f, 0.f, 0.f, 0.f));
            continue;
        }

        CCPoint v[4]; unsigned n = 4;
        float hw = q.w * .5f, hh = q.h * .5f;
        if (q.kind == deco::K_BLOCK) {
            v[0] = place(-hw, -hh); v[1] = place(hw, -hh); v[2] = place(hw, hh); v[3] = place(-hw, hh);
        } else {                                   // spike: triangle standing on its base
            v[0] = place(-hw, -hh); v[1] = place(hw, -hh); v[2] = place(0.f, hh); n = 3;
        }
        if (col.blend) {   // glowing outline only; the dark interior adds nothing
            m_addNode->drawPolygon(v, n, ccc4f(r * a * .12f, g * a * .12f, b * a * .12f, .004f), .8f,
                                   ccc4f(r * a, g * a, b * a, .004f));
        } else {           // solid, opaque, with a slightly lighter rim
            m_addNode->drawPolygon(v, n, ccc4f(r, g, b, 1.f), .6f,
                                   ccc4f(std::min(1.f, r * 1.7f + .08f), std::min(1.f, g * 1.7f + .08f), std::min(1.f, b * 1.7f + .08f), 1.f));
        }
    }
}

void DecoPopup::onApply(CCObject*) {
    auto warn = [](char const* msg) { Notification::create(msg, NotificationIcon::Warning)->show(); };

    auto lel = m_editor->m_editorLayer;
    if (!lel) return;
    if (m_grid.empty()) return warn("Select some blocks first!");

    // -- resolve the real game objects every piece is made of --
    deco::Shapes shapes;
    auto resolve = [&](int kind, int id) -> bool {
        auto probe = GameObject::createWithKey(id);
        if (!probe) return false;
        float w = probe->getContentSize().width, h = probe->getContentSize().height;
        shapes.k[kind].id = id;
        shapes.k[kind].w  = w < 2.f ? 30.f : w;
        shapes.k[kind].h  = h < 2.f ? 30.f : h;
        return true;
    };
    int dotId = int(Mod::get()->getSettingValue<int64_t>("shape-id"));
    int blkSetting = int(Mod::get()->getSettingValue<int64_t>("block-id"));
    int blockId = blkSetting > 0 ? blkSetting : (m_blockId > 0 ? m_blockId : 1);
    if (!resolve(deco::K_DOT, dotId))   return warn("Soft-dot object ID is invalid - check the mod settings.");
    if (!resolve(deco::K_BLOCK, blockId) && !resolve(deco::K_BLOCK, 1)) return warn("No usable block object found.");
    if (!resolve(deco::K_SPIKE, 8))     return warn("Could not load the spike object.");
    if (!resolve(deco::K_MINI, 39))     { shapes.k[deco::K_MINI] = shapes.k[deco::K_SPIKE]; }
    // blocks are measured against a 1x1 cell no matter what art they use
    if (shapes.k[deco::K_BLOCK].w > 45.f || shapes.k[deco::K_BLOCK].h > 45.f) { shapes.k[deco::K_BLOCK].w = shapes.k[deco::K_BLOCK].h = 30.f; }

    // -- generate --
    size_t cap = size_t(Mod::get()->getSettingValue<int64_t>("max-objects"));
    auto res = deco::generate(m_style, m_grid, params(cap));
    if (res.pieces.empty()) return warn("Nothing to generate for this selection.");

    // -- allocate a fresh block of colour channels so repeated runs never overwrite each other --
    int n = int(res.palette.size());
    int first = int(Mod::get()->getSettingValue<int64_t>("base-channel"));
    int base = int(Mod::get()->getSavedValue<int64_t>("next-channel", 0));
    if (base < first || base + n > 999) base = std::min(first, 999 - n);
    Mod::get()->setSavedValue<int64_t>("next-channel", base + n);

    float tx = m_grid.minX * deco::U - 60.f;
    float ty = (m_grid.maxY + 1) * deco::U + 150.f;
    std::string str = deco::buildObjectString(res, shapes, base, tx, ty);

    auto created = lel->createObjectsFromString(gd::string(str), true, true);
    if (!created || created->count() == 0) return warn("The editor refused to create the objects.");

    lel->addToUndoList(UndoObject::createWithArray(created, UndoCommand::Paste), false);
    m_editor->deselectAll();
    m_editor->selectObjects(created, true);

    Notification::create(
        "Added " + std::to_string(created->count()) + " decoration objects (Ctrl+Z to undo)",
        NotificationIcon::Success
    )->show();
    this->onClose(nullptr);
}
