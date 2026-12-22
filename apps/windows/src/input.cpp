// Teclado + controles. SDL_Gamepad cobre Xbox, PlayStation, Switch, 8BitDo e a enorme base de
// controles USB conhecidos; o que sobra (controle genérico sem mapeamento) é lido como joystick cru.
#include "common.hpp"
#include <set>
#include <cmath>

const char* BTN_ID[B_COUNT] = {"up", "down", "left", "right", "b", "a", "select", "start"};
int btn_retro_id(int b) {
    static const int ids[B_COUNT] = {4, 5, 6, 7, 0, 8, 2, 3};
    return ids[b];
}

namespace input {

static const int DEF_KEYS[B_COUNT] = {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
                                      SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_RETURN};
static const int DEF_PAD[B_COUNT] = {SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                                     SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
                                     SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START};
// controle genérico de 4 botões: 3º e 4º botão = B e A, 9º e 10º = Select e Start (contados do 1)
static const int DEF_JOY[B_COUNT] = {-1, -1, -1, -1, 2, 3, 9, 10};

static std::map<SDL_JoystickID, SDL_Gamepad*> pads;
static std::map<SDL_JoystickID, SDL_Joystick*> joys;   // só os sem mapeamento
static int cap_btn = -1;
static bool cap_pad = false;
static bool esc_flag = false;
static std::set<int> keys_down;

static int key(int b) { auto it = cfg.keys.find(BTN_ID[b]); return it == cfg.keys.end() ? DEF_KEYS[b] : it->second; }
static int padb(int b) { auto it = cfg.pad.find(BTN_ID[b]); return it == cfg.pad.end() ? DEF_PAD[b] : it->second; }
static int joyb(int b) { auto it = cfg.joy.find(BTN_ID[b]); return it == cfg.joy.end() ? DEF_JOY[b] : it->second; }

void init() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "0");
}

static void open_device(SDL_JoystickID id) {
    if (SDL_IsGamepad(id)) {
        if (!pads.count(id)) if (SDL_Gamepad* g = SDL_OpenGamepad(id)) pads[id] = g;
    } else if (!joys.count(id)) {
        if (SDL_Joystick* j = SDL_OpenJoystick(id)) joys[id] = j;
    }
}
static void close_device(SDL_JoystickID id) {
    if (pads.count(id)) { SDL_CloseGamepad(pads[id]); pads.erase(id); }
    if (joys.count(id)) { SDL_CloseJoystick(joys[id]); joys.erase(id); }
}

// troca de lugar se o mesmo botão já estava em outro
template <class F> static void assign(std::map<std::string, int>& m, int b, int v, F current) {
    for (int o = 0; o < B_COUNT; o++)
        if (o != b && current(o) == v) m[BTN_ID[o]] = current(b);
    m[BTN_ID[b]] = v;
    cap_btn = -1;
    cfg.save();
}

void event(const SDL_Event& e, bool game_active) {
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_JOYSTICK_ADDED: open_device(e.jdevice.which); break;
    case SDL_EVENT_GAMEPAD_REMOVED:
    case SDL_EVENT_JOYSTICK_REMOVED: close_device(e.jdevice.which); break;
    case SDL_EVENT_KEY_DOWN:
        if (e.key.repeat) break;
        if (cap_btn >= 0 && !cap_pad) {
            if (e.key.scancode != SDL_SCANCODE_ESCAPE) assign(cfg.keys, cap_btn, e.key.scancode, key);
            else cap_btn = -1;
            break;
        }
        if (cap_btn >= 0 && e.key.scancode == SDL_SCANCODE_ESCAPE) { cap_btn = -1; break; }
        if (e.key.scancode == SDL_SCANCODE_ESCAPE) esc_flag = true;
        keys_down.insert(e.key.scancode);
        break;
    case SDL_EVENT_KEY_UP: keys_down.erase(e.key.scancode); break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: keys_down.clear(); break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (cap_btn >= 0 && cap_pad) {
            int bt = e.gbutton.button;
            bool dir = bt >= SDL_GAMEPAD_BUTTON_DPAD_UP && bt <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
            if (bt == SDL_GAMEPAD_BUTTON_GUIDE) break;
            if (!dir || cap_btn <= B_RIGHT) assign(cfg.pad, cap_btn, bt, padb);
            break;
        }
        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE) esc_flag = true;
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        if (!joys.count(e.jbutton.which)) break;
        if (cap_btn >= 0 && cap_pad && cap_btn > B_RIGHT) assign(cfg.joy, cap_btn, e.jbutton.button + 1, joyb);
        break;
    }
    (void)game_active;
}

