// Castlevania III: The Prophecy of Blood — app para Windows.
// Pede a ROM do Castlevania III, aplica o patch e roda o jogo com o Nestopia. Sem save states.
#include "common.hpp"
#include <SDL3/SDL_main.h>
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/imgui_impl_sdl3.h"
#include "../vendor/imgui/imgui_impl_opengl3.h"
#include <cstring>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

std::string exe_path;
SDL_Window* window = nullptr;

static std::string find_exe(char** argv) {
#if defined(_WIN32)
    wchar_t w[4096];
    DWORD n = GetModuleFileNameW(nullptr, w, 4096);
    if (n > 0 && n < 4096) {
        char u[8192];
        int k = WideCharToMultiByte(CP_UTF8, 0, w, (int)n, u, sizeof u - 1, nullptr, nullptr);
        if (k > 0) return std::string(u, k);
    }
#elif defined(__linux__)
    char u[4096];
    ssize_t n = readlink("/proc/self/exe", u, sizeof u);
    if (n > 0 && n < (ssize_t)sizeof u) return std::string(u, n);
#endif
    return argv[0];
}

int main(int argc, char** argv) {
    exe_path = find_exe(argv);
    bool test_mode = SDL_getenv("PROPHECY_TESTE") != nullptr;   // testes: não pausa sem foco
    // modo gravador da música do menu: roda sem janela e sai
    if (argc >= 2 && !strcmp(argv[1], "--musica-gravar")) return core::recorder_main(argc, argv);

    SDL_SetAppMetadata("Castlevania III - The Prophecy of Blood", "1.0", "br.gugasp.prophecyofblood");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "The Prophecy of Blood", SDL_GetError(), nullptr);
        return 1;
    }
    // sem som ou sem controle o jogo abre do mesmo jeito
    if (!SDL_Init(SDL_INIT_AUDIO)) SDL_Log("sem som: %s", SDL_GetError());
    if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK)) SDL_Log("sem controle: %s", SDL_GetError());
    cfg.load();
    input::init();

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    // no Windows o tamanho da janela é em pixels: aplica a escala da tela (125%, 150%…)
    float ds = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
#if defined(__APPLE__)
    ds = 1;
#elif defined(__linux__)
    // no Wayland a janela é medida em pontos, como no Mac; no X11, em pixels
    if (const char* vd = SDL_GetCurrentVideoDriver()) if (!strcmp(vd, "wayland")) ds = 1;
#endif
    if (ds < 1) ds = 1;
    const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    int ww = (int)(980 * ds), wh = (int)(800 * ds);
    if (dm && wh > dm->h - 80) { float k = (dm->h - 80.f) / wh; ww = (int)(ww * k); wh = (int)(wh * k); }
    window = SDL_CreateWindow("Castlevania III - The Prophecy of Blood", ww, wh,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    if (!window) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "The Prophecy of Blood", SDL_GetError(), nullptr); return 1; }
    SDL_SetWindowMinimumSize(window, (int)(780 * ds * 0.85f), (int)(640 * ds * 0.85f));
    SDL_GLContext gl = SDL_GL_CreateContext(window);
    if (!gl || !video::init()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "The Prophecy of Blood",
                                 L("Este computador não tem OpenGL 3.2. Atualize o driver da placa de vídeo.",
                                   "This computer lacks OpenGL 3.2. Please update the graphics driver."),
                                 window);
        return 1;
    }
    SDL_GL_MakeCurrent(window, gl);
    bool vsync = SDL_GL_SetSwapInterval(1);

#if !defined(_WIN32)   // no Windows o ícone vem do próprio .exe
    {   // ícone da janela
        Blob ic = res_get("icon.bmp");
        if (ic.size) {
            SDL_IOStream* io = SDL_IOFromConstMem(ic.data, ic.size);
            if (SDL_Surface* s = SDL_LoadBMP_IO(io, true)) { SDL_SetWindowIcon(window, s); SDL_DestroySurface(s); }
        }
    }
