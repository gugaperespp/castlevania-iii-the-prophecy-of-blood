// Interface (ImGui): tela da ROM, menu inicial, pausa, painéis de controles e de vídeo e som.
// Mesmo desenho do app do Mac.
#include "common.hpp"
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/imgui_internal.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../vendor/stb/stb_image.h"
#include <mutex>
#include <cstdio>
#include <cstring>

AppState app;
Config cfg;

// ---------- idioma ----------
bool lang_pt() {
    static int v = -1;
    if (v < 0) {
        v = 1;
        int n = 0;
        if (SDL_Locale** loc = SDL_GetPreferredLocales(&n)) {
            if (n > 0 && loc[0]->language) v = SDL_strncasecmp(loc[0]->language, "pt", 2) == 0;
            SDL_free(loc);
        }
    }
    return v == 1;
}

// ---------- configurações (config.ini na pasta do app) ----------
void Config::load() {
    std::vector<uint8_t> d;
    if (!read_file(data_dir() + "config.ini", d)) return;
    std::string s(d.begin(), d.end());
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p);
        if (e == std::string::npos) e = s.size();
        std::string line = s.substr(p, e - p);
        p = e + 1;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        double v = atof(line.c_str() + eq + 1);
        if (k == "filter") filter = SDL_clamp((int)v, 0, 3);
        else if (k == "tv_aspect") tv_aspect = v != 0;
        else if (k == "integer_scale") integer_scale = v != 0;
        else if (k == "fullscreen") fullscreen = v != 0;
        else if (k == "volume") volume = SDL_clamp((float)v, 0.f, 1.f);
        else if (k.rfind("key.", 0) == 0) keys[k.substr(4)] = (int)v;
        else if (k.rfind("pad.", 0) == 0) pad[k.substr(4)] = (int)v;
        else if (k.rfind("joy.", 0) == 0) joy[k.substr(4)] = (int)v;
    }
}

void Config::save() {
    std::string s;
    char b[128];
    snprintf(b, sizeof b, "filter=%d\ntv_aspect=%d\ninteger_scale=%d\nfullscreen=%d\nvolume=%.3f\n", filter, tv_aspect, integer_scale, fullscreen, volume);
    s += b;
    for (auto& [k, v] : keys) s += "key." + k + "=" + std::to_string(v) + "\n";
    for (auto& [k, v] : pad) s += "pad." + k + "=" + std::to_string(v) + "\n";
    for (auto& [k, v] : joy) s += "joy." + k + "=" + std::to_string(v) + "\n";
    write_file(data_dir() + "config.ini", s.data(), s.size());
}

