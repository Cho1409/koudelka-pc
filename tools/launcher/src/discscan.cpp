#include "discscan.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <vector>

extern "C" {
#include "disc.h"
}

namespace fs = std::filesystem;

static std::string lower(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// O kdtool e a libchdr abrem arquivos com fopen (página de código ANSI): passa o
// nome curto 8.3 quando o caminho tem caracteres fora dela.
static std::string ansi_path(const fs::path& p) {
    std::wstring w = p.wstring();
    wchar_t sh[MAX_PATH * 2];
    DWORD n = GetShortPathNameW(w.c_str(), sh, (DWORD)(sizeof sh / sizeof sh[0]));
    if (n > 0 && n < sizeof sh / sizeof sh[0]) w.assign(sh, n);
    int len = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(len > 0 ? len - 1 : 0, '\0');
    if (len > 1) WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, s.data(), len, nullptr, nullptr);
    return s;
}

// Primeiro FILE de um .cue (a faixa de dados).
fs::path cue_data_track(const fs::path& cue) {
    std::ifstream f(cue, std::ios::binary);
    std::string l;
    while (std::getline(f, l)) {
        if (l.rfind("\xef\xbb\xbf", 0) == 0) l.erase(0, 3);
        size_t s = l.find_first_not_of(" \t");
        if (s == std::string::npos || lower(l.substr(s, 4)) != "file") continue;
        size_t a = l.find('"'), b = l.rfind('"');
        std::string name;
        if (a != std::string::npos && b > a) name = l.substr(a + 1, b - a - 1);
        else {  // FILE nome.bin BINARY, sem aspas
            size_t e = l.find_first_of(" \t", s + 4);
            size_t n0 = e == std::string::npos ? e : l.find_first_not_of(" \t", e);
            if (n0 == std::string::npos) return {};
            size_t n1 = l.find_first_of(" \t\r", n0);
            name = l.substr(n0, n1 == std::string::npos ? std::string::npos : n1 - n0);
        }
        return cue.parent_path() / fs::u8path(name);
    }
    return {};
}

std::string disc_serial(const fs::path& image) {
    std::error_code ec;
    fs::path data = image;
    if (lower(image.extension().string()) == ".cue") data = cue_data_track(image);
    if (data.empty() || !fs::is_regular_file(data, ec)) return {};
    kd_disc d;
    if (kd_disc_open(&d, ansi_path(data).c_str()) != 0) return {};
    std::string serial;
    kd_dirent cnf;
    if (kd_iso_find(&d, "/SYSTEM.CNF", &cnf) == 0 && cnf.size > 0 && cnf.size < 4096) {
        std::vector<uint8_t> buf(((cnf.size + KD_SECTOR_USER - 1) / KD_SECTOR_USER) * KD_SECTOR_USER);
        if (kd_disc_read(&d, cnf.lba, cnf.size, buf.data()) == 0) {
            std::string txt((const char*)buf.data(), cnf.size);
            // BOOT = cdrom:\SLUS_010.51;1  ->  SLUS-01051
            size_t b = txt.find("BOOT");
            if (b != std::string::npos) {
                size_t e = txt.find_first_of("\r\n", b);
                std::string line = txt.substr(b, e == std::string::npos ? std::string::npos : e - b);
                size_t s = line.find_last_of("\\:");
                if (s != std::string::npos) {
                    std::string f = line.substr(s + 1);
                    f = f.substr(0, f.find(';'));
                    std::string out;
                    for (char c : f) {
                        if (isalnum((unsigned char)c)) out += (char)toupper((unsigned char)c);
                        if (out.size() == 4 && (c == '_' || c == '-')) out += '-';
                    }
                    if (out.size() == 10 && out[4] == '-') serial = out;
                }
            }
        }
    }
    kd_disc_close(&d);
    return serial;
}

int koudelka_disc_number(const std::string& serial) {
    static const char* k[4] = {"SLUS-01051", "SLUS-01100", "SLUS-01101", "SLUS-01102"};
    for (int i = 0; i < 4; ++i)
        if (serial == k[i]) return i + 1;
    return 0;
}

static int rank(const fs::path& p) {
    std::string e = lower(p.extension().string());
    return e == ".cue" ? 3 : e == ".chd" ? 2 : (e == ".bin" || e == ".iso" || e == ".img") ? 1 : 0;
}

DiscScan scan_disc_folder(const fs::path& dir) {
    DiscScan r;
    std::error_code ec;
    std::vector<fs::path> files;
    auto opts = fs::directory_options::skip_permission_denied;
    for (auto it = fs::recursive_directory_iterator(dir, opts, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (it.depth() >= 2) it.disable_recursion_pending();
        if (it->is_regular_file(ec) && rank(it->path()) > 0) files.push_back(it->path());
    }
    // .bin que já é a faixa de um .cue da lista: basta conferir o .cue.
    std::vector<fs::path> tracks;
    for (const auto& f : files)
        if (rank(f) == 3) {
            fs::path t = cue_data_track(f);
            if (!t.empty()) tracks.push_back(fs::weakly_canonical(t, ec));
        }
    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        int ra = rank(a), rb = rank(b);
        return ra != rb ? ra > rb : a < b;
    });
    for (const auto& f : files) {
        if (rank(f) == 1 && std::find(tracks.begin(), tracks.end(), fs::weakly_canonical(f, ec)) != tracks.end())
            continue;
        std::string s = disc_serial(f);
        if (s.empty()) continue;
        int n = koudelka_disc_number(s);
        if (n == 0) { ++r.ignored; continue; }
        if (r.found[n - 1].empty()) { r.found[n - 1] = f; ++r.count; }
    }
    return r;
}
