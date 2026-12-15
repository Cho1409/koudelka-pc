#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "install.hpp"
#include "proc.hpp"
#include "store.hpp"
#include "lang.hpp"

#include <atomic>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <thread>
#include <functional>
#include <algorithm>

#ifndef KL_VERSION
#define KL_VERSION "dev"
#endif

namespace {

std::mutex g_mu;
InstallStatus g_st;
std::atomic<bool> g_cancel{false};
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

int run(const std::wstring& cmdline, const fs::path& cwd, const Environment& env, const OutputLine& on_line) {
    return run_process(cmdline, cwd, env, [&](const std::string& line) {
        log_line(line);
        if (on_line) on_line(line);
    }, g_cancel);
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

// Hardlink quando o original está no mesmo volume (não ocupa espaço de novo e
// continua valendo se o jogador apagar o original); senão, cópia.
bool link_or_copy(const fs::path& from, const fs::path& to, float base, float span) {
    std::error_code ec;
    fs::remove(to, ec);
    if (CreateHardLinkW(to.wstring().c_str(), from.wstring().c_str(), nullptr)) {
        log_line("Hardlink: " + U8(to.filename()));
        return true;
    }
    return copy_big(from, to, base, span);
}

// Apaga de disc/ os arquivos do disco N (qualquer formato), menos `keep`.
void remove_disc_files(const fs::path& dir, const char* name, const fs::path& keep = {}) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir / "disc", ec)) {
        if (e.path().filename().u8string().rfind(name, 0) != 0) continue;
        if (!keep.empty() && fs::equivalent(e.path(), keep, ec)) continue;
        fs::remove(e.path(), ec);
    }
}