namespace ui {

// ---------- estilo ----------
static const ImVec4 ACCENT(0.80f, 0.09f, 0.16f, 1), ACCENT_SOFT(1.0f, 0.45f, 0.47f, 1), INK(0.93f, 0.90f, 0.86f, 1);
static const ImVec4 CARD(0.035f, 0.03f, 0.045f, 0.95f);
static ImU32 col(const ImVec4& c, float a = -1) { ImVec4 x = c; if (a >= 0) x.w = a; return ImGui::GetColorU32(x); }
static ImVec4 white(float a) { return ImVec4(1, 1, 1, a); }

static ImFont* F_UI = nullptr;      // fonte do sistema (Segoe UI no Windows)
static ImFont* F_DISPLAY = nullptr; // Playfair Display SC (no lugar da Bodoni do Mac)
static float S = 1;                 // escala da tela (125%, 150%… no Windows)
static float S_built = 0;

struct Tex { unsigned id = 0; int w = 0, h = 0; };
static Tex t_fundo, t_logo;

static float hint_until = 0, ok_until = 0;
static std::mutex dlg_mutex;
static std::string dlg_path;
static bool dlg_open = false;

static float now() { return SDL_GetTicks() / 1000.f; }

static Tex load_png(const char* name) {
    Tex t;
    Blob b = res_get(name);
    int n;
    unsigned char* px = stbi_load_from_memory(b.data, (int)b.size, &t.w, &t.h, &n, 4);
    if (px) { t.id = video::make_texture(px, t.w, t.h, false); stbi_image_free(px); }
    return t;
}

static void build_style() {
    ImGuiStyle st;
    ImGui::StyleColorsDark(&st);
    st.WindowPadding = ImVec2(28, 28);
    st.WindowRounding = 14;
    st.WindowBorderSize = 0;
    st.PopupRounding = 14;
    st.PopupBorderSize = 0;
    st.FrameRounding = 6;
    st.FramePadding = ImVec2(12, 7);
    st.ItemSpacing = ImVec2(10, 10);
    st.GrabRounding = 8;
    st.GrabMinSize = 16;
    st.ScrollbarSize = 10;
    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg] = CARD;
    c[ImGuiCol_PopupBg] = CARD;
    c[ImGuiCol_Text] = INK;
    c[ImGuiCol_Button] = ACCENT;
    c[ImGuiCol_ButtonHovered] = ImVec4(0.90f, 0.16f, 0.22f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(0.65f, 0.06f, 0.12f, 1);
    c[ImGuiCol_FrameBg] = white(0.10f);
    c[ImGuiCol_FrameBgHovered] = white(0.14f);
    c[ImGuiCol_FrameBgActive] = white(0.18f);
    c[ImGuiCol_SliderGrab] = ACCENT_SOFT;
    c[ImGuiCol_SliderGrabActive] = ImVec4(1, 0.6f, 0.6f, 1);
    c[ImGuiCol_NavCursor] = ImVec4(1, 0.45f, 0.47f, 0.0f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.55f);
    c[ImGuiCol_TableBorderLight] = white(0);
    c[ImGuiCol_TableBorderStrong] = white(0);
    st.ScaleAllSizes(S);
    ImGui::GetStyle() = st;
    S_built = S;
}

static void add_system_font(const char* const* paths, bool merge) {
    ImGuiIO& io = ImGui::GetIO();
    for (int i = 0; paths[i]; i++) {
        if (!SDL_GetPathInfo(paths[i], nullptr)) continue;
        ImFontConfig fc;
        fc.MergeMode = merge;
        ImFont* f = io.Fonts->AddFontFromFileTTF(paths[i], 16, &fc);
        if (f && !merge) F_UI = f;
        return;
    }
}

bool init() {
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    // fontes do sistema: Segoe UI no Windows (na pasta do Windows, que nem sempre é C:\\Windows)
    static std::string win = std::string(SDL_getenv("WINDIR") ? SDL_getenv("WINDIR") : "C:\\Windows") + "\\Fonts\\";
    static std::string seg = win + "segoeui.ttf", sym = win + "seguisym.ttf";
    static std::string dejavu = base_dir() + "DejaVuSans.ttf";   // vai junto na versão Linux
    static const char* ui_fonts[] = {seg.c_str(), dejavu.c_str(), "/System/Library/Fonts/Supplemental/Arial.ttf",
                                     "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", nullptr};
    static const char* sym_fonts[] = {sym.c_str(), "/System/Library/Fonts/Apple Symbols.ttf", nullptr};
    add_system_font(ui_fonts, false);
    if (F_UI) add_system_font(sym_fonts, true);
    else F_UI = io.Fonts->AddFontDefault();
    Blob fb = res_get("PlayfairDisplaySC-Regular.ttf");
    ImFontConfig fc;
    fc.FontDataOwnedByAtlas = false;
    F_DISPLAY = io.Fonts->AddFontFromMemoryTTF((void*)fb.data, (int)fb.size, 30, &fc);
    io.FontDefault = F_UI;
    t_fundo = load_png("fundo.png");
    t_logo = load_png("logo.png");
    return true;
}

// ---------- peças ----------
static void text(const char* s, float size, const ImVec4& c, ImFont* f = nullptr) {
    ImGui::PushFont(f ? f : F_UI, size * S);
    ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextWrapped("%s", s);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}
static void caption(const char* s) { text(s, 11, ACCENT_SOFT); }   // títulos em caixa alta

static bool nav_visible() { return GImGui->NavCursorVisible; }

static void draw_cross(ImDrawList* dl, ImVec2 c, float r, ImU32 color) {
    float t = r * 0.36f;
    dl->AddRectFilled(ImVec2(c.x - r, c.y - t), ImVec2(c.x + r, c.y + t), color);
    dl->AddRectFilled(ImVec2(c.x - t, c.y - r), ImVec2(c.x + t, c.y + r), color);
}

// item do menu, no estilo do jogo: cruz vermelha ao lado quando escolhido
// id fixo: o item continua escolhido mesmo quando o texto muda (Tela cheia / Sair da tela cheia)
static std::string last_item, refocus;   // item usado por último e item a marcar ao (re)abrir o menu
static int refocus_frames = 0;
static bool menu_item(const char* id, const char* label, bool default_focus = false) {
    float size = 30 * S;
    ImVec2 ts = F_DISPLAY->CalcTextSizeA(size, FLT_MAX, 0, label);
    float cross = 8 * S, gap = 14 * S;
    float w = ts.x + 2 * (2 * cross + gap), h = ts.y + 4 * S;
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - w) * 0.5f);
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton("##m", ImVec2(w, h), ImGuiButtonFlags_EnableNav);
    if (default_focus) ImGui::SetItemDefaultFocus();
    if (refocus_frames > 0 && (refocus.empty() ? default_focus : refocus == id)) ImGui::FocusItem();
    if (pressed) last_item = id;
    bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && nav_visible());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hot) draw_cross(dl, ImVec2(p.x + cross, p.y + h * 0.5f), cross, col(ACCENT));
    dl->AddText(F_DISPLAY, size, ImVec2(p.x + 2 * cross + gap, p.y + 2 * S), col(hot ? ACCENT_SOFT : INK), label);
    ImGui::PopID();
    return pressed;
}

static bool button(const char* label, bool primary = true) {
    ImGui::PushFont(F_UI, 14 * S);
    if (!primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, white(0.10f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, white(0.16f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, white(0.22f));
    }
    bool r = ImGui::Button(label);
    if (!primary) ImGui::PopStyleColor(3);
    ImGui::PopFont();
    return r;
}

static bool link(const char* label) {
    ImGui::PushFont(F_UI, 12 * S);
    ImVec2 ts = ImGui::CalcTextSize(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool r = ImGui::InvisibleButton(label, ts, ImGuiButtonFlags_EnableNav);
    bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && nav_visible());
    ImGui::GetWindowDrawList()->AddText(p, col(hot ? ACCENT_SOFT : ImVec4(0.55f, 0.65f, 1, 1)), label);
    if (hot) ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + ts.y), ImVec2(p.x + ts.x, p.y + ts.y), col(ACCENT_SOFT), S);
    ImGui::PopFont();
    return r;
}

