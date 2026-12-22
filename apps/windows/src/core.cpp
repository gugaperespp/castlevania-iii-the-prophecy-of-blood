// Hospeda o núcleo libretro (Nestopia, DLL ao lado do .exe). Sem save states de propósito:
// só a SRAM do cartucho (os slots do próprio jogo) é gravada, automaticamente.
#include "common.hpp"
#include "libretro.h"
#include <cstring>
#include <cstdio>

namespace core {

SDL_AudioStream* audio = nullptr;

typedef void (*f_set_env)(retro_environment_t);
typedef void (*f_set_video)(retro_video_refresh_t);
typedef void (*f_set_sample)(retro_audio_sample_t);
typedef void (*f_set_batch)(retro_audio_sample_batch_t);
typedef void (*f_set_poll)(retro_input_poll_t);
typedef void (*f_set_state)(retro_input_state_t);
typedef void (*f_void)();
typedef bool (*f_load)(const retro_game_info*);
typedef void (*f_av)(retro_system_av_info*);
typedef void* (*f_memdata)(unsigned);
typedef size_t (*f_memsize)(unsigned);

static SDL_SharedObject* lib = nullptr;
static f_void p_run, p_reset, p_deinit, p_unload;
static f_memdata p_memdata;
static f_memsize p_memsize;
static bool is_loaded = false, rgb565 = false;
static std::string dir_str;
static std::vector<uint8_t> rom_bytes, last_sram;
static std::string rom_path_str;
static std::vector<uint32_t> pixels(256 * 240);
static int fw = 256, fh = 240;
static uint64_t fseq = 0;
static uint16_t pad = 0;
static int frames_since_save = 0;

// gravador (modo sem tela)
static bool recording = false;
static std::vector<int16_t> rec;

static const char* opt(const char* key) {
    static const char* kv[][2] = {
        {"nestopia_overscan_v_top", "0"},   {"nestopia_overscan_v_bottom", "0"},
        {"nestopia_overscan_h_left", "0"},  {"nestopia_overscan_h_right", "0"},
        {"nestopia_nospritelimit", "disabled"}, {"nestopia_audio_filter", "disabled"},
        {"nestopia_ram_power_state", "0x00"},
    };
    for (auto& p : kv) if (!strcmp(p[0], key)) return p[1];
    return nullptr;
}

static bool cb_env(unsigned cmd, void* data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool*)data = true; return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char**)data = dir_str.c_str(); return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        unsigned v = *(const unsigned*)data;
        if (v == RETRO_PIXEL_FORMAT_XRGB8888) { rgb565 = false; return true; }
        if (v == RETRO_PIXEL_FORMAT_RGB565) { rgb565 = true; return true; }
        return false;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto* v = (retro_variable*)data;
        v->value = v->key ? opt(v->key) : nullptr;
        return v->value != nullptr;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)data = false; return true;
    default: return false;
    }
}

static void cb_video(const void* data, unsigned w, unsigned h, size_t pitch) {
    if (!data || recording) return;
    if (pixels.size() != w * h) pixels.resize(w * h);
    fw = w; fh = h;
    for (unsigned y = 0; y < h; y++) {
        const uint8_t* row = (const uint8_t*)data + y * pitch;
        if (rgb565) {
            const uint16_t* s = (const uint16_t*)row;
            for (unsigned x = 0; x < w; x++) {
                uint32_t p = s[x], r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
                pixels[y * w + x] = 0xFF000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
            }
        } else memcpy(&pixels[y * w], row, w * 4);
    }
    fseq++;
}

static void push_audio(const int16_t* d, size_t frames) {
    if (recording) { rec.insert(rec.end(), d, d + frames * 2); return; }
    if (audio) SDL_PutAudioStreamData(audio, d, (int)(frames * 4));
}
static void cb_sample(int16_t l, int16_t r) { int16_t a[2] = {l, r}; push_audio(a, 1); }
static size_t cb_batch(const int16_t* d, size_t frames) { push_audio(d, frames); return frames; }
static void cb_poll() {}
static int16_t cb_state(unsigned port, unsigned device, unsigned, unsigned id) {
    if (port != 0 || device != RETRO_DEVICE_JOYPAD) return 0;
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t)pad;
    return (pad >> id) & 1;
}