// Leva um disco para disc/: um .chd fica como está (disc/Koudelka (USA) (Disc N).chd,
// metade do tamanho de um BIN; o runtime lê CHD); .cue e .bin viram
// disc/Koudelka (USA) (Disc N).cue com os .bin ao lado. `kept` recebe o arquivo
// que o jogo usa.
bool prepare_disc(const fs::path& dir, int n, const std::string& src_u8, float base, float span, fs::path& kept) {
    fs::path src = fs::u8path(src_u8);
    char name[64];
    snprintf(name, sizeof name, kDiscName, n);
    fs::path out = dir / "disc";
    std::error_code ec;
    fs::create_directories(out, ec);
    fs::path cue = out / (std::string(name) + ".cue");
    fs::path chd = out / (std::string(name) + ".chd");
    std::string ext = lower(src.extension().string());
    if (fs::equivalent(src, cue, ec)) { kept = cue; return true; }
    if (fs::equivalent(src, chd, ec)) { kept = chd; return true; }  // também um hardlink já feito
    log_line("Disco " + std::to_string(n) + ": " + src_u8);
    if (ext == ".chd") {
        set_progress(base, TF("Copying disc %d...", n));
        remove_disc_files(dir, name, src);
        if (!link_or_copy(src, chd, base, span)) {
            log_line("Falha ao copiar " + src_u8);
            return false;
        }
        kept = chd;
        return true;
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
        log_line("Formato não suportado: " + src_u8);
        return false;
    }
    if (bins.empty()) return false;
    std::string out_cue;
    size_t k = 0;
    for (auto& l : cue_lines) {
        if (l.rfind("@FILE", 0) == 0) {
            std::string bn = std::string(name) + (bins.size() > 1 ? " (Track " + std::to_string(k + 1) + ")" : "") + ".bin";
            fs::path dst = out / fs::u8path(bn);
            set_progress(base, TF("Copying disc %d...", n));
            if (k == 0) fs::remove(chd, ec);  // um CHD antigo deste disco
            if (!fs::equivalent(bins[k], dst, ec) &&
                !link_or_copy(bins[k], dst, base + span * k / bins.size(), span / bins.size())) {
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
    kept = cue;
    return (bool)f;
}

const char* kSerials[4] = {"SLUS-01051", "SLUS-01100", "SLUS-01101", "SLUS-01102"};

// Confere o serial no SYSTEM.CNF do disco já levado para disc/ (kdtool info lê
// o .chd ou o .bin da faixa 1). Um disco de outra região é apagado de disc/.
bool disc_is_usa(const fs::path& dir, int n, const fs::path& kept) {
    char name[64];
    snprintf(name, sizeof name, kDiscName, n);
    fs::path img = kept;
    if (lower(kept.extension().string()) == ".cue") {
        img.clear();
        for (const char* suffix : {".bin", " (Track 1).bin"}) {
            fs::path p = dir / "disc" / (std::string(name) + suffix);
            if (fs::exists(p)) { img = p; break; }
        }
    }
    if (img.empty()) return true;  // sem imagem para conferir (não deveria acontecer)
    // "SLUS-01051" aparece no SYSTEM.CNF como "SLUS_010.51".
    std::string s = kSerials[n - 1];
    std::string boot = s.substr(0, 4) + "_" + s.substr(5, 3) + "." + s.substr(8, 2);
    bool found = false;
    // Caminho relativo a dir: o kdtool abre arquivos com fopen (página de código ANSI).
    std::wstring cmd = L"\"" + (dir / "setup" / "kdtool.exe").wstring() + L"\" info \"" +
                       fs::relative(img, dir).wstring() + L"\"";
    int rc = run(cmd, dir, {}, [&](const std::string& l) {
        if (l.find("BOOT") != std::string::npos && l.find(boot) != std::string::npos) found = true;
    });
    if (rc == 0 && found) return true;
    log_line("Serial esperado " + boot + " não encontrado em " + U8(img));
    remove_disc_files(dir, name);
    return false;
}

// Ferramentas de compilação: só servem para recompilar. Cada atualização do jogo
// traz o pacote inteiro de novo, então podem sair depois de uma build boa.
void remove_build_tools(const fs::path& dir) {
    std::error_code ec;
    for (const char* d : {"source", "toolchain", "deps", "tmp-disc"}) fs::remove_all(dir / "setup" / d, ec);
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
        g_st.error = g_cancel ? std::string(T("Installation canceled.")) : e;
        g_st.running = false;
        g_st.finished = true;
        g_st.ok = false;
        if (g_log) g_log << "ERRO: " << g_st.error << "\n";
        g_log.close();
    };
    fs::path setup = dir / "setup", src = setup / "source", tc = setup / "toolchain";

    // 1. Discos
    set_step(0, T("Preparing the discs..."));
    int count = 0;
    for (auto& d : discs) count += !d.empty();
    int done = 0;
    std::array<fs::path, 4> kept;
    for (int i = 0; i < 4; ++i) {
        if (discs[i].empty()) continue;
        if (g_cancel) return fail("");
        if (!prepare_disc(dir, i + 1, discs[i], (float)done / count, 1.0f / count, kept[i])) {
            { std::lock_guard<std::mutex> k(g_mu); g_st.bad_disc = i + 1; }
            return fail(TF("Could not prepare disc %d. See the log.", i + 1));
        }
        if (!disc_is_usa(dir, i + 1, kept[i])) {
            { std::lock_guard<std::mutex> k(g_mu); g_st.bad_disc = i + 1; }
            return fail(TF("This is not Koudelka (USA) disc %d (%s). Other regions are not supported.",
                           i + 1, kSerials[i]));
        }
        ++done;
    }
    set_progress(1);

    // 2. Recompilar (título -> C -> exe), tudo com o compilador do pacote.
    set_step(1, T("Reading the disc and translating the game's code to C..."));
    // O title.py lê BIN/CUE: um disco 1 em CHD vira um BIN temporário em
    // setup/tmp-disc, apagado depois da build.
    fs::path disc1 = kept[0];
    fs::path tmp_disc = setup / "tmp-disc";
    std::error_code tec;
    fs::remove_all(tmp_disc, tec);
    if (lower(disc1.extension().string()) == ".chd") {
        char d1[64];
        snprintf(d1, sizeof d1, kDiscName, 1);
        fs::create_directories(tmp_disc, tec);
        fs::path cue = tmp_disc / (std::string(d1) + ".cue");
        set_progress(0.01f, TF("Converting disc %d (CHD)...", 1));
        std::wstring conv = L"\"" + (setup / "kdtool.exe").wstring() + L"\" tocue \"" + fs::relative(disc1, dir).wstring() +
                            L"\" \"" + fs::relative(cue, dir).wstring() + L"\"";
        if (run(conv, dir, {}, nullptr) != 0 || !fs::exists(cue)) {
            fs::remove_all(tmp_disc, tec);
            return fail(TF("Could not prepare disc %d. See the log.", 1));
        }
        disc1 = cue;
    }
    std::wstring py = (tc / "python" / "python.exe").wstring();
    std::wstring cmd = L"\"" + py + L"\" psxrecomp\\tools\\title.py build --project-root . --mode release --disc \"" +
                       disc1.wstring() + L"\" \"--cmake-arg=-DPSXRECOMP_BIOS_STEMS=OpenBIOS\" "
                       L"\"--cmake-arg=-DPSX_SDL_BACKEND=SDL3\" \"--cmake-arg=-DFETCHCONTENT_SOURCE_DIR_PSX_LIBWEBP=" +
                       (setup / "deps" / "libwebp").generic_wstring() + L"\"";
    std::wstring path = (setup / "bin").wstring() + L";" + (tc / "bin").wstring() + L";" + (tc / "python").wstring() + L";C:\\Windows\\System32;C:\\Windows";
    // O psxrecomp só repassa as linhas "[n/m]" do Ninja quando a compilação
    // termina, então o progresso vem do disco: objetos (.obj) já gravados em
    // build/release contra o total de "build ...obj:" do build.ninja.
    std::atomic<bool> watch_stop{false};
    std::thread watcher([&watch_stop, bd = src / "build" / "release"] {
        const auto t0 = fs::file_time_type::clock::now();
        uintmax_t ninja_size = 0;
        int total = 0;
        while (!watch_stop) {
            for (int i = 0; i < 20 && !watch_stop; ++i) Sleep(100);
            std::error_code ec;
            uintmax_t sz = fs::file_size(bd / "build.ninja", ec);
            if (!ec && sz != ninja_size) {
                ninja_size = sz;
                std::ifstream f(bd / "build.ninja");
                std::string line;
                int n = 0;
                while (std::getline(f, line))
                    if (line.rfind("build ", 0) == 0) {
                        size_t colon = line.find(".obj:");
                        if (colon != std::string::npos) ++n;
                    }
                total = n;
            }
            if (total <= 0) continue;
            int done = 0;
            for (auto it = fs::recursive_directory_iterator(bd, ec); !ec && it != fs::recursive_directory_iterator();
                 it.increment(ec)) {
                if (!it->is_regular_file(ec) || it->path().extension() != ".obj") continue;
                if (it->last_write_time(ec) >= t0) ++done;
            }
            done = std::min(done, total);
            set_progress(std::min(0.99f, 0.1f + 0.9f * done / total), TF("Compiling: %d of %d files", done, total));
        }
    });
    int rc = run(cmd, src,
                 // RETCOMM_TOOLCHAIN_DIR vence o PSXRECOMP_TOOLCHAIN_DIR no psxrecomp: sem
                 // sobrescrever, um PC com a variável de usuário usaria outro compilador.
                 {{L"RETCOMM_TOOLCHAIN_DIR", tc.wstring()}, {L"PSXRECOMP_TOOLCHAIN_DIR", tc.wstring()}, {L"PATH", path},
                  {L"PYTHONHOME", L""}, {L"PYTHONPATH", L""}, {L"PYTHONUTF8", L"1"}, {L"PYTHONUNBUFFERED", L"1"}},
                 [](const std::string& l) {
                     // Só o texto da fase de tradução; os números vêm do watcher acima.
                     // Linhas "[n/m]" e avisos que citam psxrecomp/recompiler chegam
                     // depois e são ignorados.
                     if (l.size() > 2 && l[0] == '[') return;
                     if (install_status().progress < 0.1f &&
                         (l.find("recompil") != std::string::npos || l.find("codegen") != std::string::npos))
                         set_progress(0.05f, T("Translating the game's code to C..."));
                 });
    watch_stop = true;
    watcher.join();
    fs::remove_all(tmp_disc, tec);
    if (g_cancel) return fail("");
    fs::path out = src / "build" / "release";
    if (rc != 0 || !fs::exists(out / "Koudelka.exe"))
        return fail(TF("Recompilation failed (code %d). See the log in setup\\install.log.", rc));

    // 3. Montar a pasta de jogo.
    set_step(2, T("Assembling the game folder..."));
    std::error_code ec;
    fs::copy_file(out / "Koudelka.exe", dir / "KoudelkaPC.exe", fs::copy_options::overwrite_existing, ec);
    if (ec) return fail(TF("Could not copy KoudelkaPC.exe: %s", ec.message().c_str()));
    fs::copy_file(out / "game.toml", dir / "KoudelkaPC.game.toml", fs::copy_options::overwrite_existing, ec);
    {
        // A lista de discos aponta para o que ficou em disc/ (.cue ou .chd).
        std::vector<std::string> list = read_disc_list(dir / "KoudelkaPC.game.toml");
        list.resize(4);
        for (int i = 0; i < 4; ++i) {
            char nm[64];
            snprintf(nm, sizeof nm, kDiscName, i + 1);
            fs::path p = kept[i];
            if (p.empty() && fs::exists(dir / "disc" / (std::string(nm) + ".chd"))) p = dir / "disc" / (std::string(nm) + ".chd");
            if (p.empty()) p = dir / "disc" / (std::string(nm) + ".cue");
            list[i] = fs::relative(p, dir, ec).generic_u8string();
        }
        write_disc_list(dir / "KoudelkaPC.game.toml", list);
    }
    for (const char* f : {"input.ini", "keybinds.ini"})
        if (!fs::exists(dir / f)) fs::copy_file(out / f, dir / f, ec);
    set_progress(0.4f);
    for (const char* d : {"bios", "assets", "mods"})
        if (fs::exists(out / d)) copy_tree(out / d, dir / d, std::string(d) != "assets");
    fs::create_directories(dir / "saves", ec);
    set_progress(0.8f);
    if (cleanup) {
        log_line("Apagando os arquivos da compilação e as ferramentas (setup\\source, setup\\toolchain)...");
        remove_build_tools(dir);
    }
    set_progress(1, T("Ready."));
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
}

void install_shutdown() {
    install_cancel();
    if (g_thread.joinable()) g_thread.join();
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

// ---------------------------------------------------------------- RecompLauncher
namespace {

// Cópia guardada em disc/ (keeps_copy): o .chd ou o .cue do disco N, ou "".
std::string disc_cue(const fs::path& dir, int n) {
    char name[64];
    snprintf(name, sizeof name, kDiscName, n);
    for (const char* ext : {".chd", ".cue"}) {
        fs::path p = dir / "disc" / (std::string(name) + ext);
        if (fs::exists(p)) return U8(p);
    }
    return "";
}

}  // namespace

int install_prepare(const fs::path& dir, std::array<std::string, 4> discs) {
    // Marca de build: só é gravada no fim de uma build completa e apagada antes
    // de começar, para que uma build interrompida nunca pareça pronta.
    const fs::path stamp = dir / "KoudelkaPC.build";
    const std::string want = std::string("koudelka-pc ") + KL_VERSION;
    std::error_code ec;
    bool any = false;
    for (auto& d : discs) any |= !d.empty();
    TextDoc sd;
    bool built = fs::exists(dir / "KoudelkaPC.exe") && sd.load(stamp) && !sd.lines.empty() && trim(sd.lines[0]) == want;
    // Já compilado nesta versão: sem disco novo, ou sem as ferramentas (apagadas
    // depois da build), não há o que refazer.
    if (built && (!any || !install_available(dir))) {
        remove_build_tools(dir);  // uma reinstalação traz o setup de novo
        console_line("progress 1 Already built");
        return 0;
    }
    if (!any) {
        // Sem disco escolhido (keeps_copy): recompila a partir da cópia em disc/.
        for (int n = 1; n <= 4; ++n) discs[n - 1] = disc_cue(dir, n);
        if (discs[0].empty()) {
            console_line("wrong-input disc1 Pick your Koudelka (USA) Disc 1 (.cue, .chd or .bin).");
            return 1;
        }
    }
    fs::remove(stamp, ec);
    if (!install_available(dir)) {
        console_line("The setup files are missing (setup\\toolchain or setup\\source).");
        console_line("Reinstall Koudelka PC, then press Set Up again.");
        return 1;
    }
    console_line("progress 0 Preparing the discs");
    install_start(dir, discs, true);
    static const float base[3] = {0.0f, 0.1f, 0.95f}, span[3] = {0.1f, 0.85f, 0.05f};
    std::string last;
    ULONGLONG last_at = 0;
    for (;;) {
        InstallStatus st = install_status();
        if (st.finished) break;
        int s = std::clamp(st.step, 0, 2);
        char line[512];
        snprintf(line, sizeof line, "progress %.3f %s", base[s] + span[s] * st.progress, st.detail.c_str());
        ULONGLONG now = GetTickCount64();
        if (line != last || now - last_at > 60000) {  // repete a linha a cada minuto: não parece travado
            console_line(line);
            last = line;
            last_at = now;
        }
        Sleep(500);
    }
    if (g_thread.joinable()) g_thread.join();
    InstallStatus st = install_status();
    if (!st.ok) {
        size_t from = st.tail.size() > 8 ? st.tail.size() - 8 : 0;
        if (!st.bad_disc)  // disco recusado: a mensagem basta, sem a listagem do kdtool
            for (size_t i = from; i < st.tail.size(); ++i) console_line(st.tail[i]);
        if (st.bad_disc) {
            console_line("wrong-input disc" + std::to_string(st.bad_disc) + " " + st.error);
        } else {
            console_line(st.error);
        }
        return 1;
    }
    std::ofstream f(stamp, std::ios::trunc);
    f << want << "\n";
    f.close();
    if (!f) {
        console_line("Could not write " + U8(stamp));
        return 1;
    }
    console_line("progress 1 Ready");
    return 0;
}