static bool toggle(const char* id, bool* v) {
    float h = 22 * S, w = 40 * S;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool r = ImGui::InvisibleButton(id, ImVec2(w, h), ImGuiButtonFlags_EnableNav);
    if (r) *v = !*v;
    bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && nav_visible());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), *v ? col(ACCENT) : col(white(hot ? 0.28f : 0.2f)), h * 0.5f);
    float cx = *v ? p.x + w - h * 0.5f : p.x + h * 0.5f;
    dl->AddCircleFilled(ImVec2(cx, p.y + h * 0.5f), h * 0.5f - 2 * S, col(white(1)));
    return r;
}

static void setting_row(const char* title, const char* detail, bool* v, const char* id) {
    float x0 = ImGui::GetCursorPosX(), full = ImGui::GetContentRegionAvail().x;
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(x0 + full - 60 * S);
    text(title, 14, INK);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 8 * S);
    text(detail, 12, white(0.5f));
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    float y_mid = (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f;
    ImGui::SameLine(x0 + full - 40 * S);
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, y_mid - 11 * S));
    if (toggle(id, v)) cfg.save();
}

static void backdrop(const ImVec2& sz) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilled(ImVec2(0, 0), sz, IM_COL32(0, 0, 0, 255));
    if (t_fundo.id) {
        // preenche a janela sem distorcer (corta o que sobra)
        float sc = SDL_max(sz.x / t_fundo.w, sz.y / t_fundo.h);
        float w = t_fundo.w * sc, h = t_fundo.h * sc;
        ImVec2 a((sz.x - w) * 0.5f, (sz.y - h) * 0.5f);
        dl->AddImage((ImTextureID)(intptr_t)t_fundo.id, a, ImVec2(a.x + w, a.y + h));
    }
    float mid = sz.y * 0.5f;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(sz.x, mid), IM_COL32(0, 0, 0, 38), IM_COL32(0, 0, 0, 38), IM_COL32(0, 0, 0, 140), IM_COL32(0, 0, 0, 140));
    dl->AddRectFilledMultiColor(ImVec2(0, mid), sz, IM_COL32(0, 0, 0, 140), IM_COL32(0, 0, 0, 140), IM_COL32(0, 0, 0, 235), IM_COL32(0, 0, 0, 235));
}

static void logo(float max_w) {
    if (!t_logo.id) return;
    float w = SDL_min(max_w * S, ImGui::GetWindowWidth() - 60 * S), h = w * t_logo.h / t_logo.w;
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - w) * 0.5f);
    ImGui::Image((ImTextureID)(intptr_t)t_logo.id, ImVec2(w, h));
}

static bool begin_root(const char* id, ImVec4 bg = ImVec4(0, 0, 0, 0)) {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, bg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool r = ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                           ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    return r;
}

// ---------- ações ----------
void play() {
    if (!core::loaded()) {
        std::string err;
        if (!core::start(err)) { app.fatal = err; return; }
        app.started = true;
        hint_until = now() + 4.5f;
    }
    app.pause = false;
    app.panel = P_NONE;
    app.screen = S_GAME;
}

void escape() {
    if (app.confirm_reset) { app.confirm_reset = false; return; }
    if (app.panel != P_NONE) { app.panel = P_NONE; return; }
    if (app.screen == S_GAME) app.pause = !app.pause;
}

void back() {
    if (!app.fatal.empty()) app.fatal.clear();
    else if (app.screen == S_SETUP && rom_ready()) app.screen = S_HOME;
    else if (!app.playing()) escape();
}

void toggle_fullscreen() {
    cfg.fullscreen = !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);
    SDL_SetWindowFullscreen(window, cfg.fullscreen);
    cfg.save();
}

static void install(const std::string& path) {
    if (app.started) return;
    std::string err;
    if (rom_install(path, err)) {
        app.setup_error.clear();
        if (app.screen == S_SETUP) ok_until = now() + 0.9f;
        else app.screen = S_HOME;
    } else {
        app.setup_error = err;
        app.screen = S_SETUP;
    }
}

void on_drop(const char* path) { if (path) install(path); }

static void SDLCALL dialog_done(void*, const char* const* files, int) {
    std::lock_guard<std::mutex> g(dlg_mutex);
    dlg_open = false;
    if (files && files[0]) dlg_path = files[0];
}

void open_rom_dialog() {
    if (dlg_open) return;
    dlg_open = true;
    static const SDL_DialogFileFilter filters[] = {{"ROM (.nes, .zip)", "nes;zip"}, {"*", "*"}};
    SDL_ShowOpenFileDialog(dialog_done, nullptr, window, filters, 2, nullptr, false);
}