uint16_t test_bits = 0;

// tudo o que está apertado nos controles: botões do NES + confirmar/voltar dos menus
static uint16_t raw_pads() {
    uint16_t m = test_bits;
    auto set = [&](int b) { m |= 1 << btn_retro_id(b); };
    for (auto& [id, g] : pads) {
        for (int b = 0; b < B_COUNT; b++) if (SDL_GetGamepadButton(g, (SDL_GamepadButton)padb(b))) set(b);
        if (SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_SOUTH)) m |= NAV_OK;
        if (SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_EAST)) m |= NAV_BACK;
        // analógico esquerdo vale como direcional
        float x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX) / 32767.f, y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY) / 32767.f;
        if (y < -0.5f) set(B_UP);
        if (y > 0.5f) set(B_DOWN);
        if (x < -0.5f) set(B_LEFT);
        if (x > 0.5f) set(B_RIGHT);
    }
    for (auto& [id, j] : joys) {
        for (int b = B_B; b < B_COUNT; b++) {
            int n = joyb(b) - 1;
            if (n >= 0 && n < SDL_GetNumJoystickButtons(j) && SDL_GetJoystickButton(j, n)) {
                set(b);
                if (b == B_A) m |= NAV_OK;       // no genérico vale o que está configurado: A confirma, B volta
                if (b == B_B) m |= NAV_BACK;
            }
        }
        if (SDL_GetNumJoystickHats(j) > 0) {
            Uint8 h = SDL_GetJoystickHat(j, 0);
            if (h & SDL_HAT_UP) set(B_UP);
            if (h & SDL_HAT_DOWN) set(B_DOWN);
            if (h & SDL_HAT_LEFT) set(B_LEFT);
            if (h & SDL_HAT_RIGHT) set(B_RIGHT);
        }
        if (SDL_GetNumJoystickAxes(j) >= 2) {
            float x = SDL_GetJoystickAxis(j, 0) / 32767.f, y = SDL_GetJoystickAxis(j, 1) / 32767.f;
            if (y < -0.5f) set(B_UP);
            if (y > 0.5f) set(B_DOWN);
            if (x < -0.5f) set(B_LEFT);
            if (x > 0.5f) set(B_RIGHT);
        }
    }
    return m;
}

uint16_t mask(bool game_active) {
    // o botão que fechou o menu só volta a valer no jogo depois de solto
    static bool wait_release = true;
    if (!game_active || cap_btn >= 0) { wait_release = true; return 0; }
    uint16_t m = raw_pads() & 0x0FFF;
    if (wait_release) { if (m) m = 0; else wait_release = false; }
    for (int b = 0; b < B_COUNT; b++) if (keys_down.count(key(b))) m |= 1 << btn_retro_id(b);
    // sem cima+baixo ou esquerda+direita juntos (o jogo original não espera isso)
    if ((m & (1 << 4)) && (m & (1 << 5))) m &= ~(3 << 4);
    if ((m & (1 << 6)) && (m & (1 << 7))) m &= ~(3 << 6);
    return m;
}

Nav nav(bool game_active) {
    static bool armed = false, combo_prev = false;
    static uint16_t prev = 0;
    const uint16_t sel = 1 << btn_retro_id(B_SELECT), start = 1 << btn_retro_id(B_START);
    uint16_t r = raw_pads();
    Nav n;
    bool combo = false;
    for (auto& [id, g] : pads)
        combo |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_BACK) && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_START);
    bool back_edge = (r & NAV_BACK) && !(prev & NAV_BACK);
    if (cap_btn >= 0) {
        if (!cap_pad && back_edge) cap_btn = -1;      // desiste de escolher a tecla sem precisar do Esc
        armed = false;
    } else {
        n.menu = combo && !combo_prev;
        if (game_active || n.menu) armed = false;     // espera soltar o que abriu ou fechou o menu
        else if (!r) armed = true;
        if (armed) {
            n.held = r & sel ? (r & ~start) : r;
            n.back = back_edge;
        }
    }
    combo_prev = combo;
    prev = r;
    return n;
}

bool connected() { return !pads.empty() || !joys.empty() || SDL_getenv("PROPHECY_CONTROLE"); }

