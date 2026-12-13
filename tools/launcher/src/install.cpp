#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "install.hpp"
#include "store.hpp"

#include <atomic>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <thread>
#include <functional>
#include <algorithm>

namespace {

std::mutex g_mu;
InstallStatus g_st;
std::atomic<bool> g_cancel{false};
HANDLE g_child = nullptr;
std::ofstream g_log;
std::thread g_thread;

const char* kDiscName = "Koudelka (USA) (Disc %d)";

void log_line(const std::string& l) {
    std::lock_guard<std::mutex> k(g_mu);
    if (g_log) g_log << l << "\n" << std::flush;
    g_st.tail.push_back(l);
    if (g_st.tail.size() > 200) g_st.tail.erase(g_st.tail.begin(), g_st.tail.begin() + 50);
}
void set_step(int step, const std::string& detail) {
    std::lock_guard<std::mutex> k(g_mu);
    g_st.step = step;
    g_st.progress = 0;
    g_st.detail = detail;
}
void set_progress(float p, const std::string& detail = "") {
    std::lock_guard<std::mutex> k(g_mu);
    g_st.progress = std::clamp(p, 0.0f, 1.0f);
    if (!detail.empty()) g_st.detail = detail;
}

std::wstring W(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n ? n - 1 : 0, 0);
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}
std::string U8(const fs::path& p) { auto s = p.u8string(); return std::string(s.begin(), s.end()); }
std::string lower(std::string s) { std::transform(s.begin(), s.end(), s.begin(), ::tolower); return s; }

// Roda um programa sem janela; cada linha da saÃ­da vai para o log e para on_line.
int run(const std::wstring& cmdline, const fs::path& cwd, const std::vector<std::pair<std::wstring, std::wstring>>& env,
        const std::function<void(const std::string&)>& on_line) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    // Bloco de ambiente: o atual com as variÃ¡veis pedidas por cima.
    std::wstring block;
    {
        LPWCH cur = GetEnvironmentStringsW();
        for (LPWCH p = cur; *p; p += wcslen(p) + 1) {
            std::wstring kv = p;
            std::wstring key = kv.substr(0, kv.find(L'='));
            bool over = false;
            for (auto& e : env) over |= _wcsicmp(e.first.c_str(), key.c_str()) == 0 && !key.empty();
            if (!over) { block += kv; block.push_back(0); }
        }
        FreeEnvironmentStringsW(cur);
        for (auto& e : env) { block += e.first + L"=" + e.second; block.push_back(0); }
        block.push_back(0);
    }
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cl(cmdline.begin(), cmdline.end());
    cl.push_back(0);
    BOOL ok = CreateProcessW(nullptr, cl.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, block.data(),
                             cwd.wstring().c_str(), &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); return -1; }
    {
        std::lock_guard<std::mutex> k(g_mu);
        g_child = pi.hProcess;
    }
    std::string buf;
    char chunk[4096];
    DWORD n;
    while (ReadFile(rd, chunk, sizeof chunk, &n, nullptr) && n) {
        buf.append(chunk, n);
        size_t pos;
        while ((pos = buf.find_first_of("\r\n")) != std::string::npos) {
            std::string line = buf.substr(0, pos);
            buf.erase(0, pos + 1);
            if (!line.empty()) { log_line(line); if (on_line) on_line(line); }
        }
    }
    if (!buf.empty()) { log_line(buf); if (on_line) on_line(buf); }
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    {
        std::lock_guard<std::mutex> k(g_mu);
        g_child = nullptr;
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
}

struct CopyCtx { float base, span; };
DWORD CALLBACK copy_progress(LARGE_INTEGER total, LARGE_INTEGER done, LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD,
                             HANDLE, HANDLE, LPVOID ctx) {
    auto* c = (CopyCtx*)ctx;
    if (total.QuadPart) set_progress(c->base + c->span * (float)((double)done.QuadPart / total.QuadPart));
    return g_cancel ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
}

bool copy_big(const fs::path& from, const fs::path& to, float base, float span) {
    CopyCtx c{base, span};
    BOOL cancel = FALSE;
    return CopyFileExW(from.wstring().c_str(), to.wstring().c_str(), copy_progress, &c, &cancel, 0) != 0;
}