// ---------- telas ----------
static void setup_screen() {
    ImVec2 sz = ImGui::GetMainViewport()->Size;
    begin_root("##setup");
    float card_w = SDL_min(560 * S, sz.x - 40 * S);
    // centraliza o bloco logo + cartão na vertical
    static float block_h = 600;
    ImGui::SetCursorPosY(SDL_max(20 * S, (sz.y - block_h) * 0.5f));
    float y0 = ImGui::GetCursorPosY();
    logo(420);
    ImGui::Dummy(ImVec2(0, 14 * S));
    ImGui::SetCursorPosX((sz.x - card_w) * 0.5f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, CARD);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28 * S, 24 * S));
    ImGui::BeginChild("card", ImVec2(card_w, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    text(L("Para começar, escolha a sua ROM", "To begin, choose your ROM"), 28, INK, F_DISPLAY);
    text(L("Este app não traz o jogo da Konami. Ele transforma a sua cópia do Castlevania III em The Prophecy of Blood. Você só faz isso uma vez.",
           "This app doesn't include Konami's game. It turns your copy of Castlevania III into The Prophecy of Blood. You only do this once."),
         14, white(0.75f));

    // nome exato da ROM
    ImGui::PushStyleColor(ImGuiCol_ChildBg, white(0.06f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14 * S, 12 * S));
    ImGui::BeginChild("rom", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    caption(L("ROM NECESSÁRIA", "REQUIRED ROM"));
    std::string fname = std::string(ROM_NAME) + ".nes";
    text(fname.c_str(), 15, INK);
    ImGui::SameLine(ImGui::GetContentRegionMax().x - 70 * S);
    if (button(L("Copiar", "Copy"), false)) SDL_SetClipboardText(ROM_NAME);
    std::string crc = std::string("CRC32  ") + ROM_CRC_TEXT;
    text(crc.c_str(), 13, white(0.6f));
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    // área de soltar
    bool ok = ok_until > 0;
    ImVec2 zp = ImGui::GetCursorScreenPos();
    float zw = ImGui::GetContentRegionAvail().x, zh = 118 * S;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // borda tracejada
    ImU32 bc = col(white(0.25f));
    for (float x = zp.x; x < zp.x + zw; x += 11 * S) {
        dl->AddLine(ImVec2(x, zp.y), ImVec2(SDL_min(x + 6 * S, zp.x + zw), zp.y), bc, 1.5f * S);
        dl->AddLine(ImVec2(x, zp.y + zh), ImVec2(SDL_min(x + 6 * S, zp.x + zw), zp.y + zh), bc, 1.5f * S);
    }
    for (float y = zp.y; y < zp.y + zh; y += 11 * S) {
        dl->AddLine(ImVec2(zp.x, y), ImVec2(zp.x, SDL_min(y + 6 * S, zp.y + zh)), bc, 1.5f * S);
        dl->AddLine(ImVec2(zp.x + zw, y), ImVec2(zp.x + zw, SDL_min(y + 6 * S, zp.y + zh)), bc, 1.5f * S);
    }
    const char* zt = ok ? L("ROM conferida!", "ROM verified!") : L("Arraste a ROM para esta janela", "Drop the ROM on this window");
    ImGui::PushFont(F_UI, 15 * S);
    ImVec2 tsz = ImGui::CalcTextSize(zt);
    dl->AddText(ImVec2(zp.x + (zw - tsz.x) * 0.5f, zp.y + 24 * S), ok ? IM_COL32(90, 220, 110, 255) : col(INK), zt);
    ImGui::PopFont();
    ImGui::SetCursorScreenPos(ImVec2(zp.x, zp.y + 58 * S));
    const char* bl = L("Escolher arquivo…", "Choose file…");
    ImGui::PushFont(F_UI, 14 * S);
    float bw = ImGui::CalcTextSize(bl).x + 2 * ImGui::GetStyle().FramePadding.x;
    ImGui::PopFont();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (zw - bw) * 0.5f);
    if (button(bl)) open_rom_dialog();
    ImGui::SetItemDefaultFocus();
    ImGui::SetCursorScreenPos(ImVec2(zp.x, zp.y + zh + 12 * S));

    text(L("Aceita .nes com ou sem cabeçalho, ou .zip. Também dá para arrastar a ROM até o ícone do app. A ROM fica só neste computador.",
           "Accepts .nes with or without header, or .zip. You can also drop the ROM on the app icon. The ROM stays on this computer."),
         12, white(0.5f));
    if (!app.setup_error.empty()) text(app.setup_error.c_str(), 13, ACCENT_SOFT);
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
    block_h = ImGui::GetCursorPosY() - y0;
    ImGui::End();
    if (ok && now() > ok_until) { ok_until = 0; app.screen = S_HOME; }
}

static void home_screen() {
    ImVec2 sz = ImGui::GetMainViewport()->Size;
    begin_root("##home");
    static float block_h = 500;
    float top = SDL_max(30 * S, (sz.y - 40 * S - block_h) * 0.5f);
    ImGui::SetCursorPosY(top);
    float y0 = ImGui::GetCursorPosY();
    logo(470);
    ImGui::Dummy(ImVec2(0, 30 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 4 * S));
    if (menu_item("play", app.started ? L("Continuar", "Continue") : L("Jogar", "Play"), true)) play();
    if (app.started && menu_item("reset", L("Reiniciar", "Reset"))) app.confirm_reset = true;
    if (menu_item("controls", L("Controles", "Controls"))) app.panel = P_CONTROLS;
    if (menu_item("video", L("Vídeo e som", "Video and sound"))) app.panel = P_VIDEO;
    if (menu_item("quit", L("Sair", "Quit"))) app.quit = true;
    ImGui::PopStyleVar();
    block_h = ImGui::GetCursorPosY() - y0;
    // Enter / Start jogam direto (como no Mac), a não ser que outro item esteja escolhido pelo teclado
    if (!nav_visible() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)))
        play();

    // rodapé
    ImGui::SetCursorPos(ImVec2(24 * S, sz.y - 34 * S));
    ImGui::PushFont(F_UI, 12 * S);
    ImGui::PushStyleColor(ImGuiCol_Text, white(0.5f));
    ImGui::TextUnformatted(L("\xE2\x9C\x93 ROM conferida", "\xE2\x9C\x93 ROM verified"));
    ImGui::PopStyleColor();
    ImGui::PopFont();
    if (!app.started) {
        ImGui::SameLine(0, 14 * S);
        if (link(L("Trocar ROM", "Change ROM"))) { app.setup_error.clear(); app.screen = S_SETUP; }
    }
    const char* tip = L("Enter joga  \xC2\xB7  F11 tela cheia", "Enter plays  \xC2\xB7  F11 full screen");
    ImGui::PushFont(F_UI, 12 * S);
    float tw = ImGui::CalcTextSize(tip).x;
    ImGui::SetCursorPos(ImVec2(sz.x - 24 * S - tw, sz.y - 34 * S));
    ImGui::PushStyleColor(ImGuiCol_Text, white(0.4f));
    ImGui::TextUnformatted(tip);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::End();
}