#endif

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplSDL3_InitForOpenGL(window, gl);
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);   // quem lê o controle é o input.cpp
    ImGui_ImplOpenGL3_Init("#version 150");
    ui::init();

    app.screen = rom_ready() ? S_HOME : S_SETUP;
    if (app.screen == S_HOME) music::ensure_recorded();
    if (argc >= 2 && argv[1][0] != '-') ui::on_drop(argv[1]);   // ROM arrastada para o ícone do .exe
    if (cfg.fullscreen) SDL_SetWindowFullscreen(window, true);
    SDL_ShowWindow(window);
    if (test_mode) app.active = true;

    // roteiro de teste (desenvolvimento): PROPHECY_ROTEIRO="quadro:acao;..." e PROPHECY_SAIDA=pasta das capturas
    struct Step { int frame; std::string act; };
    std::vector<Step> script;
    if (const char* r = SDL_getenv("PROPHECY_ROTEIRO")) {
        std::string t = r;
        size_t p = 0;
        while (p < t.size()) {
            size_t e = t.find(';', p); if (e == std::string::npos) e = t.size();
            std::string it = t.substr(p, e - p); p = e + 1;
            size_t c = it.find(':');
            if (c != std::string::npos) script.push_back({atoi(it.c_str()), it.substr(c + 1)});
        }
    }
    std::string shot_dir = SDL_getenv("PROPHECY_SAIDA") ? SDL_getenv("PROPHECY_SAIDA") : "";
    int loop_n = 0;
    uint16_t test_pad = 0;
    std::string want_shot;
    Screen last_screen = app.screen;
    Uint64 last_mouse = SDL_GetTicks();
    double next_frame = SDL_GetTicks() / 1000.0;

    while (!app.quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            int cb; bool cp;
            bool cap = input::capturing(cb, cp);
            bool keyish = e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                          e.type == SDL_EVENT_GAMEPAD_BUTTON_UP || e.type == SDL_EVENT_TEXT_INPUT;
            bool alt_enter = e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT);
            if (!(cap && keyish) && !(app.playing() && keyish) && !alt_enter) ImGui_ImplSDL3_ProcessEvent(&e);
            switch (e.type) {
            case SDL_EVENT_QUIT: app.quit = true; break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: app.quit = true; break;
            case SDL_EVENT_DROP_FILE: ui::on_drop(e.drop.data); break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED: app.active = true; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: app.active = test_mode; break;
            case SDL_EVENT_MOUSE_MOTION: last_mouse = SDL_GetTicks(); break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                last_mouse = SDL_GetTicks();
                if (e.button.button == SDL_BUTTON_LEFT && e.button.clicks == 2 && app.screen == S_GAME && !app.pause && app.panel == P_NONE)
                    ui::toggle_fullscreen();
                break;
            case SDL_EVENT_KEY_DOWN:
                if (cap) break;
                if (!e.key.repeat && (e.key.scancode == SDL_SCANCODE_F11 || alt_enter)) { ui::toggle_fullscreen(); continue; }
                break;
            }
            input::event(e, app.playing());
        }
        if (input::escape_pressed()) {
            if (!app.fatal.empty()) app.fatal.clear();
            else ui::escape();
        }

        for (auto& st : script) if (st.frame == loop_n) {
            const std::string& c = st.act;
            if (c == "play") ui::play();
            else if (c == "pause") app.pause = true;
            else if (c == "resume") app.pause = false;
            else if (c == "video") app.panel = P_VIDEO;
            else if (c == "controls") app.panel = P_CONTROLS;
            else if (c == "close") app.panel = P_NONE;
            else if (c == "home") { app.pause = false; app.screen = S_HOME; }
            else if (c == "reset") app.confirm_reset = true;
            else if (c == "quit") app.quit = true;
            else if (c.rfind("filter=", 0) == 0) cfg.filter = atoi(c.c_str() + 7);
            else if (c.rfind("pad=", 0) == 0) test_pad = (uint16_t)atoi(c.c_str() + 4);
            else if (c.rfind("nav=", 0) == 0) input::test_bits = (uint16_t)atoi(c.c_str() + 4);
            else if (c.rfind("shot=", 0) == 0) want_shot = c.substr(5);
        }
        loop_n++;
        // Select + Start (ou o botão central) abrem e fecham o menu, como o Esc
        input::Nav nav = input::nav(app.playing());
        if (nav.menu) ui::escape();
        else if (nav.back) ui::back();
        // música do menu só fora do jogo
        if (app.screen == S_GAME && last_screen != S_GAME) music::rewind();
        last_screen = app.screen;
        music::update(app.screen != S_GAME && app.active, cfg.volume);

        // emulação: o som manda (fila de ~4 quadros); sem som, pelo relógio
        bool play = app.playing();
        core::set_input(input::mask(play) | (play ? test_pad : 0));
        if (play) {
            if (core::audio) {
                int target = 4 * 800 * 4;
                for (int n = 0; n < 4 && SDL_GetAudioStreamQueued(core::audio) < target; n++) core::run_frame();
            } else {
                double t = SDL_GetTicks() / 1000.0;
                if (t - next_frame > 0.1) next_frame = t;
                for (int n = 0; n < 4 && t >= next_frame; n++) { core::run_frame(); next_frame += 1 / 60.0988; }
            }
            if (SDL_GetTicks() - last_mouse > 1500) SDL_HideCursor(); else SDL_ShowCursor();
        } else {
            SDL_ShowCursor();
            next_frame = SDL_GetTicks() / 1000.0;
        }

        int fbw, fbh;
        SDL_GetWindowSizeInPixels(window, &fbw, &fbh);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        {
            ImGuiIO& io = ImGui::GetIO();
            io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
            auto on = [&](int b) { return (nav.held >> btn_retro_id(b) & 1) != 0; };
            io.AddKeyEvent(ImGuiKey_GamepadDpadUp, on(B_UP));
            io.AddKeyEvent(ImGuiKey_GamepadDpadDown, on(B_DOWN));
            io.AddKeyEvent(ImGuiKey_GamepadDpadLeft, on(B_LEFT));
            io.AddKeyEvent(ImGuiKey_GamepadDpadRight, on(B_RIGHT));
            io.AddKeyEvent(ImGuiKey_GamepadFaceDown, (nav.held & input::NAV_OK) || on(B_START));
        }
        ImGui::NewFrame();
        ui::frame(fbw, fbh);
        ImGui::Render();
        video::clear(fbw, fbh);
        if (app.screen == S_GAME) video::draw_game(fbw, fbh);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (!want_shot.empty() && !shot_dir.empty()) {
            std::vector<uint8_t> px((size_t)fbw * fbh * 4);
            video::read_pixels(fbw, fbh, px.data());
            SDL_Surface* sf = SDL_CreateSurfaceFrom(fbw, fbh, SDL_PIXELFORMAT_ABGR8888, px.data(), fbw * 4);
            SDL_FlipSurface(sf, SDL_FLIP_VERTICAL);
            SDL_SaveBMP(sf, (shot_dir + "/" + want_shot + ".bmp").c_str());
            SDL_DestroySurface(sf);
            want_shot.clear();
        }
        SDL_GL_SwapWindow(window);
        if (!vsync || !play) SDL_Delay(play ? 1 : 4);
    }

    core::shutdown();
    cfg.save();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
