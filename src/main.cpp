#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>

using namespace geode::prelude;

// xatextk: if you press early and let go, the button stays held for a few
// physics ticks so the tap can still fire on landing or on an orb.
// Ship and wave are left alone: delaying a release would change their path.

struct Pending { PlayerObject* player = nullptr; int left = 0; bool landed = false; };
static bool s_airPress[2];
static Pending s_pending[2];

static bool isSupported(PlayerObject* p) {
    return !(p->m_isShip || p->m_isDart);
}

static bool isAirMode(PlayerObject* p) { // UFO and swing act in mid-air
    return p->m_isBird || p->m_isSwing;
}

static void flush(int i) {
    auto p = s_pending[i].player;
    s_pending[i] = {};
    if (p) p->releaseButton(PlayerButton::Jump);
}

class $modify(GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        int i = isPlayer1 ? 0 : 1;
        auto p = isPlayer1 ? m_player1 : m_player2;
        bool isJump = button == static_cast<int>(PlayerButton::Jump);

        if (isJump && down) {
            if (s_pending[i].player) flush(i);
            // remember whether this press was early (made in the air)
            s_airPress[i] = p && !p->m_isOnGround;
        }

        bool enabled = Mod::get()->getSettingValue<bool>("enabled");
        if (isJump && !down && enabled && s_airPress[i] && PlayLayer::get() &&
            p && isSupported(p) && (isAirMode(p) || !p->m_isOnGround)) {
            int ticks = static_cast<int>(Mod::get()->getSettingValue<int64_t>("ticks"));
            s_pending[i] = { p, ticks };
            return; // hold the release back
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PlayerObject) {
    void update(float dt) {
        PlayerObject::update(dt);
        for (int i = 0; i < 2; i++) {
            if (s_pending[i].player != this) continue;
            s_pending[i].left--; // one call = one physics tick
            if (m_isOnGround) s_pending[i].landed = true;
            bool jumped = !isAirMode(this) && s_pending[i].landed && !m_isOnGround;
            if (s_pending[i].left <= 0 || jumped || !isSupported(this)) flush(i);
        }
    }
};

class $modify(PlayLayer) {
    void resetLevel() {
        for (int i = 0; i < 2; i++) flush(i);
        PlayLayer::resetLevel();
    }
    void onQuit() {
        s_pending[0] = {};
        s_pending[1] = {};
        PlayLayer::onQuit();
    }
};

static bool s_menuOpen = false;

class XatextkMenu : public geode::Popup {
    TextInput* m_input = nullptr;
    ButtonSprite* m_toggle = nullptr;

    void setTicks(int value, bool updateText) {
        value = std::clamp(value, 1, 120);
        Mod::get()->setSettingValue<int64_t>("ticks", value);
        if (updateText) m_input->setString(std::to_string(value));
    }

    void button(char const* text, float x, float y, int delta) {
        auto item = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create(text), [this, delta](auto) {
                setTicks(static_cast<int>(Mod::get()->getSettingValue<int64_t>("ticks")) + delta, true);
            });
        item->setPosition({ x, y });
        m_buttonMenu->addChild(item);
    }

    bool init() {
        if (!Popup::init(320.f, 190.f)) return false;
        this->setTitle("xatextk");
        // place buttons by position, not by the default layout
        m_buttonMenu->setLayout(nullptr);

        auto label = CCLabelBMFont::create("Buffer ticks (1-120)", "bigFont.fnt");
        label->setScale(.4f);
        label->setPosition({ 160.f, 135.f });
        m_mainLayer->addChild(label);

        m_input = TextInput::create(70.f, "1-120");
        m_input->setCommonFilter(CommonFilter::Uint);
        m_input->setMaxCharCount(3);
        m_input->setString(std::to_string(Mod::get()->getSettingValue<int64_t>("ticks")));
        m_input->setCallback([this](std::string const& text) {
            int v = 0;
            for (char c : text) if (c >= '0' && c <= '9') v = v * 10 + (c - '0');
            if (v > 0) setTicks(v, v > 120);
        });
        m_input->setPosition({ 160.f, 100.f });
        m_mainLayer->addChild(m_input);

        button("-10", 45.f, 100.f, -10);
        button("-1", 95.f, 100.f, -1);
        button("+1", 225.f, 100.f, 1);
        button("+10", 275.f, 100.f, 10);

        m_toggle = ButtonSprite::create(Mod::get()->getSettingValue<bool>("enabled") ? "Buffer: ON" : "Buffer: OFF");
        auto item = CCMenuItemExt::createSpriteExtra(m_toggle, [this](auto) {
            bool on = !Mod::get()->getSettingValue<bool>("enabled");
            Mod::get()->setSettingValue<bool>("enabled", on);
            m_toggle->setString(on ? "Buffer: ON" : "Buffer: OFF");
        });
        item->setPosition({ 160.f, 45.f });
        m_buttonMenu->addChild(item);
        s_menuOpen = true;
        return true;
    }

public:
    static XatextkMenu* create() {
        auto ret = new XatextkMenu();
        if (ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
    ~XatextkMenu() { s_menuOpen = false; }
};

class $modify(CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double time) {
        if (key == KEY_F9 && down && !repeat && !s_menuOpen) {
            if (auto play = PlayLayer::get(); play && !play->m_isPaused) play->pauseGame(false);
            if (auto menu = XatextkMenu::create()) menu->show();
            return true;
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, time);
    }
};
#include <Geode/modify/PauseLayer.hpp>

class $modify(XatextkPause, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        this->addChild(menu, 100);

        auto button = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("xatextk"), [](auto) {
                if (auto popup = XatextkMenu::create()) popup->show();
            });
        button->setScale(.7f);
        button->m_baseScale = .7f;
        auto size = CCDirector::get()->getWinSize();
        button->setPosition({ 50.f, size.height - 25.f });
        menu->addChild(button);
    }
};