static void game_screen() {
    ImVec2 sz = ImGui::GetMainViewport()->Size;
    if (app.pause && app.panel == P_NONE) {
        begin_root("##pause", ImVec4(0, 0, 0, 0.82f));
        static float block_h = 400;
        ImGui::SetCursorPosY(SDL_max(20 * S, (sz.y - block_h) * 0.5f));
        float y0 = ImGui::GetCursorPosY();
        const char* t = L("PAUSA", "PAUSED");
        float sp = 6 * S;
        float tw = 0;
        for (const char* c = t; *c; c++) tw += F_DISPLAY->CalcTextSizeA(20 * S, FLT_MAX, 0, c, c + 1).x + sp;
        ImVec2 p = ImGui::GetCursorScreenPos();
        float x = p.x + (sz.x - tw) * 0.5f;
        for (const char* c = t; *c; c++) {
            ImGui::GetWindowDrawList()->AddText(F_DISPLAY, 20 * S, ImVec2(x, p.y), col(ACCENT_SOFT), c, c + 1);
            x += F_DISPLAY->CalcTextSizeA(20 * S, FLT_MAX, 0, c, c + 1).x + sp;
        }
        ImGui::Dummy(ImVec2(0, 40 * S));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 4 * S));
        bool fs = SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN;
        if (menu_item("continue", L("Continuar", "Continue"), true)) app.pause = false;
        if (menu_item("controls", L("Controles", "Controls"))) app.panel = P_CONTROLS;
        if (menu_item("video", L("Vídeo e som", "Video and sound"))) app.panel = P_VIDEO;
        if (menu_item("fs", fs ? L("Sair da tela cheia", "Exit full screen") : L("Tela cheia", "Full screen"))) toggle_fullscreen();
        if (menu_item("reset", L("Reiniciar", "Reset"))) app.confirm_reset = true;
        if (menu_item("home", L("Menu inicial", "Main menu"))) { app.pause = false; app.screen = S_HOME; }
        ImGui::PopStyleVar();
        ImGui::Dummy(ImVec2(0, 14 * S));
        const char* h = L("Esc volta ao jogo  \xC2\xB7  o save do jogo é gravado sozinho",
                          "Esc returns to the game  \xC2\xB7  in-game saves are stored automatically");
        ImGui::PushFont(F_UI, 12 * S);
        ImGui::SetCursorPosX((sz.x - ImGui::CalcTextSize(h).x) * 0.5f);
        ImGui::PushStyleColor(ImGuiCol_Text, white(0.45f));
        ImGui::TextUnformatted(h);
        if (input::connected()) {
            std::string g = std::string(L("Controle: direcional escolhe  \xC2\xB7  ", "Controller: D-pad chooses  \xC2\xB7  ")) + input::nav_ok_name() +
                            L(" confirma  \xC2\xB7  ", " confirms  \xC2\xB7  ") + input::nav_back_name() +
                            L(" volta", " goes back");
            ImGui::Dummy(ImVec2(0, 2 * S));
            ImGui::SetCursorPosX((sz.x - ImGui::CalcTextSize(g.c_str()).x) * 0.5f);
            ImGui::TextUnformatted(g.c_str());
        }
        ImGui::PopStyleColor();
        ImGui::PopFont();
        block_h = ImGui::GetCursorPosY() - y0;
        ImGui::NavMoveRequestTryWrapping(ImGui::GetCurrentWindow(), ImGuiNavMoveFlags_LoopY);
        ImGui::End();
    }
    if (now() < hint_until && !app.pause) {
        const char* h = L("Esc abre o menu  \xC2\xB7  duplo clique ou F11: tela cheia",
                          "Esc opens the menu  \xC2\xB7  double-click or F11: full screen");
        ImGui::PushFont(F_UI, 13 * S);
        ImVec2 ts = ImGui::CalcTextSize(h);
        ImGui::PopFont();
        ImVec2 a((sz.x - ts.x) * 0.5f - 14 * S, sz.y - 22 * S - ts.y - 16 * S);
        ImVec2 b(a.x + ts.x + 28 * S, a.y + ts.y + 16 * S);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 190), (b.y - a.y) * 0.5f);
        dl->AddText(F_UI, 13 * S, ImVec2(a.x + 14 * S, a.y + 8 * S), col(INK), h);
    }
}