// Leva um disco (.cue, .bin ou .chd) para disc/Koudelka (USA) (Disc N).cue.
bool prepare_disc(const fs::path& dir, int n, const std::string& src_u8, float base, float span) {
    fs::path src = fs::u8path(src_u8);
    char name[64];
    snprintf(name, sizeof name, kDiscName, n);
    fs::path out = dir / "disc";
    std::error_code ec;
    fs::create_directories(out, ec);
    fs::path cue = out / (std::string(name) + ".cue");
    std::string ext = lower(src.extension().string());
    if (fs::equivalent(src, cue, ec)) return true;
    log_line("Disco " + std::to_string(n) + ": " + src_u8);
    if (ext == ".chd") {
        std::wstring cmd = L"\"" + (dir / "setup" / "kdtool.exe").wstring() + L"\" tocue \"" + src.wstring() +
                           L"\" \"" + cue.wstring() + L"\"";
        set_progress(base, "Convertendo o disco " + std::to_string(n) + " (CHD)...");
        return run(cmd, dir, {}, nullptr) == 0 && fs::exists(cue);
    }
    std::vector<fs::path> bins;
    std::vector<std::string> cue_lines;
    if (ext == ".cue") {
        TextDoc d;
        if (!d.load(src)) return false;
        for (auto& l : d.lines) {
            std::string t = trim(l);
            if (t.rfind("FILE", 0) == 0) {
                size_t a = t.find('"'), b = t.rfind('"');
                if (a == std::string::npos || b <= a) return false;
                bins.push_back(src.parent_path() / fs::u8path(t.substr(a + 1, b - a - 1)));
                cue_lines.push_back("@FILE" + t.substr(b + 1));
            } else {
                cue_lines.push_back(l);
            }
        }
    } else if (ext == ".bin") {
        bins.push_back(src);
        cue_lines = {"@FILE BINARY", "  TRACK 01 MODE2/2352", "    INDEX 01 00:00:00"};
    } else {
        log_line("Formato nÃ£o suportado: " + src_u8);
        return false;
    }
    if (bins.empty()) return false;
    std::string out_cue;
    size_t k = 0;
    for (auto& l : cue_lines) {
        if (l.rfind("@FILE", 0) == 0) {
            std::string bn = std::string(name) + (bins.size() > 1 ? " (Track " + std::to_string(k + 1) + ")" : "") + ".bin";
            fs::path dst = out / fs::u8path(bn);
            set_progress(base, "Copiando o disco " + std::to_string(n) + "...");
            if (!fs::equivalent(bins[k], dst, ec) &&
                !copy_big(bins[k], dst, base + span * k / bins.size(), span / bins.size())) {
                log_line("Falha ao copiar " + U8(bins[k]));
                return false;
            }
            out_cue += "FILE \"" + bn + "\"" + l.substr(5) + "\n";
            ++k;
        } else {
            out_cue += l + "\n";
        }
    }
    std::ofstream f(cue, std::ios::binary);
    f << out_cue;
    return (bool)f;
}

void copy_tree(const fs::path& from, const fs::path& to, bool overwrite) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(from, ec); it != fs::recursive_directory_iterator(); ++it) {
        fs::path rel = fs::relative(it->path(), from, ec);
        fs::path dst = to / rel;
        if (it->is_directory()) { fs::create_directories(dst, ec); continue; }
        if (!overwrite && fs::exists(dst)) continue;
        fs::create_directories(dst.parent_path(), ec);
        fs::copy_file(it->path(), dst, fs::copy_options::overwrite_existing, ec);
    }
}

