// ROM: confere a ROM da pessoa, aplica o patch BPS embutido e guarda o jogo na pasta do app.
// A ROM original nunca vai junto do app.
#include "common.hpp"
#include "../vendor/miniz/miniz.h"
#include <cstdio>
#include <cstring>

const char* ROM_NAME = "Castlevania III - Dracula's Curse (USA)";
const char* ROM_CRC_TEXT = "ED2465BE";
static const uint32_t ROM_CRC = 0xED2465BE;
static const size_t ROM_BODY = 393216;
static const uint8_t ROM_HEADER[16] = {0x4E, 0x45, 0x53, 0x1A, 0x10, 0x10, 0x50, 0, 0, 0, 0, 0, 0, 0, 0, 0};

uint32_t crc32_of(const uint8_t* d, size_t n, uint32_t crc) {
    static uint32_t t[256];
    static bool ok = false;
    if (!ok) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        ok = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < n; i++) crc = t[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

std::string data_dir() {
    static std::string d;
    if (d.empty()) {
        char* p = SDL_GetPrefPath("GUGASP", "The Prophecy of Blood");
        d = p ? p : "./";
        SDL_free(p);
    }
    return d;
}
std::string base_dir() { const char* b = SDL_GetBasePath(); return b ? b : "./"; }
std::string game_path() { return data_dir() + "The Prophecy of Blood.nes"; }
std::string original_path() { return data_dir() + "original.nes"; }
std::string save_path() { return data_dir() + "The Prophecy of Blood.srm"; }
std::string music_path() { return data_dir() + "menu.wav"; }

bool read_file(const std::string& p, std::vector<uint8_t>& out) {
    size_t n = 0;
    void* d = SDL_LoadFile(p.c_str(), &n);
    if (!d) return false;
    out.assign((uint8_t*)d, (uint8_t*)d + n);
    SDL_free(d);
    return true;
}
bool write_file(const std::string& p, const void* d, size_t n) {
    std::string tmp = p + ".tmp";
    if (!SDL_SaveFile(tmp.c_str(), d, n)) return false;
    SDL_RemovePath(p.c_str());
    return SDL_RenamePath(tmp.c_str(), p.c_str());
}

static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool bps_apply(const Blob& patch, const std::vector<uint8_t>& src, std::vector<uint8_t>& out) {
    const uint8_t* p = patch.data;
    size_t n = patch.size;
    if (n < 16 || memcmp(p, "BPS1", 4)) return false;
    if (crc32_of(p, n - 4) != le32(p + n - 4)) return false;
    if (crc32_of(src.data(), src.size()) != le32(p + n - 12)) return false;
    size_t i = 4;
    auto num = [&](uint64_t& v) -> bool {
        uint64_t d = 0, s = 1;
        while (true) {
            if (i >= n) return false;
            uint8_t x = p[i++];
            d += (x & 0x7F) * s;
            if (x & 0x80) { v = d; return true; }
            s <<= 7;
            d += s;
        }
    };
    uint64_t ss, ts, ms;
    if (!num(ss) || !num(ts) || !num(ms) || ss != src.size()) return false;
    i += ms;
    out.clear();
    out.reserve(ts);
    int64_t sr = 0, tr = 0;
    size_t end = n - 12;
    while (i < end) {
        uint64_t d;
        if (!num(d)) return false;
        size_t len = (d >> 2) + 1;
        switch (d & 3) {
        case 0:
            if (out.size() + len > src.size()) return false;
            out.insert(out.end(), src.begin() + out.size(), src.begin() + out.size() + len);
            break;
        case 1:
            if (i + len > end) return false;
            out.insert(out.end(), p + i, p + i + len);
            i += len;
            break;
        case 2: {
            uint64_t o; if (!num(o)) return false;
            sr += (o & 1) ? -(int64_t)(o >> 1) : (int64_t)(o >> 1);
            if (sr < 0 || sr + len > src.size()) return false;
            out.insert(out.end(), src.begin() + sr, src.begin() + sr + len);
            sr += len;
            break;
        }
        default: {
            uint64_t o; if (!num(o)) return false;
            tr += (o & 1) ? -(int64_t)(o >> 1) : (int64_t)(o >> 1);
            if (tr < 0) return false;
            for (size_t k = 0; k < len; k++) out.push_back(out[tr++]);
        }
        }
    }
    return out.size() == ts && crc32_of(out.data(), out.size()) == le32(p + n - 8);
}

static uint32_t target_crc() {
    Blob b = res_get("hack.bps");
    return b.size > 12 ? le32(b.data + b.size - 8) : 0;
}

static bool install_bytes(const std::vector<uint8_t>& d, std::string& err) {
    std::vector<uint8_t> body;
    if (d.size() >= 16 && !memcmp(d.data(), "NES\x1a", 4)) body.assign(d.begin() + 16, d.end());
    else body = d;
    if (body.size() < 1024) { err = L("Esse arquivo não é uma ROM de NES (.nes).", "That file is not an NES ROM (.nes)."); return false; }
    uint32_t c = crc32_of(body.data(), body.size());
    if (body.size() != ROM_BODY || c != ROM_CRC) {
        char buf[400];
        snprintf(buf, sizeof buf,
                 L("Essa não é a ROM certa (CRC32 %08X). O jogo precisa de %s, CRC32 %s.",
                   "Wrong ROM (CRC32 %08X). The game needs %s, CRC32 %s."), c, ROM_NAME, ROM_CRC_TEXT);
        err = buf;
        return false;
    }
    std::vector<uint8_t> src(ROM_HEADER, ROM_HEADER + 16), out;
    src.insert(src.end(), body.begin(), body.end());
    if (!bps_apply(res_get("hack.bps"), src, out)) {
        err = L("O patch do jogo dentro do app está danificado. Baixe o app de novo.", "The game patch inside the app is damaged. Download the app again.");
        return false;
    }
    if (!write_file(original_path(), src.data(), src.size()) || !write_file(game_path(), out.data(), out.size())) {
        err = L("Não consegui gravar na pasta do app.", "Couldn't write to the app folder.");
        return false;
    }
    music::invalidate();
    music::ensure_recorded();
    return true;
}

bool rom_ready() {
    std::vector<uint8_t> g;
    if (read_file(game_path(), g) && crc32_of(g.data(), g.size()) == target_crc()) return true;
    std::vector<uint8_t> o;
    std::string err;
    return read_file(original_path(), o) && install_bytes(o, err);
}

bool rom_install(const std::string& path, std::string& err) {
    std::vector<uint8_t> d;
    if (!read_file(path, d)) { err = L("Não consegui ler esse arquivo.", "Couldn't read that file."); return false; }
    if (d.size() > 4 && d[0] == 'P' && d[1] == 'K') {
        mz_zip_archive z;
        memset(&z, 0, sizeof z);
        if (!mz_zip_reader_init_mem(&z, d.data(), d.size(), 0)) { err = L("Não consegui abrir o .zip.", "Couldn't open the .zip."); return false; }
        bool found = false;
        for (mz_uint k = 0; k < mz_zip_reader_get_num_files(&z) && !found; k++) {
            char name[512];
            mz_zip_reader_get_filename(&z, k, name, sizeof name);
            size_t ln = strlen(name);
            if (ln > 4 && SDL_strcasecmp(name + ln - 4, ".nes") == 0) {
                size_t sz = 0;
                void* p = mz_zip_reader_extract_to_heap(&z, k, &sz, 0);
                if (p) { d.assign((uint8_t*)p, (uint8_t*)p + sz); mz_free(p); found = true; }
            }
        }
        mz_zip_reader_end(&z);
        if (!found) { err = L("Esse .zip não tem nenhuma ROM .nes dentro.", "That .zip has no .nes ROM inside."); return false; }
    }
    return install_bytes(d, err);
}