// ---------- painéis ----------
static bool bind_cell(const char* id, const std::string& label, bool waiting, bool enabled) {
    ImGui::PushID(id);
    float w = ImGui::GetContentRegionAvail().x, h = 30 * S;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(!enabled);
    bool r = ImGui::InvisibleButton("##b", ImVec2(w, h), ImGuiButtonFlags_EnableNav);
    ImGui::EndDisabled();
    bool hot = enabled && (ImGui::IsItemHovered() || (ImGui::IsItemFocused() && nav_visible()));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), waiting ? col(ACCENT) : col(white(hot ? 0.13f : 0.07f)), 6 * S);
    const char* t = waiting ? L("aperte…", "press…") : label.c_str();
    ImGui::PushFont(F_UI, 14 * S);
    ImVec2 ts = ImGui::CalcTextSize(t);
    dl->PushClipRect(p, ImVec2(p.x + w, p.y + h), true);
    dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), waiting ? col(white(1)) : col(enabled ? INK : white(0.4f)), t);
    dl->PopClipRect();
    ImGui::PopFont();
    ImGui::PopID();
    return r;
}

static bool panel_header(const char* title) {
    float w = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorPos();
    text(title, 30, INK, F_DISPLAY);
    ImVec2 after = ImGui::GetCursorPos();
    const char* d = L("Pronto", "Done");
    ImGui::PushFont(F_UI, 14 * S);
    float bw = ImGui::CalcTextSize(d).x + 2 * ImGui::GetStyle().FramePadding.x;
    ImGui::PopFont();
    ImGui::SetCursorPos(ImVec2(p.x + w - bw, p.y + 6 * S));
    bool r = button(d);
    ImGui::SetCursorPos(after);
    return r;
}

static void controls_panel() {
    if (panel_header(L("Controles", "Controls"))) app.panel = P_NONE;
    std::string cn = input::controller_name();
    std::string line = cn.empty() ? L("Nenhum controle conectado. Ligue um por USB ou Bluetooth, ou jogue no teclado.",
                                      "No controller connected. Plug one in by USB or pair by Bluetooth, or play on the keyboard.")
                                  : cn + L(" conectado", " connected");
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + 5 * S, p.y + 9 * S), 5 * S, cn.empty() ? col(white(0.3f)) : IM_COL32(80, 210, 100, 255));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 18 * S);
    text(line.c_str(), 13, white(0.75f));
    if (input::generic_only())
        text(L("Controle genérico: cada modelo numera os botões de um jeito. Se algum estiver trocado, clique no campo e aperte o botão que você quer.",
               "Generic controller: every model numbers its buttons differently. If one is wrong, click the field and press the button you want."),
             12, white(0.5f));

    int cap_b; bool cap_pad;
    bool cap = input::capturing(cap_b, cap_pad);
    static const char* labels_pt[B_COUNT] = {"Cima", "Baixo", "Esquerda", "Direita", "B", "A", "Select", "Start"};
    static const char* labels_en[B_COUNT] = {"Up", "Down", "Left", "Right", "B", "A", "Select", "Start"};
    static const char* hints_pt[B_COUNT] = {"", "", "", "", "chicote", "pulo", "troca de parceiro", "pausa e menu do jogo"};
    static const char* hints_en[B_COUNT] = {"", "", "", "", "whip", "jump", "switch partner", "pause and game menu"};
    if (ImGui::BeginTable("binds", 3, ImGuiTableFlags_SizingStretchProp, ImVec2(0, 0))) {
        ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthFixed, 170 * S);
        ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableSetupColumn("c", ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); caption(L("BOTÃO DO NES", "NES BUTTON"));
        ImGui::TableNextColumn(); caption(L("TECLADO", "KEYBOARD"));
        ImGui::TableNextColumn(); caption(L("CONTROLE", "CONTROLLER"));
        for (int b = 0; b < B_COUNT; b++) {
            ImGui::TableNextRow(0, 34 * S);
            ImGui::TableNextColumn();
            const char* hint = lang_pt() ? hints_pt[b] : hints_en[b];
            text(lang_pt() ? labels_pt[b] : labels_en[b], 15, INK);
            if (*hint) { ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 9 * S); text(hint, 12, white(0.5f)); }
            ImGui::TableNextColumn();
            if (bind_cell((std::string("k") + BTN_ID[b]).c_str(), input::key_name(b), cap && cap_b == b && !cap_pad, true))
                input::begin_capture(b, false);
            ImGui::TableNextColumn();
            if (b <= B_RIGHT)
                bind_cell((std::string("p") + BTN_ID[b]).c_str(), L("Direcional / analógico", "D-pad / stick"), false, false);
            else if (bind_cell((std::string("p") + BTN_ID[b]).c_str(), input::pad_name(b), cap && cap_b == b && cap_pad, true))
                input::begin_capture(b, true);
        }
        ImGui::EndTable();
    }
    ImGui::Dummy(ImVec2(0, 4 * S));
    const char* tip = !cap ? L("Escolha um campo e aperte a tecla ou o botão novo. Esc cancela. O analógico também move.",
                               "Choose a field, then press the new key or button. Esc cancels. The stick also moves.")
                           : (cap_pad ? L("Aperte um botão no controle… (Esc cancela)", "Press a controller button… (Esc cancels)")
                                      : L("Aperte uma tecla… (Esc cancela)", "Press a key… (Esc cancels)"));
    float bw = 150 * S;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw - 10 * S);
    float y = ImGui::GetCursorPosY();
    text(tip, 12, cap ? ACCENT_SOFT : white(0.5f));
    ImGui::PopTextWrapPos();
    float y2 = ImGui::GetCursorPosY();
    ImGui::SetCursorPos(ImVec2(ImGui::GetWindowContentRegionMax().x - bw, y));
    const char* rd = L("Restaurar padrão", "Restore defaults");
    if (button(rd, false)) input::restore_defaults();
    ImGui::SetCursorPosY(SDL_max(y2, ImGui::GetCursorPosY()));
    ImGui::Dummy(ImVec2(0, 0));
}