void worker(fs::path dir, std::array<std::string, 4> discs, bool cleanup) {
    auto fail = [&](const std::string& e) {
        std::lock_guard<std::mutex> k(g_mu);
        g_st.error = g_cancel ? "InstalaÃ§Ã£o cancelada." : e;
        g_st.running = false;
        g_st.finished = true;
        g_st.ok = false;
        if (g_log) g_log << "ERRO: " << g_st.error << "\n";
        g_log.close();
    };
    fs::path setup = dir / "setup", src = setup / "source", tc = setup / "toolchain";

    // 1. Discos
    set_step(0, "Preparando os discos...");
    int count = 0;
    for (auto& d : discs) count += !d.empty();
    int done = 0;
    for (int i = 0; i < 4; ++i) {
        if (discs[i].empty()) continue;
        if (g_cancel) return fail("");
        if (!prepare_disc(dir, i + 1, discs[i], (float)done / count, 1.0f / count))
            return fail("NÃ£o consegui preparar o disco " + std::to_string(i + 1) + ". Veja o log.");
        ++done;
    }
    set_progress(1);

    // 2. Recompilar (tÃ­tulo -> C -> exe), tudo com o compilador do pacote.
    set_step(1, "Lendo o disco e traduzindo o cÃ³digo do jogo para C...");
    char d1[64];
    snprintf(d1, sizeof d1, kDiscName, 1);
    fs::path disc1 = dir / "disc" / (std::string(d1) + ".cue");
    std::wstring py = (tc / "python" / "python.exe").wstring();
    std::wstring cmd = L"\"" + py + L"\" psxrecomp\\tools\\title.py build --project-root . --mode release --disc \"" +
                       disc1.wstring() + L"\" \"--cmake-arg=-DPSXRECOMP_BIOS_STEMS=OpenBIOS\" "
                       L"\"--cmake-arg=-DPSX_SDL_BACKEND=SDL3\" \"--cmake-arg=-DFETCHCONTENT_SOURCE_DIR_PSX_LIBWEBP=" +
                       (setup / "deps" / "libwebp").generic_wstring() + L"\"";
    std::wstring path = (setup / "bin").wstring() + L";" + (tc / "bin").wstring() + L";" + (tc / "python").wstring() + L";C:\\Windows\\System32;C:\\Windows";
    int rc = run(cmd, src,
                 {{L"PSXRECOMP_TOOLCHAIN_DIR", tc.wstring()}, {L"PATH", path},
                  {L"PYTHONHOME", L""}, {L"PYTHONPATH", L""}, {L"PYTHONUTF8", L"1"}},
                 [](const std::string& l) {
                     // Ninja: "[12/345] ..." vira a barra de progresso.
                     int a, b;
                     if (l.size() > 2 && l[0] == '[' && sscanf(l.c_str(), "[%d/%d]", &a, &b) == 2 && b > 0)
                         set_progress((float)a / b, "Compilando: " + std::to_string(a) + " de " + std::to_string(b) + " arquivos");
                     else if (l.find("recompil") != std::string::npos || l.find("codegen") != std::string::npos)
                         set_progress(0, "Traduzindo o cÃ³digo do jogo para C...");
                 });
    if (g_cancel) return fail("");
    fs::path out = src / "build" / "release";
    if (rc != 0 || !fs::exists(out / "Koudelka.exe"))
        return fail("A recompilaÃ§Ã£o falhou (cÃ³digo " + std::to_string(rc) + "). Veja o log em setup\\install.log.");

    // 3. Montar a pasta de jogo.
    set_step(2, "Montando a pasta do jogo...");
    std::error_code ec;
    fs::copy_file(out / "Koudelka.exe", dir / "KoudelkaPC.exe", fs::copy_options::overwrite_existing, ec);
    if (ec) return fail("NÃ£o consegui copiar o KoudelkaPC.exe: " + ec.message());
    fs::copy_file(out / "game.toml", dir / "KoudelkaPC.game.toml", fs::copy_options::overwrite_existing, ec);
    for (const char* f : {"input.ini", "keybinds.ini"})
        if (!fs::exists(dir / f)) fs::copy_file(out / f, dir / f, ec);
    set_progress(0.4f);
    for (const char* d : {"bios", "assets", "mods"})
        if (fs::exists(out / d)) copy_tree(out / d, dir / d, std::string(d) != "assets");
    fs::create_directories(dir / "saves", ec);
    set_progress(0.8f);
    if (cleanup) {
        log_line("Apagando os arquivos temporÃ¡rios da compilaÃ§Ã£o...");
        fs::remove_all(src / "build", ec);
    }
    set_progress(1, "Pronto.");
    std::lock_guard<std::mutex> k(g_mu);
    g_st.running = false;
    g_st.finished = true;
    g_st.ok = true;
    if (g_log) g_log << "OK\n";
    g_log.close();
}

}  // namespace

bool install_available(const fs::path& dir) {
    return fs::exists(dir / "setup" / "toolchain" / "python" / "python.exe") &&
           fs::exists(dir / "setup" / "source" / "psxrecomp" / "tools" / "title.py");
}

void install_start(const fs::path& dir, const std::array<std::string, 4>& discs, bool cleanup) {
    if (g_thread.joinable()) g_thread.join();
    {
        std::lock_guard<std::mutex> k(g_mu);
        g_st = InstallStatus{};
        g_st.running = true;
        g_st.started = GetTickCount64() / 1000.0;
        g_log.open(dir / "setup" / "install.log", std::ios::trunc);
    }
    g_cancel = false;
    g_thread = std::thread(worker, dir, discs, cleanup);
}

InstallStatus install_status() {
    std::lock_guard<std::mutex> k(g_mu);
    return g_st;
}

void install_cancel() {
    g_cancel = true;
    std::lock_guard<std::mutex> k(g_mu);
    if (g_child) TerminateProcess(g_child, 1);
}

std::array<std::string, 4> install_guess_discs(const std::string& disc1) {
    std::array<std::string, 4> out{disc1, "", "", ""};
    fs::path p = fs::u8path(disc1);
    std::string name = U8(p.filename());
    size_t at = name.find("Disc 1");
    if (at == std::string::npos) return out;
    for (int n = 2; n <= 4; ++n) {
        std::string other = name;
        other[at + 5] = (char)('0' + n);
        fs::path cand = p.parent_path() / fs::u8path(other);
        if (fs::exists(cand)) out[n - 1] = U8(cand);
    }
    return out;
}

int install_headless(const fs::path& dir, const std::array<std::string, 4>& discs) {
    install_start(dir, discs, false);
    g_thread.join();
    return install_status().ok ? 0 : 1;
}
