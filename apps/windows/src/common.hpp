// The Prophecy of Blood — app para Windows (e Mac, para teste). C++17 + SDL3 + ImGui + Nestopia (libretro).
#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <vector>
#include <cstdint>
#include <map>

// ---------- recursos embutidos (gerados por tools/embed.py) ----------
struct Blob { const unsigned char* data; size_t size; };
Blob res_get(const char* name);

// ---------- idioma ----------
bool lang_pt();
inline const char* L(const char* pt, const char* en) { return lang_pt() ? pt : en; }

// ---------- pastas ----------
std::string data_dir();          // %APPDATA%/GUGASP/The Prophecy of Blood/
std::string base_dir();          // pasta do .exe
std::string game_path();
std::string original_path();
std::string save_path();
std::string music_path();
bool read_file(const std::string& p, std::vector<uint8_t>& out);
bool write_file(const std::string& p, const void* d, size_t n);

// ---------- ROM ----------
extern const char* ROM_NAME;      // Castlevania III - Dracula's Curse (USA)
extern const char* ROM_CRC_TEXT;  // ED2465BE
uint32_t crc32_of(const uint8_t* d, size_t n, uint32_t crc = 0);
bool rom_ready();                            // jogo pronto e na versão deste app (refaz se preciso)
bool rom_install(const std::string& path, std::string& err);

// ---------- configurações ----------
struct Config {
    int filter = 0;          // 0 nítido, 1 suavizado, 2 scanlines, 3 crt
    bool tv_aspect = true;
    bool integer_scale = false;
    bool fullscreen = false;
    float volume = 0.8f;
    std::map<std::string, int> keys;   // botão -> scancode
    std::map<std::string, int> pad;    // botão -> SDL_GamepadButton
    std::map<std::string, int> joy;    // botão -> índice do botão (controle genérico)
    void load();
    void save();
};
extern Config cfg;

// ---------- emulador ----------
namespace core {
bool start(std::string& err);            // carrega o núcleo + jogo + save
bool loaded();
void run_frame();
void reset();
void save_sram(bool force = false);
void shutdown();
const uint32_t* frame(int& w, int& h, uint64_t& seq);
void set_input(uint16_t mask);
extern SDL_AudioStream* audio;
int recorder_main(int argc, char** argv);   // --musica-gravar <rom> <saida.wav>
}

// ---------- entrada ----------
enum NesBtn { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_B, B_A, B_SELECT, B_START, B_COUNT };
extern const char* BTN_ID[B_COUNT];
int btn_retro_id(int b);
namespace input {
void init();
void event(const SDL_Event& e, bool game_active);   // teclado + controles
uint16_t mask(bool game_active);
std::string key_name(int b);
std::string pad_name(int b);
bool dir_only_pad(int b);
std::string controller_name();
bool generic_only();             // só controle genérico (sem mapeamento SDL)
void begin_capture(int b, bool pad);
bool capturing(int& b, bool& pad);
void cancel_capture();
void restore_defaults();
bool escape_pressed();           // Esc (ou Guide do controle) neste quadro
// menus do app pelo controle (qualquer um, genérico também)
enum { NAV_OK = 1 << 12, NAV_BACK = 1 << 13 };
struct Nav { uint16_t held = 0; bool back = false, menu = false; };   // menu = Select + Start
Nav nav(bool game_active);
bool connected();
std::string nav_ok_name();
std::string nav_back_name();
extern uint16_t test_bits;       // só para o roteiro de teste
}

// ---------- vídeo ----------
namespace video {
bool init();
void draw_game(int fbw, int fbh);
void clear(int fbw, int fbh);
void read_pixels(int w, int h, void* out);
unsigned make_texture(const uint8_t* rgba, int w, int h, bool smooth);
}

// ---------- música do menu ----------
namespace music {
void ensure_recorded();
void invalidate();
void update(bool want, float volume);
void rewind();
}

// ---------- interface ----------
enum Screen { S_SETUP, S_HOME, S_GAME };
enum Panel { P_NONE, P_CONTROLS, P_VIDEO };
struct AppState {
    Screen screen = S_SETUP;
    Panel panel = P_NONE;
    bool pause = false;
    bool started = false;
    bool confirm_reset = false;
    bool quit = false;
    std::string setup_error;
    std::string fatal;
    float hint_until = 0;
    bool active = true;
    bool playing() const { return screen == S_GAME && !pause && panel == P_NONE && active; }
};
extern AppState app;
extern SDL_Window* window;
namespace ui {
bool init();
void frame(int fbw, int fbh);
void open_rom_dialog();
void on_drop(const char* path);
void play();
void escape();
void back();                     // "voltar" do controle
void toggle_fullscreen();
}