template <class T> static bool sym(T& out, const char* name) {
    out = (T)SDL_LoadFunction(lib, name);
    return out != nullptr;
}

static double sample_rate = 48000;

// carrega núcleo + ROM (uma vez por execução)
static bool boot(const std::string& rom, std::string& err) {
#if defined(_WIN32)
    std::string path = base_dir() + "nestopia_libretro.dll";
#elif defined(__APPLE__)
    std::string path = base_dir() + "nestopia_libretro.dylib";
#else
    std::string path = base_dir() + "nestopia_libretro.so";
#endif
    lib = SDL_LoadObject(path.c_str());
    if (!lib) { err = std::string(L("Não achei o emulador: ", "Emulator not found: ")) + path; return false; }
    f_set_env se; f_set_video sv; f_set_sample ss; f_set_batch sb; f_set_poll sp; f_set_state st;
    f_void init; f_load load; f_av av;
    if (!sym(se, "retro_set_environment") || !sym(sv, "retro_set_video_refresh") || !sym(ss, "retro_set_audio_sample") ||
        !sym(sb, "retro_set_audio_sample_batch") || !sym(sp, "retro_set_input_poll") || !sym(st, "retro_set_input_state") ||
        !sym(init, "retro_init") || !sym(load, "retro_load_game") || !sym(av, "retro_get_system_av_info") ||
        !sym(p_run, "retro_run") || !sym(p_reset, "retro_reset") || !sym(p_memdata, "retro_get_memory_data") ||
        !sym(p_memsize, "retro_get_memory_size") || !sym(p_deinit, "retro_deinit") || !sym(p_unload, "retro_unload_game")) {
        err = L("O emulador está incompleto.", "The emulator is incomplete.");
        return false;
    }
    dir_str = data_dir();
    se(cb_env);
    init();
    sv(cb_video); ss(cb_sample); sb(cb_batch); sp(cb_poll); st(cb_state);
    if (!read_file(rom, rom_bytes)) { err = L("Não consegui ler o jogo.", "Couldn't read the game."); return false; }
    rom_path_str = rom;
    retro_game_info info{rom_path_str.c_str(), rom_bytes.data(), rom_bytes.size(), nullptr};
    if (!load(&info)) { err = L("O emulador recusou a ROM.", "The emulator refused the ROM."); return false; }
    retro_system_av_info a{};
    av(&a);
    if (a.timing.sample_rate > 0) sample_rate = a.timing.sample_rate;
    return true;
}

bool start(std::string& err) {
    if (is_loaded) return true;
    if (!boot(game_path(), err)) return false;
    void* mem = p_memdata(RETRO_MEMORY_SAVE_RAM);
    size_t n = p_memsize(RETRO_MEMORY_SAVE_RAM);
    std::vector<uint8_t> saved;
    if (mem && n && read_file(save_path(), saved)) {
        memcpy(mem, saved.data(), saved.size() < n ? saved.size() : n);
        last_sram = saved;
    }
    SDL_AudioSpec spec{SDL_AUDIO_S16, 2, (int)sample_rate};
    audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (audio) {
        SDL_SetAudioStreamGain(audio, cfg.volume);
        SDL_ResumeAudioStreamDevice(audio);
    }
    is_loaded = true;
    return true;
}

bool loaded() { return is_loaded; }

void run_frame() {
    if (!is_loaded) return;
    p_run();
    if (++frames_since_save >= 60) { frames_since_save = 0; save_sram(); }
}

void reset() {
    if (!is_loaded) return;
    p_reset();
    if (audio) SDL_ClearAudioStream(audio);
}

// grava a SRAM só quando mudou (arquivo .srm, compatível com outros emuladores)
void save_sram(bool force) {
    if (!is_loaded) return;
    void* mem = p_memdata(RETRO_MEMORY_SAVE_RAM);
    size_t n = p_memsize(RETRO_MEMORY_SAVE_RAM);
    if (!mem || !n) return;
    if (!force && last_sram.size() == n && !memcmp(last_sram.data(), mem, n)) return;
    last_sram.assign((uint8_t*)mem, (uint8_t*)mem + n);
    write_file(save_path(), mem, n);
}

void shutdown() {
    if (!is_loaded) return;
    save_sram();
    if (audio) { SDL_DestroyAudioStream(audio); audio = nullptr; }
}

