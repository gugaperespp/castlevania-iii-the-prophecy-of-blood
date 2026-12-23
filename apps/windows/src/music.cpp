// Música da tela inicial = o Epitaph do menu do jogo. Não vem no app: é gravada da ROM da pessoa
// pelo próprio app (num processo à parte, --musica-gravar) e fica na pasta dele. Introdução uma vez, depois o laço.
#include "common.hpp"
#include <cstring>

extern std::string exe_path;

namespace music {

static SDL_AudioStream* stream = nullptr;
static std::vector<int16_t> pcm;        // introdução + laço, estéreo
static size_t loop_at = 0, pos = 0;     // em quadros estéreo
static bool loaded = false, playing = false, tried = false;
static SDL_Process* proc = nullptr;
static int rate = 48000;

static void SDLCALL feed(void*, SDL_AudioStream* s, int additional, int) {
    if (pcm.empty()) return;
    size_t frames = pcm.size() / 2;
    int need = additional / 4;
    std::vector<int16_t> out(need * 2);
    for (int i = 0; i < need; i++) {
        if (pos >= frames) pos = loop_at;
        out[2 * i] = pcm[2 * pos];
        out[2 * i + 1] = pcm[2 * pos + 1];
        pos++;
    }
    SDL_PutAudioStreamData(s, out.data(), need * 4);
}

static uint32_t u32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool load() {
    if (loaded) return true;
    std::vector<uint8_t> b;
    if (!read_file(music_path(), b) || b.size() < 64 || memcmp(b.data(), "RIFF", 4)) return false;
    size_t i = 12, data_at = 0, data_len = 0;
    while (i + 8 <= b.size()) {
        uint32_t len = u32(&b[i + 4]);
        if (!memcmp(&b[i], "fmt ", 4)) rate = (int)u32(&b[i + 12]);
        if (!memcmp(&b[i], "loop", 4)) loop_at = u32(&b[i + 8]);
        if (!memcmp(&b[i], "data", 4)) { data_at = i + 8; data_len = len; break; }
        i += 8 + len;
    }
    if (!data_at) return false;
    data_len = SDL_min(data_len, b.size() - data_at) / 4 * 4;
    pcm.resize(data_len / 2);
    memcpy(pcm.data(), &b[data_at], data_len);
    if (loop_at >= pcm.size() / 2) loop_at = 0;
    pos = 0;
    SDL_AudioSpec spec{SDL_AUDIO_S16, 2, rate};
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, nullptr);
    loaded = stream != nullptr;
    return loaded;
}

void ensure_recorded() {
    if (proc || SDL_GetPathInfo(music_path().c_str(), nullptr)) return;
    if (!SDL_GetPathInfo(game_path().c_str(), nullptr)) return;
    std::string tmp = data_dir() + "menu.tmp.wav", g = game_path();
    const char* args[] = {exe_path.c_str(), "--musica-gravar", g.c_str(), tmp.c_str(), nullptr};
    proc = SDL_CreateProcess(args, false);
}

void invalidate() {
    if (stream) { SDL_DestroyAudioStream(stream); stream = nullptr; }
    loaded = false; playing = false; tried = false;
    pcm.clear();
    SDL_RemovePath(music_path().c_str());
}

// chamado a cada volta do laço principal
void update(bool want, float volume) {
    if (proc) {
        int code = -1;
        if (SDL_WaitProcess(proc, false, &code)) {
            SDL_DestroyProcess(proc);
            proc = nullptr;
            std::string tmp = data_dir() + "menu.tmp.wav";
            if (code == 0) { SDL_RemovePath(music_path().c_str()); SDL_RenamePath(tmp.c_str(), music_path().c_str()); }
            else { SDL_RemovePath(tmp.c_str()); tried = true; }
        }
    }
    if (!SDL_WasInit(SDL_INIT_AUDIO)) return;      // computador sem som
    if (!want) {
        if (playing && stream) { SDL_PauseAudioStreamDevice(stream); playing = false; }
        return;
    }
    if (!loaded && !load()) { if (!tried && !proc) { tried = true; ensure_recorded(); } return; }
    SDL_SetAudioStreamGain(stream, volume * 0.85f);
    if (!playing) { SDL_ResumeAudioStreamDevice(stream); playing = true; }
}

// jogo começou: volta ao começo da música na próxima vez
void rewind() {
    if (!stream) return;
    SDL_LockAudioStream(stream);
    pos = 0;
    SDL_ClearAudioStream(stream);
    SDL_UnlockAudioStream(stream);
}

}  // namespace music