static void video_panel() {
    if (panel_header(L("Vídeo e som", "Video and sound"))) app.panel = P_NONE;
    caption(L("FILTRO", "FILTER"));
    static const char* titles_pt[4] = {"Nítido", "Suavizado", "Scanlines", "CRT"};
    static const char* titles_en[4] = {"Sharp", "Smooth", "Scanlines", "CRT"};
    static const char* det_pt[4] = {"Pixels limpos, do jeito que o jogo foi desenhado", "Bordas suaves, sem serrilhado",
                                    "Linhas escuras entre as linhas do quadro", "Tela de tubo: curvatura leve, máscara e brilho"};
    static const char* det_en[4] = {"Clean pixels, as the game was drawn", "Soft edges, no jaggies", "Dark gaps between the picture lines",
                                    "Tube TV: slight curve, mask and glow"};
    float full = ImGui::GetContentRegionAvail().x, cw = (full - 10 * S) * 0.5f, ch = 66 * S;
    for (int f = 0; f < 4; f++) {
        if (f % 2) ImGui::SameLine(0, 10 * S);
        ImGui::PushID(f);
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##f", ImVec2(cw, ch), ImGuiButtonFlags_EnableNav)) { cfg.filter = f; cfg.save(); }
        bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && nav_visible());
        bool on = cfg.filter == f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + cw, p.y + ch), on ? col(ACCENT, 0.22f) : col(white(hot ? 0.10f : 0.06f)), 8 * S);
        if (on) dl->AddRect(p, ImVec2(p.x + cw, p.y + ch), col(ACCENT), 8 * S, 0, 1.5f * S);
        ImVec2 c(p.x + 20 * S, p.y + 21 * S);
        dl->AddCircle(c, 7 * S, on ? col(ACCENT_SOFT) : col(white(0.4f)), 0, 1.5f * S);
        if (on) dl->AddCircleFilled(c, 4 * S, col(ACCENT_SOFT));
        dl->AddText(F_UI, 15 * S, ImVec2(p.x + 36 * S, p.y + 11 * S), col(INK), lang_pt() ? titles_pt[f] : titles_en[f]);
        dl->AddText(F_UI, 12 * S, ImVec2(p.x + 36 * S, p.y + 33 * S), col(white(0.55f)), lang_pt() ? det_pt[f] : det_en[f], nullptr,
                    cw - 46 * S);
        ImGui::PopID();
    }
    if (app.screen != S_GAME)
        text(L("Dica: abra este painel com Esc durante o jogo para ver o filtro na hora.", "Tip: open this panel with Esc while playing to see the filter live."),
             12, white(0.45f));
    ImGui::Dummy(ImVec2(0, 2 * S));
    caption(L("IMAGEM", "PICTURE"));
    setting_row(L("Proporção da TV (8:7)", "TV aspect ratio (8:7)"),
                L("Como no aparelho original. Desligado, os pixels ficam quadrados.", "As on the real console. Off gives square pixels."), &cfg.tv_aspect, "##tv");
    setting_row(L("Escala inteira", "Integer scaling"),
                L("Todos os pixels do mesmo tamanho, com bordas pretas em volta.", "Every pixel the same size, with black borders."), &cfg.integer_scale, "##int");
    bool fs = SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN, fs0 = fs;
    setting_row(L("Tela cheia", "Full screen"), L("Também com F11, Alt+Enter ou duplo clique na imagem do jogo.", "Also F11, Alt+Enter or double-click the game picture."),
                &fs, "##fs");
    if (fs != fs0) toggle_fullscreen();
    ImGui::Dummy(ImVec2(0, 2 * S));
    caption(L("SOM", "SOUND"));
    int pct = (int)SDL_lroundf(cfg.volume * 100);
    ImGui::PushFont(F_UI, 13 * S);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 60 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * S, 3 * S));
    if (ImGui::SliderInt("##vol", &pct, 0, 100, "")) {
        cfg.volume = pct / 100.f;
        if (core::audio) SDL_SetAudioStreamGain(core::audio, cfg.volume);
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) cfg.save();
    // controle: com o volume escolhido, esquerda e direita já mudam (5 em 5)
    if (ImGui::IsItemFocused() && nav_visible() && !ImGui::IsItemActive()) {
        int d = ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) - ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft);
        if (d) {
            pct = SDL_clamp(pct + 5 * d, 0, 100);
            cfg.volume = pct / 100.f;
            if (core::audio) SDL_SetAudioStreamGain(core::audio, cfg.volume);
            cfg.save();
        }
    }
    ImGui::PopStyleVar();
    ImGui::SameLine();
    ImGui::Text("%d%%", pct);
    ImGui::PopFont();
}