const uint32_t* frame(int& w, int& h, uint64_t& seq) { w = fw; h = fh; seq = fseq; return pixels.data(); }
void set_input(uint16_t m) { pad = m; }

// ---------- gravador da música do menu (processo à parte) ----------
// O roteiro (res/musica.json) aperta START até a tela dos slots; grava introdução + um laço.
static bool parse_plan(std::vector<std::pair<int, int>>& script, long& start, long& ls, long& le) {
    Blob b = res_get("musica.json");
    std::string s((const char*)b.data, b.size);
    auto num_after = [&](const char* key) -> long {
        size_t p = s.find(key);
        if (p == std::string::npos) return -1;
        p = s.find(':', p);
        return strtol(s.c_str() + p + 1, nullptr, 10);
    };
    start = num_after("\"startSample\""); ls = num_after("\"loopStart\""); le = num_after("\"loopEnd\"");
    size_t p = s.find("\"script\"");
    if (p == std::string::npos || start < 0 || ls <= start || le <= ls) return false;
    p = s.find('[', p) + 1;
    while (true) {
        size_t a = s.find('[', p), e = s.find(']', p);
        if (a == std::string::npos || e < a) break;
        int f = 0, btn = 0;
        if (sscanf(s.c_str() + a, "[ %d , %d", &f, &btn) == 2) script.push_back({f, btn});
        p = s.find(']', a) + 1;
    }
    return !script.empty();
}

static void put32(std::vector<uint8_t>& d, uint32_t v) { for (int i = 0; i < 4; i++) d.push_back((v >> (8 * i)) & 255); }
static void put16(std::vector<uint8_t>& d, uint16_t v) { d.push_back(v & 255); d.push_back(v >> 8); }

int recorder_main(int argc, char** argv) {
    if (argc < 4) return 2;
    std::vector<std::pair<int, int>> script;
    long start, ls, le;
    if (!parse_plan(script, start, ls, le)) { fprintf(stderr, "musica.json invalido\n"); return 3; }
    recording = true;
    std::string err;
    if (!boot(argv[2], err)) { fprintf(stderr, "%s\n", err.c_str()); return 4; }
    size_t need = (size_t)(le + 4096) * 2;
    for (int f = 0; rec.size() < need && f < 60 * 60 * 10; f++) {
        pad = 0;
        for (auto& s : script) if (f >= s.first && f < s.first + 6) pad |= (uint16_t)s.second;
        p_run();
    }
    if (rec.size() < need) return 5;
    std::vector<int16_t> intro(rec.begin() + start * 2, rec.begin() + ls * 2);
    std::vector<int16_t> loop(rec.begin() + ls * 2, rec.begin() + le * 2);
    // emenda sem estalo: 10 ms do começo do próximo laço misturados no fim
    int x = (int)(sample_rate / 100);
    for (int i = 0; i < x; i++) {
        double t = (double)i / x;
        for (int c = 0; c < 2; c++) {
            size_t k = loop.size() - 2 * x + 2 * i + c;
            double a = loop[k], nx = rec[(ls - x + i) * 2 + c];
            loop[k] = (int16_t)SDL_clamp((int)(a * (1 - t) + nx * t), -32768, 32767);
        }
    }
    std::vector<uint8_t> d;
    uint32_t bytes = (uint32_t)(intro.size() + loop.size()) * 2;
    d.insert(d.end(), {'R', 'I', 'F', 'F'}); put32(d, 36 + bytes + 12);
    d.insert(d.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}); put32(d, 16); put16(d, 1); put16(d, 2);
    put32(d, (uint32_t)sample_rate); put32(d, (uint32_t)sample_rate * 4); put16(d, 4); put16(d, 16);
    d.insert(d.end(), {'l', 'o', 'o', 'p'}); put32(d, 4); put32(d, (uint32_t)intro.size() / 2);
    d.insert(d.end(), {'d', 'a', 't', 'a'}); put32(d, bytes);
    d.insert(d.end(), (uint8_t*)intro.data(), (uint8_t*)(intro.data() + intro.size()));
    d.insert(d.end(), (uint8_t*)loop.data(), (uint8_t*)(loop.data() + loop.size()));
    return SDL_SaveFile(argv[3], d.data(), d.size()) ? 0 : 6;
}

}  // namespace core