std::string key_name(int b) {
    int sc = key(b);
    switch (sc) {
    case SDL_SCANCODE_UP: return "\xE2\x86\x91";
    case SDL_SCANCODE_DOWN: return "\xE2\x86\x93";
    case SDL_SCANCODE_LEFT: return "\xE2\x86\x90";
    case SDL_SCANCODE_RIGHT: return "\xE2\x86\x92";
    case SDL_SCANCODE_RSHIFT: return L("Shift dir.", "Right Shift");
    case SDL_SCANCODE_LSHIFT: return L("Shift esq.", "Left Shift");
    case SDL_SCANCODE_RCTRL: return L("Ctrl dir.", "Right Ctrl");
    case SDL_SCANCODE_LCTRL: return L("Ctrl esq.", "Left Ctrl");
    case SDL_SCANCODE_SPACE: return L("Espaço", "Space");
    case SDL_SCANCODE_RETURN: return "Enter";
    }
    SDL_Keycode k = SDL_GetKeyFromScancode((SDL_Scancode)sc, SDL_KMOD_NONE, false);
    const char* n = SDL_GetKeyName(k);
    if (n && *n) return n;
    n = SDL_GetScancodeName((SDL_Scancode)sc);
    return n && *n ? n : "?";
}

bool generic_only() { return pads.empty() && !joys.empty(); }
bool dir_only_pad(int b) { return b <= B_RIGHT; }

static std::string sdl_button_name(int bt) {
    SDL_GamepadButtonLabel lab = SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN;
    if (!pads.empty()) lab = SDL_GetGamepadButtonLabel(pads.begin()->second, (SDL_GamepadButton)bt);
    switch (lab) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
    case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
    case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "\xC3\x97";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "\xE2\x97\x8B";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "\xE2\x96\xA1";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "\xE2\x96\xB3";
    default: break;
    }
    switch (bt) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "A / \xC3\x97";
    case SDL_GAMEPAD_BUTTON_EAST: return "B / \xE2\x97\x8B";
    case SDL_GAMEPAD_BUTTON_WEST: return "X / \xE2\x96\xA1";
    case SDL_GAMEPAD_BUTTON_NORTH: return "Y / \xE2\x96\xB3";
    case SDL_GAMEPAD_BUTTON_BACK: return "View / Share";
    case SDL_GAMEPAD_BUTTON_START: return "Menu / Options";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB / L1";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB / R1";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return L("Direcional \xE2\x86\x91", "D-pad \xE2\x86\x91");
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return L("Direcional \xE2\x86\x93", "D-pad \xE2\x86\x93");
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return L("Direcional \xE2\x86\x90", "D-pad \xE2\x86\x90");
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return L("Direcional \xE2\x86\x92", "D-pad \xE2\x86\x92");
    }
    const char* n = SDL_GetGamepadStringForButton((SDL_GamepadButton)bt);
    return n ? n : "?";
}

std::string pad_name(int b) {
    if (generic_only()) {
        if (b <= B_RIGHT) return L("Direcional", "D-pad");
        int n = joyb(b);
        return n > 0 ? std::string(L("Botão ", "Button ")) + std::to_string(n) : "\xE2\x80\x94";
    }
    return sdl_button_name(padb(b));
}
std::string nav_ok_name() { return generic_only() ? pad_name(B_A) : sdl_button_name(SDL_GAMEPAD_BUTTON_SOUTH); }
std::string nav_back_name() { return generic_only() ? pad_name(B_B) : sdl_button_name(SDL_GAMEPAD_BUTTON_EAST); }

std::string controller_name() {
    std::string s;
    for (auto& [id, g] : pads) { const char* n = SDL_GetGamepadName(g); if (!s.empty()) s += " + "; s += n ? n : "Gamepad"; }
    for (auto& [id, j] : joys) { const char* n = SDL_GetJoystickName(j); if (!s.empty()) s += " + "; s += n ? n : "Joystick"; }
    return s;
}

void begin_capture(int b, bool pad) { cap_btn = b; cap_pad = pad; }
bool capturing(int& b, bool& pad) { b = cap_btn; pad = cap_pad; return cap_btn >= 0; }
void cancel_capture() { cap_btn = -1; }
void restore_defaults() { cfg.keys.clear(); cfg.pad.clear(); cfg.joy.clear(); cfg.save(); }
bool escape_pressed() { bool e = esc_flag; esc_flag = false; return e; }

}  // namespace input