static void panels() {
    static Panel shown = P_NONE;
    if (app.panel != P_NONE && shown == P_NONE) ImGui::OpenPopup("##panel");
    shown = app.panel;
    ImVec2 sz = ImGui::GetMainViewport()->Size;
    float w = SDL_min(660 * S, sz.x - 30 * S);
    ImGui::SetNextWindowPos(ImVec2(sz.x * 0.5f, sz.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w, 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(w, 0), ImVec2(w, sz.y - 20 * S));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0, 0, 0, app.screen == S_GAME ? 0.25f : 0.55f));
    if (ImGui::BeginPopupModal("##panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        if (app.panel == P_NONE) { input::cancel_capture(); ImGui::CloseCurrentPopup(); }
        else if (app.panel == P_CONTROLS) controls_panel();
        else video_panel();
        // clique fora do cartão fecha
        if (ImGui::IsMouseClicked(0) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem | ImGuiHoveredFlags_ChildWindows)) {
            int cb; bool cp;
            if (!input::capturing(cb, cp)) app.panel = P_NONE;
        }
        if (app.panel == P_NONE) input::cancel_capture();
        ImGui::EndPopup();
    } else if (app.panel != P_NONE) {
        shown = P_NONE;   // reabre no próximo quadro
    }
    ImGui::PopStyleColor();
}

static void modal(const char* id, bool open, const char* title, const char* body, const char* ok, const char* cancel, bool& ok_out, bool& closed) {
    ok_out = closed = false;
    if (open && !ImGui::IsPopupOpen(id)) ImGui::OpenPopup(id);
    ImVec2 sz = ImGui::GetMainViewport()->Size;
    ImGui::SetNextWindowPos(ImVec2(sz.x * 0.5f, sz.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(SDL_min(440 * S, sz.x - 30 * S), 0));
    if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!open) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
        text(title, 24, INK, F_DISPLAY);
        text(body, 14, white(0.75f));
        ImGui::Dummy(ImVec2(0, 6 * S));
        if (cancel) {
            if (button(cancel, false)) closed = true;
            ImGui::SetItemDefaultFocus();
            ImGui::SameLine();
        }
        if (button(ok)) { ok_out = true; closed = true; }
        if (!cancel) ImGui::SetItemDefaultFocus();
        if (closed) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void frame(int, int) {
    float sc = SDL_GetWindowDisplayScale(window) / SDL_max(1.f, SDL_GetWindowPixelDensity(window));
    S = SDL_max(1.f, sc);
    if (S != S_built) build_style();
    {
        std::lock_guard<std::mutex> g(dlg_mutex);
        if (!dlg_path.empty()) { std::string p = dlg_path; dlg_path.clear(); install(p); }
    }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetStyle().Colors[ImGuiCol_NavCursor] = ImVec4(0, 0, 0, 0);
    // no jogo, setas e botões são do jogo, não da interface
    if (app.playing()) io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
    else io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.ConfigFlags = app.playing() ? (io.ConfigFlags | ImGuiConfigFlags_NoMouseCursorChange) : (io.ConfigFlags & ~ImGuiConfigFlags_NoMouseCursorChange);

    // com controle ligado, todo menu já abre com um item marcado
    {
        static int last = -1, show = 0;
        int st = app.screen * 100 + app.panel * 10 + app.pause * 2 + app.confirm_reset;
        if (st != last) {
            bool inner = last >= 0 && last / 100 == app.screen && last % 100 / 10 + last % 2 > 0;   // voltando de um painel ou da pergunta
            refocus = inner ? last_item : "";
            last = st;
            show = 3;
        }
        refocus_frames = app.panel == P_NONE && !app.confirm_reset ? show : 0;
        if (show > 0 && !app.playing()) { show--; if (input::connected()) ImGui::SetNavCursorVisible(true); }
    }
    ImVec2 sz = ImGui::GetMainViewport()->Size;
    if (app.screen != S_GAME) backdrop(sz);
    switch (app.screen) {
    case S_SETUP: setup_screen(); break;
    case S_HOME: home_screen(); break;
    case S_GAME: game_screen(); break;
    }
    panels();
    bool ok, closed;
    modal("##reset", app.confirm_reset, L("Reiniciar o jogo?", "Reset the game?"),
          L("O que não foi salvo dentro do jogo se perde. Os slots salvos ficam.", "Anything not saved in the game is lost. Saved slots are kept."),
          L("Reiniciar", "Reset"), L("Cancelar", "Cancel"), ok, closed);
    if (closed) app.confirm_reset = false;
    if (ok) { core::reset(); play(); }
    modal("##fatal", !app.fatal.empty(), L("Não deu para abrir o jogo", "Couldn't start the game"), app.fatal.c_str(), "OK", nullptr, ok, closed);
    if (closed) app.fatal.clear();
    // painéis e perguntas: contorno claro no item escolhido pelo controle ou pelo teclado
    ImGuiContext& g = *GImGui;
    if (nav_visible() && g.NavWindow && (g.NavWindow->RootWindow->Flags & ImGuiWindowFlags_Popup) && g.NavId && g.NavIdIsAlive) {
        ImRect r = ImGui::WindowRectRelToAbs(g.NavWindow, g.NavWindow->NavRectRel[0]);
        r.Expand(3 * S);
        ImGui::GetForegroundDrawList()->AddRect(r.Min, r.Max, col(INK), 8 * S, 0, 2 * S);
    }
}

}  // namespace ui
