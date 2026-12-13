// Koudelka PC — launcher próprio (SDL3 + OpenGL + Dear ImGui).
//
// Fica ao lado de KoudelkaPC.exe e só edita os arquivos que o jogo já lê:
//   settings.toml      vídeo, janela, volume          (formato do psxrecomp)
//   mods/state.toml    resolução interna, PGXP, CRT, filtros, áudio e mods
//   keybinds.ini       teclado    |  input.ini   controle
//   saves/*.mcd        memory cards (leitura e backup)
// Depois inicia o jogo com --no-launcher --disc <disco escolhido>.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_opengl3.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <algorithm>
#include <functional>
#include <array>
#include <chrono>
#include "store.hpp"
#include "install.hpp"
#include "tinyfiledialogs.h"

#ifndef KL_VERSION
#define KL_VERSION "dev"
#endif

// ---------------------------------------------------------------- caminhos
static fs::path g_dir;  // pasta do launcher (= pasta do jogo)
static fs::path P(const char* rel) { return g_dir / fs::u8path(rel); }

static fs::path game_exe() {
    for (const char* n : {"KoudelkaPC.exe", "Koudelka.exe"})
        if (fs::exists(P(n))) return P(n);
    return P("KoudelkaPC.exe");
}
static fs::path game_toml() {
    for (const char* n : {"KoudelkaPC.game.toml", "Koudelka.game.toml", "game.toml"})
        if (fs::exists(P(n))) return P(n);
    return P("game.toml");
}
static void open_folder(const fs::path& p) {
    std::error_code ec;
    fs::create_directories(p, ec);
    ShellExecuteW(nullptr, L"open", p.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------- texturas
struct Tex { GLuint id = 0; int w = 0, h = 0; };
static Tex load_tex(const fs::path& p) {
    Tex t;
    FILE* f = _wfopen(p.wstring().c_str(), L"rb");
    if (!f) return t;
    int n;
    unsigned char* px = stbi_load_from_file(f, &t.w, &t.h, &n, 4);
    fclose(f);
    if (!px) return t;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    return t;
}

// ---------------------------------------------------------------- tema
static ImFont *F_body, *F_bold, *F_small, *F_title, *F_huge, *F_side;
static const ImVec4 GOLD(0.85f, 0.68f, 0.32f, 1.0f);
static const ImVec4 GOLD_DIM(0.55f, 0.43f, 0.20f, 1.0f);
static const ImVec4 PARCH(0.90f, 0.86f, 0.78f, 1.0f);
static const ImVec4 MUTED(0.62f, 0.58f, 0.52f, 1.0f);
static const ImVec4 BLOOD(0.42f, 0.06f, 0.06f, 1.0f);
static const ImVec4 OKC(0.55f, 0.75f, 0.45f, 1.0f);
static const ImVec4 BADC(0.85f, 0.35f, 0.30f, 1.0f);
static ImU32 U(const ImVec4& c, float a = -1) { ImVec4 x = c; if (a >= 0) x.w = a; return ImGui::GetColorU32(x); }

static ImFont* add_font(ImGuiIO& io, std::initializer_list<const char*> files, float size) {
    static const ImWchar ranges[] = {0x0020, 0x00FF, 0x2013, 0x2026, 0x2190, 0x2193, 0x25C6, 0x25C6, 0};
    for (const char* f : files) {
        fs::path p = fs::u8path(f);
        if (p.is_relative()) p = g_dir / p;
        if (fs::exists(p)) return io.Fonts->AddFontFromFileTTF(p.string().c_str(), size, nullptr, ranges);
    }
    return io.Fonts->AddFontDefault();
}

static void apply_style() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0; s.ChildRounding = 2; s.FrameRounding = 2; s.GrabRounding = 2;
    s.PopupRounding = 2; s.ScrollbarRounding = 2; s.TabRounding = 2;
    s.WindowBorderSize = 0; s.ChildBorderSize = 1; s.FrameBorderSize = 1;
    s.FramePadding = ImVec2(10, 6); s.ItemSpacing = ImVec2(10, 9); s.WindowPadding = ImVec2(18, 16);
    s.ScrollbarSize = 12;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = PARCH;
    c[ImGuiCol_TextDisabled] = MUTED;
    c[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ChildBg] = ImVec4(0.03f, 0.02f, 0.02f, 0.78f);
    c[ImGuiCol_PopupBg] = ImVec4(0.06f, 0.04f, 0.03f, 0.97f);
    c[ImGuiCol_Border] = ImVec4(0.55f, 0.43f, 0.20f, 0.45f);
    c[ImGuiCol_FrameBg] = ImVec4(0.10f, 0.07f, 0.05f, 0.90f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.22f, 0.10f, 0.07f, 0.95f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.32f, 0.10f, 0.08f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.16f, 0.07f, 0.05f, 0.95f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.38f, 0.09f, 0.07f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.50f, 0.12f, 0.08f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.30f, 0.08f, 0.06f, 0.85f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.40f, 0.10f, 0.07f, 0.95f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.50f, 0.12f, 0.08f, 1.0f);
    c[ImGuiCol_CheckMark] = GOLD;
    c[ImGuiCol_SliderGrab] = GOLD_DIM;
    c[ImGuiCol_SliderGrabActive] = GOLD;
    c[ImGuiCol_Separator] = ImVec4(0.55f, 0.43f, 0.20f, 0.35f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0.3f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.45f, 0.35f, 0.17f, 0.7f);
    c[ImGuiCol_TableHeaderBg] = ImVec4(0.18f, 0.08f, 0.05f, 0.9f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, 0.03f);
    c[ImGuiCol_TableBorderLight] = ImVec4(0.55f, 0.43f, 0.20f, 0.2f);
    c[ImGuiCol_TableBorderStrong] = ImVec4(0.55f, 0.43f, 0.20f, 0.4f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.6f);
}

// Linha dourada com um losango no meio.
static void ornament(float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float y = p.y + 6, cx = p.x + w * 0.5f;
    dl->AddLine(ImVec2(p.x, y), ImVec2(cx - 10, y), U(GOLD_DIM, 0.8f));
    dl->AddLine(ImVec2(cx + 10, y), ImVec2(p.x + w, y), U(GOLD_DIM, 0.8f));
    dl->AddQuadFilled(ImVec2(cx, y - 5), ImVec2(cx + 6, y), ImVec2(cx, y + 5), ImVec2(cx - 6, y), U(GOLD));
    ImGui::Dummy(ImVec2(w, 14));
}

static void heading(const char* title, const char* subtitle) {
    ImGui::PushFont(F_title);
    ImGui::TextColored(GOLD, "%s", title);
    ImGui::PopFont();
    if (subtitle) ImGui::TextColored(MUTED, "%s", subtitle);
    ornament(ImGui::GetContentRegionAvail().x);
}

static void section(const char* name) {
    ImGui::Spacing();
    ImGui::PushFont(F_bold);
    ImGui::TextColored(GOLD, "%s", name);
    ImGui::PopFont();
}

static bool big_button(const char* label, ImVec2 size, bool primary) {
    ImGui::PushFont(primary ? F_title : F_bold);
    ImGui::PushStyleColor(ImGuiCol_Button, primary ? ImVec4(0.40f, 0.05f, 0.05f, 0.95f) : ImVec4(0.12f, 0.07f, 0.05f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, primary ? ImVec4(0.58f, 0.09f, 0.07f, 1) : ImVec4(0.30f, 0.09f, 0.06f, 1));
    ImGui::PushStyleColor(ImGuiCol_Text, primary ? ImVec4(1.0f, 0.86f, 0.52f, 1) : PARCH);
    ImGui::PushStyleColor(ImGuiCol_Border, GOLD_DIM);
    bool r = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    ImGui::PopFont();
    return r;
}

static void help(const char* text) {
    ImGui::SameLine();
    ImGui::TextColored(GOLD_DIM, "(?)");
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(380);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

// Rótulo à esquerda, controle alinhado numa coluna.
static void label(const char* text) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    ImGui::SameLine(250);
    ImGui::SetNextItemWidth(280);
}

// ---------------------------------------------------------------- estado
static std::string g_status;
static double g_status_until = 0;
static void status(const std::string& s) { g_status = s; g_status_until = ImGui::GetTime() + 5; }

// Opção do settings.toml ([video] / [audio]). sel = -1: "Padrão do jogo" (chave ausente).
struct Opt {
    const char* section; const char* key; bool boolean;
    std::vector<const char*> values, labels;
    int sel = -1; bool changed = false;
};
static Opt C_ires{"video", "internal_resolution", false, {"1x", "2x", "3x", "4x", "5x", "6x", "8x"},
    {"Nativa (320x240)", "2x (640x480)", "3x (960x720)", "4x (1280x960)", "5x (1600x1200)", "6x (1920x1440)", "8x (2560x1920)"}};
static Opt C_geom{"video", "geometry_correction", true, {"false", "true"}, {"Desligada", "Ligada"}};
static Opt C_persp{"video", "perspective_texturing", true, {"false", "true"}, {"Desligada", "Ligada"}};
static Opt C_smooth{"video", "antialiasing", true, {"false", "true"}, {"Nítida (pixels)", "Suave (linear)"}};
static Opt C_texf{"video", "texture_filtering", false, {"nearest", "bilinear", "stable", "xbr"},
    {"Pixels (nearest)", "Bilinear", "Bilinear estável (só 3D)", "xBR"}};
static Opt C_fmv{"video", "fmv_filter", false, {"nearest", "bilinear", "sharp", "bicubic"},
    {"Pixels (nearest)", "Bilinear", "Nítido", "Bicúbico"}};
static Opt C_dither{"video", "dithering", false, {"off", "on", "fine"}, {"Desligado", "Original", "Fino"}};
static Opt C_crt{"video", "crt_filter", false, {"raw", "crt", "composite", "trinitron"},
    {"Desligado", "TV CRT", "Composto", "Trinitron"}};
static Opt C_scan{"video", "scanlines", true, {"false", "true"}, {"Desligadas", "Ligadas"}};
static Opt C_audio{"audio", "spu_hq", true, {"false", "true"}, {"Desligado", "Ligado"}};
static Opt* g_opts[] = {&C_ires, &C_geom, &C_persp, &C_smooth, &C_texf, &C_fmv, &C_dither, &C_crt, &C_scan, &C_audio};

struct Setting { const char* section; const char* key; bool changed = false; };
static TextDoc g_settings, g_keys, g_pad, g_lini;
static ModState g_mods;
static bool g_settings_existed = false;

static int s_renderer = 0;          // 0 opengl, 1 vulkan, 2 software
static int s_fullscreen = 0;        // 0 janela, 1 tela cheia sem borda, 2 exclusiva
static int s_width = 1;             // índice em k_widths
static int s_vsync = 1;             // 0 off, 1 on, 2 vrr
static int s_volume = 100;
static bool d_renderer, d_fullscreen, d_width, d_vsync, d_volume;
static const int k_widths[] = {960, 1280, 1600, 1920, 2560, 2880};

static int g_boot_disc = 0;
static bool g_backup_on_play = true;
static bool g_close_on_play = false;

struct Cheat { std::string name, codes; bool on = false; };
static std::vector<Cheat> g_cheats;
static std::vector<ModPackage> g_packages;
static std::vector<std::string> g_discs;
static std::vector<MemoryCard> g_cards;

static void load_opt(Opt& o) {
    o.changed = false;
    o.sel = -1;
    bool found = false;
    std::string v = g_settings.get(o.section, o.key, &found);
    if (!found) return;
    for (size_t i = 0; i < o.values.size(); ++i)
        if (v == o.values[i]) o.sel = (int)i;
}

static void save_opt(Opt& o) {
    if (!o.changed) return;
    if (o.sel < 0) g_settings.erase(o.section, o.key);
    else g_settings.set(o.section, o.key, o.boolean ? std::string(o.values[o.sel]) : quote(o.values[o.sel]));
    o.changed = false;
}

static void load_cheats() {
    g_cheats.clear();
    TextDoc d;
    d.load(P("cheats.txt"));
    for (const auto& raw : d.lines) {
        std::string l = trim(raw);
        if (l.empty() || l[0] == '#') continue;
        if (l.size() > 3 && l[0] == '[' && l[2] == ']') {
            g_cheats.push_back({trim(l.substr(3)), "", l[1] == 'x' || l[1] == 'X'});
        } else if (!g_cheats.empty()) {
            g_cheats.back().codes += (g_cheats.back().codes.empty() ? "" : "\n") + l;
        }
    }
}

static void save_cheats() {
    TextDoc d;
    d.lines = {"# Koudelka PC - cheats (codigos GameShark / Action Replay de PS1).",
               "# [x] = ligado, [ ] = desligado. Uma linha por codigo: AAAAAAAA VVVV", ""};
    for (const auto& c : g_cheats) {
        d.lines.push_back(std::string(c.on ? "[x] " : "[ ] ") + (c.name.empty() ? "Sem nome" : c.name));
        size_t a = 0;
        while (a <= c.codes.size()) {
            size_t b = c.codes.find('\n', a);
            if (b == std::string::npos) b = c.codes.size();
            std::string line = trim(c.codes.substr(a, b - a));
            if (!line.empty()) d.lines.push_back(line);
            a = b + 1;
        }
        d.lines.push_back("");
    }
    d.save(P("cheats.txt"));
}

static void scan_cards() {
    g_cards.clear();
    std::error_code ec;
    std::vector<fs::path> files;
    for (const fs::path& dir : {P("saves"), g_dir})
        if (fs::is_directory(dir, ec))
            for (const auto& e : fs::directory_iterator(dir, ec)) {
                std::string ext = e.path().extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (ext == ".mcd" || ext == ".mcr") files.push_back(e.path());
            }
    std::sort(files.begin(), files.end());
    for (const auto& f : files) g_cards.push_back(read_card(f));
}

static void load_all() {
    g_settings_existed = g_settings.load(P("settings.toml"));
    TextDoc gt;
    gt.load(game_toml());
    std::string r = g_settings.get("video", "renderer");
    if (r.empty()) r = gt.get("video", "renderer");
    s_renderer = r == "vulkan" ? 1 : r == "software" ? 2 : 0;
    s_fullscreen = std::clamp(atoi(g_settings.get("video", "fullscreen").c_str()), 0, 2);
    int w = atoi(g_settings.get("video", "window_width").c_str());
    s_width = 1;
    for (int i = 0; i < (int)(sizeof k_widths / sizeof *k_widths); ++i) if (k_widths[i] == w) s_width = i;
    std::string v = g_settings.get("video", "vsync");
    s_vsync = v == "off" || v == "false" ? 0 : v == "vrr" ? 2 : 1;
    bool f;
    std::string vol = g_settings.get("audio", "volume", &f);
    s_volume = f ? std::clamp(atoi(vol.c_str()), 0, 100) : 100;
    d_renderer = d_fullscreen = d_width = d_vsync = d_volume = false;

    g_mods.doc.load(P("mods/state.toml"));
    for (auto* o : g_opts) load_opt(*o);

    // Cópia dos mapeamentos originais para "Restaurar padrão".
    std::error_code ec;
    for (const char* n : {"keybinds.ini", "input.ini"}) {
        fs::path o = P(n), b = o;
        b += ".orig";
        if (fs::exists(o) && !fs::exists(b)) fs::copy_file(o, b, ec);
    }
    g_keys.load(P("keybinds.ini"));
    g_pad.load(P("input.ini"));

    g_lini.load(P("launcher.ini"));
    g_boot_disc = atoi(g_lini.get("launcher", "boot_disc").c_str());
    g_backup_on_play = g_lini.get("launcher", "backup_saves") != "false";
    g_close_on_play = g_lini.get("launcher", "close_on_play") == "true";

    g_discs = read_disc_list(game_toml());
    if (g_discs.empty()) g_discs.push_back("disc/Koudelka (USA) (Disc 1).cue");
    g_boot_disc = std::clamp(g_boot_disc, 0, (int)g_discs.size() - 1);
    g_packages = scan_mods(P("mods"));
    load_cheats();
    scan_cards();
}

static bool save_all() {
    if (!g_settings_existed && g_settings.lines.empty()) {
        g_settings.lines = {"# psxrecomp user settings - written by the launcher. Safe to hand-edit.",
                            "settings_format = 2", "", "legacy_builtin_settings_migrated = true", ""};
    }
    static const char* rn[] = {"opengl", "vulkan", "software"};
    static const char* vn[] = {"off", "on", "vrr"};
    bool any = d_renderer || d_fullscreen || d_width || d_vsync || d_volume;
    for (auto* o : g_opts) { any |= o->changed; save_opt(*o); }
    if (d_renderer) g_settings.set("video", "renderer", quote(rn[s_renderer]));
    if (d_fullscreen) g_settings.set("video", "fullscreen", std::to_string(s_fullscreen));
    if (d_width) g_settings.set("video", "window_width", std::to_string(k_widths[s_width]));
    if (d_vsync) g_settings.set("video", "vsync", quote(vn[s_vsync]));
    if (d_volume) g_settings.set("audio", "volume", std::to_string(s_volume));
    bool ok = true;
    if (any) { ok &= g_settings.save(P("settings.toml")); g_settings_existed = true; }
    d_renderer = d_fullscreen = d_width = d_vsync = d_volume = false;

    if (!g_mods.doc.lines.empty()) ok &= g_mods.doc.save(P("mods/state.toml"));

    ok &= g_keys.save(P("keybinds.ini"));
    ok &= g_pad.save(P("input.ini"));
    g_lini.set("launcher", "boot_disc", std::to_string(g_boot_disc));
    g_lini.set("launcher", "backup_saves", g_backup_on_play ? "true" : "false");
    g_lini.set("launcher", "close_on_play", g_close_on_play ? "true" : "false");
    ok &= g_lini.save(P("launcher.ini"));
    save_cheats();
    return ok;
}

static fs::path backup_card(const fs::path& card) {
    char stamp[32];
    time_t t = time(nullptr);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
    fs::path dir = P("saves/backups");
    std::error_code ec;
    fs::create_directories(dir, ec);
    fs::path dst = dir / (card.stem().string() + "_" + stamp + card.extension().string());
    fs::copy_file(card, dst, fs::copy_options::overwrite_existing, ec);
    // Mantém os 20 backups mais recentes de cada cartão.
    std::vector<fs::path> mine;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.path().filename().string().rfind(card.stem().string() + "_", 0) == 0) mine.push_back(e.path());
    std::sort(mine.begin(), mine.end());
    while (mine.size() > 20) { fs::remove(mine.front(), ec); mine.erase(mine.begin()); }
    return ec ? fs::path() : dst;
}

// ---------------------------------------------------------------- jogo
static PROCESS_INFORMATION g_proc{};
static bool g_running = false;

static void launch(SDL_Window* win) {
    if (!save_all()) status("Atenção: não consegui salvar todas as configurações.");
    if (g_backup_on_play) for (const auto& c : g_cards) if (c.valid) backup_card(c.path);
    fs::path exe = game_exe();
    if (!fs::exists(exe)) { status("Não encontrei KoudelkaPC.exe nesta pasta."); return; }
    fs::path disc = g_dir / fs::u8path(g_discs[g_boot_disc]);
    std::wstring cmd = L"\"" + exe.wstring() + L"\" --no-launcher";
    if (fs::exists(disc)) cmd += L" --disc \"" + disc.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessW(exe.wstring().c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        g_dir.wstring().c_str(), &si, &g_proc)) {
        status("Falha ao iniciar o jogo (erro " + std::to_string(GetLastError()) + ").");
        return;
    }
    g_running = true;
    if (g_close_on_play) { SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q); return; }
    SDL_HideWindow(win);
}

// ---------------------------------------------------------------- captura de botões
enum Capture { CAP_NONE, CAP_KEY, CAP_PAD };
static Capture g_cap = CAP_NONE;
static std::string g_cap_key;  // nome da entrada (cross, l1...)
static std::vector<SDL_Gamepad*> g_pads;

static void handle_capture(const SDL_Event& e) {
    if (g_cap == CAP_NONE) return;
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) { g_cap = CAP_NONE; return; }
    if (g_cap == CAP_KEY && e.type == SDL_EVENT_KEY_DOWN) {
        const char* n = SDL_GetKeyName(e.key.key);
        if (n && *n) g_keys.set("player1", g_cap_key, n);
        g_cap = CAP_NONE;
    } else if (g_cap == CAP_PAD && e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        const char* n = SDL_GetGamepadStringForButton((SDL_GamepadButton)e.gbutton.button);
        if (n) g_pad.set("mapping", g_cap_key, n);
        g_cap = CAP_NONE;
    } else if (g_cap == CAP_PAD && e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && std::abs((int)e.gaxis.value) > 24000) {
        SDL_GamepadAxis a = (SDL_GamepadAxis)e.gaxis.axis;
        const char* n = SDL_GetGamepadStringForAxis(a);
        if (n) {
            std::string v = n;
            if (a != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && a != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) v += e.gaxis.value < 0 ? "-" : "+";
            g_pad.set("mapping", g_cap_key, v);
        }
        g_cap = CAP_NONE;
    }
}

// ---------------------------------------------------------------- páginas
enum Page { PG_HOME, PG_DISCS, PG_SAVES, PG_VIDEO, PG_SOUND, PG_CONTROLS, PG_CHEATS, PG_MODS, PG_ABOUT, PG_INSTALL, PG_COUNT };
static const char* k_pages[PG_COUNT] = {"Início", "Discos", "Saves", "Gráficos", "Som", "Controles", "Cheats", "Mods", "Sobre", "Instalação"};
static const char* k_bg[PG_COUNT] = {"home", "discs", "saves", "video", "sound", "controls", "cheats", "mods", "about", "install"};
static int g_page = PG_HOME;
static bool g_need_install = false;  // sem KoudelkaPC.exe: só a página de instalação
static SDL_Window* g_win;

static bool combo_choice(const char* id, Opt& c) {
    const char* preview = c.sel < 0 ? "Padrão do jogo" : c.labels[c.sel];
    bool changed = false;
    if (ImGui::BeginCombo(id, preview)) {
        if (ImGui::Selectable("Padrão do jogo", c.sel < 0) && c.sel >= 0) { c.sel = -1; changed = true; }
        for (int i = 0; i < (int)c.labels.size(); ++i)
            if (ImGui::Selectable(c.labels[i], c.sel == i) && c.sel != i) { c.sel = i; changed = true; }
        ImGui::EndCombo();
    }
    if (changed) c.changed = true;
    return changed;
}

static void combo_int(const char* id, int* v, const std::vector<const char*>& items, bool* dirty) {
    if (ImGui::BeginCombo(id, items[*v])) {
        for (int i = 0; i < (int)items.size(); ++i)
            if (ImGui::Selectable(items[i], *v == i) && *v != i) { *v = i; *dirty = true; }
        ImGui::EndCombo();
    }
}

static int card_saves() { int n = 0; for (auto& c : g_cards) n += (int)c.saves.size(); return n; }

static void page_home() {
    ImGui::Dummy(ImVec2(0, 30));
    ImGui::PushFont(F_huge);
    ImGui::TextColored(GOLD, "Koudelka");
    ImGui::PopFont();
    ImGui::PushFont(F_bold);
    ImGui::TextColored(PARCH, "Gales, 1898. O mosteiro de Nemeton guarda os seus mortos.");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 8));
    ornament(420);
    ImGui::Dummy(ImVec2(0, 8));
    if (big_button("Jogar", ImVec2(260, 64), true)) launch(g_win);
    ImGui::Dummy(ImVec2(0, 16));

    ImGui::BeginChild("resumo", ImVec2(460, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    fs::path disc = g_dir / fs::u8path(g_discs[g_boot_disc]);
    ImGui::TextColored(MUTED, "Disco de início");
    ImGui::SameLine(170);
    ImGui::Text("Disco %d", g_boot_disc + 1);
    ImGui::SameLine();
    ImGui::TextColored(fs::exists(disc) ? OKC : BADC, fs::exists(disc) ? "pronto" : "não encontrado");
    ImGui::TextColored(MUTED, "Memory cards");
    ImGui::SameLine(170);
    ImGui::Text("%d arquivo(s), %d save(s)", (int)g_cards.size(), card_saves());
    ImGui::TextColored(MUTED, "Resolução interna");
    ImGui::SameLine(170);
    ImGui::TextUnformatted(C_ires.sel < 0 ? "Padrão do jogo" : C_ires.labels[C_ires.sel]);
    ImGui::TextColored(MUTED, "Executável");
    ImGui::SameLine(170);
    ImGui::TextColored(fs::exists(game_exe()) ? OKC : BADC, "%s", game_exe().filename().string().c_str());
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::BeginChild("dica", ImVec2(460, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(MUTED, "Durante o jogo, F10 ou Ctrl+L abre o menu (troca de disco, salvar estado, vídeo). "
                              "O jogo só grava no memory card nas salas marcadas com [S].");
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
}

static void page_discs() {
    heading("Discos", "Koudelka ocupa 4 discos. Escolha por qual o jogo deve começar.");
    ImGui::BeginChild("discs", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    static const char* serials[] = {"SLUS-01051", "SLUS-01100", "SLUS-01101", "SLUS-01102"};
    if (ImGui::BeginTable("t", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Início", ImGuiTableColumnFlags_WidthFixed, 70);
        ImGui::TableSetupColumn("Disco", ImGuiTableColumnFlags_WidthFixed, 120);
        ImGui::TableSetupColumn("Serial", ImGuiTableColumnFlags_WidthFixed, 130);
        ImGui::TableSetupColumn("Arquivo");
        ImGui::TableHeadersRow();
        for (int i = 0; i < (int)g_discs.size(); ++i) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushID(i);
            if (ImGui::RadioButton("##boot", g_boot_disc == i)) g_boot_disc = i;
            ImGui::PopID();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("Disco %d", i + 1);
            ImGui::TableNextColumn();
            ImGui::TextColored(MUTED, "%s", i < 4 ? serials[i] : "");
            ImGui::TableNextColumn();
            bool ok = fs::exists(g_dir / fs::u8path(g_discs[i]));
            ImGui::TextColored(ok ? OKC : BADC, "%s", ok ? "encontrado" : "faltando");
            ImGui::SameLine();
            ImGui::TextColored(MUTED, "%s", g_discs[i].c_str());
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    section("Troca de disco durante o jogo");
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Quando a história pedir o próximo disco, abra o menu com F10 ou Ctrl+L e escolha o disco "
                           "pedido. Não é preciso fechar o jogo. Começar por outro disco só serve para continuar um "
                           "save que já está nele.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    if (ImGui::Button("Abrir pasta dos discos")) open_folder((g_dir / fs::u8path(g_discs[0])).parent_path());
}

static void page_saves() {
    heading("Saves", "Memory cards do jogo (pasta saves). Faça backups antes de arriscar.");
    ImGui::Checkbox("Fazer backup automático dos cartões sempre que eu clicar em Jogar", &g_backup_on_play);
    if (ImGui::Button("Atualizar")) scan_cards();
    ImGui::SameLine();
    if (ImGui::Button("Abrir pasta de saves")) open_folder(P("saves"));
    ImGui::SameLine();
    if (ImGui::Button("Abrir backups")) open_folder(P("saves/backups"));
    if (g_cards.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(MUTED, "Nenhum memory card ainda. Ele é criado na primeira vez que o jogo grava.");
        return;
    }
    static std::string confirm;  // caminho do backup a restaurar
    static fs::path confirm_target;
    for (size_t ci = 0; ci < g_cards.size(); ++ci) {
        auto& card = g_cards[ci];
        ImGui::PushID((int)ci);
        section(card.path.filename().string().c_str());
        ImGui::BeginChild("card", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        if (!card.valid) {
            ImGui::TextColored(BADC, "Arquivo não reconhecido como memory card de 128 KB.");
        } else {
            ImGui::TextColored(MUTED, "%d save(s), %d bloco(s) livre(s) de 15", (int)card.saves.size(), card.free_blocks);
            if (!card.saves.empty() && ImGui::BeginTable("s", 3, ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Bloco", ImGuiTableColumnFlags_WidthFixed, 60);
                ImGui::TableSetupColumn("Tamanho", ImGuiTableColumnFlags_WidthFixed, 80);
                ImGui::TableSetupColumn("Save");
                ImGui::TableHeadersRow();
                for (auto& s : card.saves) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::Text("%d", s.first_block);
                    ImGui::TableNextColumn(); ImGui::Text("%d bloco%s", s.blocks, s.blocks > 1 ? "s" : "");
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(s.title.c_str());
                    ImGui::SameLine(); ImGui::TextColored(MUTED, "%s", s.code.c_str());
                }
                ImGui::EndTable();
            }
        }
        if (ImGui::Button("Fazer backup agora")) {
            fs::path b = backup_card(card.path);
            status(b.empty() ? "Falha no backup." : "Backup salvo em saves/backups/" + b.filename().string());
        }
        ImGui::SameLine();
        if (ImGui::Button("Restaurar um backup...")) ImGui::OpenPopup("restore");
        if (ImGui::BeginPopup("restore")) {
            std::error_code ec;
            std::vector<fs::path> list;
            if (fs::is_directory(P("saves/backups"), ec))
                for (const auto& e : fs::directory_iterator(P("saves/backups"), ec))
                    if (e.path().filename().string().rfind(card.path.stem().string() + "_", 0) == 0) list.push_back(e.path());
            std::sort(list.rbegin(), list.rend());
            if (list.empty()) ImGui::TextColored(MUTED, "Nenhum backup deste cartão.");
            for (auto& b : list)
                if (ImGui::Selectable(b.filename().string().c_str())) { confirm = b.string(); confirm_target = card.path; }
            ImGui::EndPopup();
        }
        ImGui::EndChild();
        ImGui::PopID();
    }
    if (!confirm.empty()) ImGui::OpenPopup("Restaurar backup?");
    if (ImGui::BeginPopupModal("Restaurar backup?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Substituir %s por\n%s?", confirm_target.filename().string().c_str(), fs::path(confirm).filename().string().c_str());
        ImGui::TextColored(MUTED, "O cartão atual ganha um backup antes, então dá para voltar atrás.");
        if (ImGui::Button("Restaurar", ImVec2(140, 0))) {
            backup_card(confirm_target);
            std::error_code ec;
            fs::copy_file(confirm, confirm_target, fs::copy_options::overwrite_existing, ec);
            status(ec ? "Falha ao restaurar." : "Backup restaurado.");
            scan_cards();
            confirm.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(140, 0))) { confirm.clear(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

static void preset(int level) {
    // 0 original, 1 equilibrado, 2 alto
    static const int ires[] = {0, 3, 5};
    C_ires.sel = ires[level];
    C_geom.sel = C_persp.sel = level ? 1 : 0;
    C_crt.sel = 0;
    C_scan.sel = 0;
    C_smooth.sel = level ? 1 : 0;
    C_texf.sel = level == 2 ? 2 : 0;
    C_fmv.sel = level ? 1 : 0;
    for (auto* c : {&C_ires, &C_geom, &C_persp, &C_crt, &C_scan, &C_smooth, &C_texf, &C_fmv}) c->changed = true;
}

static void page_video() {
    heading("Gráficos", "Resolução, janela e filtros. As mudanças valem na próxima vez que o jogo abrir.");
    ImGui::TextColored(MUTED, "Predefinições:");
    ImGui::SameLine();
    if (ImGui::Button("Original")) preset(0);
    ImGui::SameLine();
    if (ImGui::Button("Equilibrado")) preset(1);
    ImGui::SameLine();
    if (ImGui::Button("Alto")) preset(2);

    section("Tela");
    label("Renderizador");
    combo_int("##ren", &s_renderer, {"OpenGL", "Vulkan", "Software"}, &d_renderer);
    help("OpenGL é o padrão e o mais testado com Koudelka. Vulkan costuma ter menos atraso; Software é o modo de referência, lento.");
    label("Modo de exibição");
    combo_int("##fs", &s_fullscreen, {"Janela", "Tela cheia (sem borda)", "Tela cheia exclusiva"}, &d_fullscreen);
    label("Tamanho da janela");
    combo_int("##w", &s_width, {"960 x 720", "1280 x 960", "1600 x 1200", "1920 x 1440", "2560 x 1920", "2880 x 2160"}, &d_width);
    label("Sincronia vertical");
    combo_int("##vs", &s_vsync, {"Desligada", "Ligada", "VRR (G-Sync / FreeSync)"}, &d_vsync);

    section("Imagem");
    label("Resolução interna");
    combo_choice("##ires", C_ires);
    help("Renderiza os modelos 3D em resolução maior. Os cenários de Koudelka são pré-renderizados e continuam em 320x240.");
    label("Correção de geometria (PGXP)");
    combo_choice("##geom", C_geom);
    help("Tira o tremido dos polígonos 3D.");
    label("Perspectiva das texturas");
    combo_choice("##persp", C_persp);
    help("Corrige as texturas que entortam no chão e nas paredes 3D.");
    label("Suavização da imagem");
    combo_choice("##sm", C_smooth);
    label("Filtro de texturas");
    combo_choice("##tf", C_texf);
    label("Filtro dos vídeos (FMV)");
    combo_choice("##fmv", C_fmv);
    label("Dithering");
    combo_choice("##dith", C_dither);
    help("O PS1 usa um padrão de pontos para simular mais cores. Fino deixa o padrão menos visível em resoluções altas.");
    label("Filtro CRT");
    combo_choice("##crt", C_crt);
    help("Simula uma TV de tubo.");
    label("Scanlines");
    combo_choice("##scan", C_scan);
    ImGui::Spacing();
    ImGui::TextColored(MUTED, "Widescreen não é oferecido: os cenários pré-renderizados só existem em 4:3.");
}

static void page_sound() {
    heading("Som", "Volume e qualidade do áudio.");
    section("Saída");
    label("Volume geral");
    if (ImGui::SliderInt("##vol", &s_volume, 0, 100, "%d%%")) d_volume = true;
    label("Áudio aprimorado");
    combo_choice("##hq", C_audio);
    help("Interpolação de alta qualidade do SPU (o chip de som do PS1). Deixa a música e as vozes mais limpas.");
    ImGui::Spacing();
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(MUTED, "As opções de som do próprio jogo (estéreo/mono, volume de música e efeitos) continuam no "
                              "menu Config dentro do jogo e ficam gravadas no memory card.");
    ImGui::PopTextWrapPos();
}

static const char* k_inputs[][2] = {
    {"up", "Cima"}, {"down", "Baixo"}, {"left", "Esquerda"}, {"right", "Direita"},
    {"cross", "X (confirmar)"}, {"circle", "Círculo"}, {"square", "Quadrado"}, {"triangle", "Triângulo"},
    {"l1", "L1"}, {"r1", "R1"}, {"l2", "L2"}, {"r2", "R2"}, {"l3", "L3"}, {"r3", "R3"},
    {"start", "Start"}, {"select", "Select"}};

static void restore_file(const char* name, TextDoc& doc) {
    fs::path b = P(name);
    b += ".orig";
    if (doc.load(b)) status(std::string(name) + " voltou ao padrão (salve para gravar).");
}

static void page_controls() {
    heading("Controles", "Clique num botão e aperte a tecla ou o botão do controle. Esc cancela.");
    ImGui::TextColored(MUTED, "Controles conectados: %d", (int)g_pads.size());
    for (auto* p : g_pads) { ImGui::SameLine(); ImGui::TextColored(OKC, "%s", SDL_GetGamepadName(p)); }
    ImGui::Spacing();
    if (ImGui::BeginTable("ctl", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Botão do PS1", ImGuiTableColumnFlags_WidthFixed, 170);
        ImGui::TableSetupColumn("Teclado", ImGuiTableColumnFlags_WidthFixed, 230);
        ImGui::TableSetupColumn("Controle");
        ImGui::TableHeadersRow();
        for (auto& in : k_inputs) {
            ImGui::TableNextRow();
            ImGui::PushID(in[0]);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(in[1]);
            ImGui::TableNextColumn();
            bool waiting = g_cap == CAP_KEY && g_cap_key == in[0];
            std::string k = waiting ? "aperte uma tecla..." : g_keys.get("player1", in[0]);
            if (k.empty()) k = "-";
            if (ImGui::Button((k + "##k").c_str(), ImVec2(210, 0))) { g_cap = CAP_KEY; g_cap_key = in[0]; }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) g_keys.set("player1", in[0], "None");
            ImGui::TableNextColumn();
            waiting = g_cap == CAP_PAD && g_cap_key == in[0];
            std::string p = waiting ? "aperte no controle..." : g_pad.get("mapping", in[0]);
            if (p.empty()) p = "-";
            if (ImGui::Button((p + "##p").c_str(), ImVec2(210, 0))) { g_cap = CAP_PAD; g_cap_key = in[0]; }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::TextColored(MUTED, "Botão direito sobre uma tecla deixa a entrada sem tecla.");
    section("Controle");
    int dz = atoi(g_pad.get("controller", "deadzone").c_str());
    int pct = (int)(dz * 100.0 / 32767 + 0.5);
    label("Zona morta do analógico");
    if (ImGui::SliderInt("##dz", &pct, 0, 50, "%d%%")) g_pad.set("controller", "deadzone", std::to_string(pct * 32767 / 100));
    if (ImGui::Button("Restaurar teclado padrão")) restore_file("keybinds.ini", g_keys);
    ImGui::SameLine();
    if (ImGui::Button("Restaurar controle padrão")) restore_file("input.ini", g_pad);
}

static bool valid_code(const std::string& codes) {
    size_t a = 0;
    while (a < codes.size()) {
        size_t b = codes.find('\n', a);
        if (b == std::string::npos) b = codes.size();
        std::string l = trim(codes.substr(a, b - a));
        a = b + 1;
        if (l.empty()) continue;
        std::string h;
        for (char c : l) if (!isspace((unsigned char)c)) h += c;
        if (h.size() != 12) return false;
        for (char c : h) if (!isxdigit((unsigned char)c)) return false;
    }
    return true;
}

static int InputTextStd(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* s = (std::string*)d->UserData;
        s->resize(d->BufTextLen);
        d->Buf = s->data();
    }
    return 0;
}
static bool input_str(const char* id, std::string& s, bool multiline, ImVec2 size = ImVec2(0, 0)) {
    ImGuiInputTextFlags f = ImGuiInputTextFlags_CallbackResize;
    if (multiline) return ImGui::InputTextMultiline(id, s.data(), s.capacity() + 1, size, f, InputTextStd, &s);
    return ImGui::InputText(id, s.data(), s.capacity() + 1, f, InputTextStd, &s);
}

static void page_cheats() {
    heading("Cheats", "Códigos GameShark / Action Replay do PS1 (versão americana, SLUS-01051).");
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.30f, 0.18f, 0.04f, 0.55f));
    ImGui::BeginChild("aviso", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Os códigos ficam guardados em cheats.txt, mas esta versão do jogo ainda não os aplica. "
                           "Aplicar exige um mod de memória para o Koudelka, que é o próximo passo do projeto.");
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    int remove = -1;
    for (int i = 0; i < (int)g_cheats.size(); ++i) {
        auto& c = g_cheats[i];
        ImGui::PushID(i);
        ImGui::BeginChild("c", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::Checkbox("##on", &c.on);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(360);
        input_str("##name", c.name, false);
        ImGui::SameLine();
        if (!valid_code(c.codes)) ImGui::TextColored(BADC, "formato inválido");
        else ImGui::TextColored(MUTED, "ok");
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 60);
        if (ImGui::Button("Remover")) remove = i;
        input_str("##codes", c.codes, true, ImVec2(-1, 70));
        ImGui::EndChild();
        ImGui::PopID();
    }
    if (remove >= 0) g_cheats.erase(g_cheats.begin() + remove);
    if (ImGui::Button("+ Novo código")) g_cheats.push_back({"Novo código", "", false});
    ImGui::SameLine();
    if (ImGui::Button("Abrir cheats.txt")) { save_cheats(); ShellExecuteW(nullptr, L"open", P("cheats.txt").wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
}

static void page_mods() {
    heading("Mods", "Pacotes de mods do psxrecomp. Para instalar um, coloque a pasta dele em mods/installed.");
    if (ImGui::Button("Abrir pasta de mods")) open_folder(P("mods/installed"));
    ImGui::SameLine();
    if (ImGui::Button("Procurar de novo")) g_packages = scan_mods(P("mods"));
    ImGui::Spacing();
    if (g_packages.empty()) ImGui::TextColored(MUTED, "Nenhum mod encontrado.");
    for (size_t i = 0; i < g_packages.size(); ++i) {
        auto& p = g_packages[i];
        ImGui::PushID((int)i);
        ImGui::BeginChild("m", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::PushFont(F_bold);
        ImGui::TextColored(GOLD, "%s", p.name.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextColored(MUTED, "v%s  %s  %s", p.version.c_str(), p.author.empty() ? "" : ("por " + p.author).c_str(),
                           p.installed ? "(instalado)" : "(incluso)");
        if (!p.description.empty()) {
            ImGui::PushTextWrapPos(0);
            ImGui::TextUnformatted(p.description.c_str());
            ImGui::PopTextWrapPos();
        }
        for (auto& f : p.features) {
            bool found = false;
            bool on = g_mods.get_enabled(p.id, f.id, &found);
            if (!found) on = f.default_enabled;
            if (ImGui::Checkbox((f.name.empty() ? f.id : f.name).c_str(), &on)) g_mods.set_enabled(p.id, f.id, on);
            if (!f.description.empty() && ImGui::IsItemHovered()) {
                ImGui::BeginTooltip();
                ImGui::PushTextWrapPos(420);
                ImGui::TextUnformatted(f.description.c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
        }
        ImGui::EndChild();
        ImGui::PopID();
    }
}



static void about_row(const char* name, const fs::path& p) {
    ImGui::PushID(name);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(MUTED, "%s", name);
    ImGui::SameLine(170);
    ImGui::TextUnformatted(p.u8string().c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Abrir")) {
        if (fs::is_directory(p) || !p.has_extension()) open_folder(p);
        else ShellExecuteW(nullptr, L"open", p.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::PopID();
}

static void page_about() {
    heading("Sobre", "Este port e onde ficam seus arquivos e configurações.");
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.22f, 0.12f, 0.03f, 0.70f));
    ImGui::PushStyleColor(ImGuiCol_Border, GOLD_DIM);
    ImGui::BeginChild("apoio", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Koudelka PC é um projeto livre e de código aberto, feito para a comunidade. Eu o desenvolvo "
                           "e mantenho no meu tempo livre. Se você gosta do projeto e quer apoiar o desenvolvimento, "
                           "deixe uma estrela no GitHub, relate os bugs que encontrar ou contribua com código.");
    ImGui::PopTextWrapPos();
    ImGui::TextColored(GOLD, "Adso");
    ImGui::Spacing();
    if (big_button("Projeto no GitHub", ImVec2(230, 40), false))
        ShellExecuteW(nullptr, L"open", L"https://github.com/Cho1409/Koudelka", nullptr, nullptr, SW_SHOWNORMAL);
    ImGui::SameLine();
    if (big_button("Relatar um bug", ImVec2(190, 40), false))
        ShellExecuteW(nullptr, L"open", L"https://github.com/Cho1409/Koudelka/issues", nullptr, nullptr, SW_SHOWNORMAL);
    ImGui::EndChild();
    ImGui::PopStyleColor(2);

    section("O projeto");
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Recompilação estática de Koudelka (PlayStation, 1999) para PC. O código do jogo é "
                           "traduzido para C e compilado no seu próprio PC, a partir do seu disco: este launcher não "
                           "traz nenhum dado do jogo. Projeto de fã, sem fins lucrativos e sem ligação com a SNK, a "
                           "Sacnoth ou a Sony. Koudelka é marca dos seus respectivos donos.");
    ImGui::PopTextWrapPos();

    section("Versões");
    ImGui::TextColored(MUTED, "Launcher");
    ImGui::SameLine(170);
    ImGui::TextUnformatted(KL_VERSION);
    ImGui::TextColored(MUTED, "Jogo");
    ImGui::SameLine(170);
    if (fs::exists(game_exe())) {
        std::error_code ec;
        auto t = fs::last_write_time(game_exe(), ec);
        auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            t - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
        time_t tt = std::chrono::system_clock::to_time_t(sys);
        char b[64];
        strftime(b, sizeof b, "compilado em %d/%m/%Y %H:%M", localtime(&tt));
        ImGui::Text("%s, %s", game_exe().filename().u8string().c_str(), b);
    } else {
        ImGui::TextColored(BADC, "ainda não instalado");
    }

    section("Pastas e arquivos");
    about_row("Pasta do jogo", g_dir);
    about_row("Saves", P("saves"));
    about_row("Discos", P("disc"));
    about_row("Mods", P("mods"));
    about_row("Configurações", P("settings.toml"));

    section("Créditos");
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Feito com psxrecomp e recomp-ui (RetroPortingToolkit), Dear ImGui, SDL3, libchdr e "
                           "OpenBIOS. Inspirado em Dino Crisis Modern Edition, Parasite Eve PC e Dragon's Crown Pro PC. "
                           "Fundos originais feitos para o launcher. Licenças de terceiros na pasta setup/source.");
    ImGui::PopTextWrapPos();
}

// ---------------------------------------------------------------- instalação
static std::array<std::string, 4> g_inst_discs;
static bool g_inst_cleanup = true;
static bool g_inst_show_form = true;

static std::string pick_disc(const char* title) {
    const char* pats[] = {"*.cue", "*.chd", "*.bin"};
    const char* r = tinyfd_openFileDialog(title, "", 3, pats, "Imagem de disco (.cue, .chd, .bin)", 0);
    return r ? std::string(r) : std::string();
}

static std::string mmss(double s) {
    char b[16];
    snprintf(b, sizeof b, "%d:%02d", (int)s / 60, (int)s % 60);
    return b;
}

static void page_install() {
    heading("Instalação", "O Koudelka PC não traz o jogo. Ele é recompilado aqui, no seu PC, a partir do seu disco.");
    InstallStatus st = install_status();
    if (st.finished && st.ok) {
        g_need_install = false;
        load_all();
        g_page = PG_HOME;
        status("Instalação concluída. Bom jogo!");
        return;
    }
    if (!install_available(g_dir)) {
        ImGui::TextColored(BADC, "Esta pasta não tem os arquivos de instalação (pasta setup).");
        return;
    }
    if (st.running) {
        static const char* steps[] = {"Preparar os discos", "Recompilar o jogo", "Montar a pasta do jogo"};
        for (int i = 0; i < 3; ++i) {
            ImVec4 c = i < st.step ? OKC : i == st.step ? GOLD : MUTED;
            ImGui::TextColored(c, "%s  %s", i < st.step ? "[feito]" : i == st.step ? "[agora]" : "[     ]", steps[i]);
        }
        ImGui::Spacing();
        ImGui::ProgressBar(st.progress, ImVec2(-1, 0));
        ImGui::TextUnformatted(st.detail.c_str());
        ImGui::TextColored(MUTED, "Tempo: %s. A recompilação leva de 5 a 15 minutos; pode deixar rodando.",
                           mmss(GetTickCount64() / 1000.0 - st.started).c_str());
        ImGui::PushFont(F_small);
        ImGui::BeginChild("log", ImVec2(0, 210), ImGuiChildFlags_Borders);
        size_t from = st.tail.size() > 40 ? st.tail.size() - 40 : 0;
        for (size_t i = from; i < st.tail.size(); ++i) ImGui::TextColored(MUTED, "%s", st.tail[i].c_str());
        ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
        ImGui::PopFont();
        if (ImGui::Button("Cancelar")) install_cancel();
        return;
    }
    if (st.finished && !st.ok) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.35f, 0.05f, 0.04f, 0.6f));
        ImGui::BeginChild("erro", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(st.error.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("Abrir o log"))
            ShellExecuteW(nullptr, L"open", P("setup/install.log").wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted("Escolha a imagem do disco 1 do seu Koudelka (versão americana, SLUS-01051) em .cue, .chd "
                           "ou .bin. Os discos 2 a 4 são achados sozinhos se estiverem na mesma pasta; se não, "
                           "escolha cada um aqui. O launcher copia os discos para a pasta disc, traduz o código do "
                           "jogo para C e compila tudo com o compilador que veio junto. Nada é baixado da internet.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    for (int i = 0; i < 4; ++i) {
        ImGui::PushID(i);
        char lbl[32];
        snprintf(lbl, sizeof lbl, i ? "Disco %d" : "Disco %d (obrigatório)", i + 1);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(lbl);
        ImGui::SameLine(200);
        std::string shown = g_inst_discs[i].empty() ? "(nenhum)" : fs::u8path(g_inst_discs[i]).filename().u8string();
        ImGui::SetNextItemWidth(380);
        ImGui::BeginDisabled();
        ImGui::InputText("##p", shown.data(), shown.size() + 1, ImGuiInputTextFlags_ReadOnly);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Procurar...")) {
            std::string r = pick_disc(lbl);
            if (!r.empty()) {
                if (i == 0) {
                    auto g = install_guess_discs(r);
                    for (int k = 1; k < 4; ++k) if (g_inst_discs[k].empty()) g_inst_discs[k] = g[k];
                }
                g_inst_discs[i] = r;
            }
        }
        if (i && !g_inst_discs[i].empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Tirar")) g_inst_discs[i].clear();
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    ImGui::Checkbox("Apagar os arquivos temporários da compilação no fim (libera espaço)", &g_inst_cleanup);
    ImGui::Spacing();
    ImGui::BeginDisabled(g_inst_discs[0].empty());
    if (big_button("Instalar", ImVec2(240, 56), true)) install_start(g_dir, g_inst_discs, g_inst_cleanup);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(MUTED, "Precisa de uns 4 GB livres durante a instalação.");
}

// ---------------------------------------------------------------- moldura
static Tex g_tex_bg[PG_COUNT], g_tex_emblem;

static void draw_background(const Tex& t, ImVec2 size) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(8, 5, 4, 255));
    if (t.id) {
        // Preenche a janela mantendo a proporção (corta o excesso), puxado para a direita.
        float s = std::max(size.x / t.w, size.y / t.h);
        float w = t.w * s, h = t.h * s;
        ImVec2 a(size.x - w, (size.y - h) * 0.5f);
        dl->AddImage((ImTextureID)(intptr_t)t.id, a, ImVec2(a.x + w, a.y + h));
    }
    // Escurece da esquerda para a direita e embaixo, para o texto ficar legível.
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x * 0.75f, size.y),
                                IM_COL32(0, 0, 0, 235), IM_COL32(0, 0, 0, 60), IM_COL32(0, 0, 0, 60), IM_COL32(0, 0, 0, 235));
    dl->AddRectFilledMultiColor(ImVec2(0, size.y - 160), size, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                IM_COL32(0, 0, 0, 220), IM_COL32(0, 0, 0, 220));
}

static void draw_frame(ImVec2 size) {
    const float side = 250, foot = 74;
    // Barra lateral
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(side, size.y));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.01f, 0.01f, 0.82f));
    ImGui::Begin("side", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddLine(ImVec2(side - 1, 0), ImVec2(side - 1, size.y), U(GOLD_DIM, 0.6f));
    ImGui::Dummy(ImVec2(0, 6));
    if (g_tex_emblem.id) {
        ImGui::SetCursorPosX((side - 96) * 0.5f);
        ImGui::Image((ImTextureID)(intptr_t)g_tex_emblem.id, ImVec2(96, 96));
    }
    ImGui::PushFont(F_title);
    float tw = ImGui::CalcTextSize("Koudelka").x;
    ImGui::SetCursorPosX((side - tw) * 0.5f);
    ImGui::TextColored(GOLD, "Koudelka");
    ImGui::PopFont();
    ImGui::PushFont(F_small);
    const char* sub = "PC  ·  v" KL_VERSION;
    ImGui::SetCursorPosX((side - ImGui::CalcTextSize(sub).x) * 0.5f);
    ImGui::TextColored(MUTED, "%s", sub);
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 4));
    ornament(side - 36);
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::PushFont(F_side);
    for (int i = 0; i < PG_COUNT; ++i) {
        if (i == PG_INSTALL && !g_need_install) continue;
        bool sel = g_page == i;
        ImGui::BeginDisabled(g_need_install && i != PG_INSTALL && i != PG_ABOUT);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushStyleColor(ImGuiCol_Text, sel ? GOLD : PARCH);
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.35f, 0.06f, 0.05f, 0.75f));
        if (ImGui::Selectable(k_pages[i], sel, 0, ImVec2(side - 36, 34))) { g_page = i; g_cap = CAP_NONE; }
        ImGui::PopStyleColor(2);
        if (sel) dl->AddRectFilled(ImVec2(p.x - 18, p.y), ImVec2(p.x - 14, p.y + 34), U(GOLD));
        ImGui::EndDisabled();
    }
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleColor();

    // Conteúdo
    ImGui::SetNextWindowPos(ImVec2(side, 0));
    ImGui::SetNextWindowSize(ImVec2(size.x - side, size.y - foot));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(40, 28));
    ImGui::Begin("content", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
    ImGui::PushFont(F_body);
    ImGui::PushItemWidth(280);
    bool panel = g_page != PG_HOME;
    if (panel) ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.02f, 0.01f, 0.01f, 0.72f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26, 20));
    ImGui::BeginChild("scroll", ImVec2(std::min(ImGui::GetContentRegionAvail().x, 860.0f), 0),
                      panel ? (ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding) : 0,
                      panel ? 0 : ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    if (panel) ImGui::PopStyleColor();
    switch (g_page) {
        case PG_HOME: page_home(); break;
        case PG_DISCS: page_discs(); break;
        case PG_SAVES: page_saves(); break;
        case PG_VIDEO: page_video(); break;
        case PG_SOUND: page_sound(); break;
        case PG_CONTROLS: page_controls(); break;
        case PG_CHEATS: page_cheats(); break;
        case PG_MODS: page_mods(); break;
        case PG_ABOUT: page_about(); break;
        case PG_INSTALL: page_install(); break;
    }
    ImGui::EndChild();
    ImGui::PopItemWidth();
    ImGui::PopFont();
    ImGui::End();

    // Rodapé
    ImGui::SetNextWindowPos(ImVec2(side, size.y - foot));
    ImGui::SetNextWindowSize(ImVec2(size.x - side, foot));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.01f, 0.01f, 0.88f));
    ImGui::Begin("foot", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(side, size.y - foot), ImVec2(size.x, size.y - foot), U(GOLD_DIM, 0.6f));
    ImGui::PushFont(F_body);
    ImGui::SetCursorPosY(24);
    if (ImGui::GetTime() < g_status_until) ImGui::TextColored(GOLD, "%s", g_status.c_str());
    else ImGui::TextColored(MUTED, "Koudelka PC %s", g_need_install ? "· instalação" : "");
    const float right = size.x - side, gap = 28, w_quit = 110, w_save = 130, w_play = 200;
    float x = right - 24 - w_play - gap - w_save - gap - w_quit;
    ImGui::SameLine(x);
    ImGui::SetCursorPosY(17);
    if (big_button("Sair", ImVec2(w_quit, 40), false)) { SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q); }
    ImGui::SameLine(x + w_quit + gap);
    ImGui::SetCursorPosY(17);
    ImGui::BeginDisabled(g_need_install);
    if (big_button("Salvar", ImVec2(w_save, 40), false)) status(save_all() ? "Configurações salvas." : "Falha ao salvar.");
    ImGui::SameLine(x + w_quit + gap + w_save + gap);
    ImGui::SetCursorPosY(11);
    if (big_button("Jogar", ImVec2(w_play, 52), true)) launch(g_win);
    ImGui::EndDisabled();
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleColor();
}

// ---------------------------------------------------------------- main
// --shots <pasta>: desenha cada página fora da tela e salva PNGs (teste sem abrir janela).
typedef void (APIENTRY* PFN_GenFB)(GLsizei, GLuint*);
typedef void (APIENTRY* PFN_BindFB)(GLenum, GLuint);
typedef void (APIENTRY* PFN_FBTex)(GLenum, GLenum, GLenum, GLuint, GLint);
static void render_shots(const char* dir, ImGuiIO& io) {
    auto genfb = (PFN_GenFB)SDL_GL_GetProcAddress("glGenFramebuffers");
    auto bindfb = (PFN_BindFB)SDL_GL_GetProcAddress("glBindFramebuffer");
    auto fbtex = (PFN_FBTex)SDL_GL_GetProcAddress("glFramebufferTexture2D");
    const int W = 1280, H = 780;
    GLuint tex, fb;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    genfb(1, &fb);
    bindfb(0x8D40 /*GL_FRAMEBUFFER*/, fb);
    fbtex(0x8D40, 0x8CE0 /*COLOR_ATTACHMENT0*/, GL_TEXTURE_2D, tex, 0);
    std::vector<unsigned char> px(W * H * 4), row(W * 4);
    for (int page = 0; page < PG_COUNT; ++page) {
        if (page == PG_INSTALL && !g_need_install) continue;
        if (g_need_install && page != PG_INSTALL && page != PG_ABOUT) continue;
        g_page = page;
        for (int f = 0; f < 4; ++f) {
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            io.DisplaySize = ImVec2((float)W, (float)H);
            io.DisplayFramebufferScale = ImVec2(1, 1);
            ImGui::NewFrame();
            draw_background(g_tex_bg[g_page], io.DisplaySize);
            draw_frame(io.DisplaySize);
            ImGui::Render();
            glViewport(0, 0, W, H);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        }
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (int y = 0; y < H / 2; ++y) {  // vira na vertical
            memcpy(row.data(), &px[y * W * 4], W * 4);
            memcpy(&px[y * W * 4], &px[(H - 1 - y) * W * 4], W * 4);
            memcpy(&px[(H - 1 - y) * W * 4], row.data(), W * 4);
        }
        std::string out = std::string(dir) + "/page_" + std::to_string(page) + "_" + k_bg[page] + ".png";
        stbi_write_png(out.c_str(), W, H, 4, px.data(), W * 4);
    }
    bindfb(0x8D40, 0);
}

int main(int argc, char** argv) {
    const char* shots = nullptr;
    for (int i = 1; i + 1 < argc; ++i) if (!strcmp(argv[i], "--shots")) shots = argv[i + 1];
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    g_dir = fs::path(buf).parent_path();

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    const float scale = 1.0f;
    g_win = SDL_CreateWindow("Koudelka PC", 1280, 780, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    if (!g_win) return 1;
    SDL_SetWindowMinimumSize(g_win, 1024, 640);
    SDL_GLContext gl = SDL_GL_CreateContext(g_win);
    SDL_GL_MakeCurrent(g_win, gl);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    const char* serif[] = {"C:/Windows/Fonts/georgia.ttf", "assets/fonts/LatoLatin-Regular.ttf"};
    const char* serif_b[] = {"C:/Windows/Fonts/georgiab.ttf", "assets/fonts/LatoLatin-Bold.ttf"};
    const char* goth[] = {"C:/Windows/Fonts/OLDENGL.TTF", "C:/Windows/Fonts/georgiab.ttf", "assets/fonts/LatoLatin-Bold.ttf"};
    F_body = add_font(io, {serif[0], serif[1]}, 18 * scale);
    F_bold = add_font(io, {serif_b[0], serif_b[1]}, 19 * scale);
    F_small = add_font(io, {serif[0], serif[1]}, 15 * scale);
    F_side = add_font(io, {serif[0], serif[1]}, 21 * scale);
    F_title = add_font(io, {goth[0], goth[1], goth[2]}, 40 * scale);
    F_huge = add_font(io, {goth[0], goth[1], goth[2]}, 104 * scale);
    io.FontDefault = F_body;
    apply_style();

    ImGui_ImplSDL3_InitForOpenGL(g_win, gl);
    ImGui_ImplOpenGL3_Init("#version 130");

    for (int i = 0; i < PG_COUNT; ++i) {
        g_tex_bg[i] = load_tex(P((std::string("assets/launcher/bg_") + k_bg[i] + ".jpg").c_str()));
        if (!g_tex_bg[i].id) g_tex_bg[i] = load_tex(P((std::string("assets/launcher/bg_") + k_bg[i] + ".png").c_str()));
        if (!g_tex_bg[i].id && i) g_tex_bg[i] = g_tex_bg[0];
    }
    g_tex_emblem = load_tex(P("assets/launcher/emblem.png"));

    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--install")) {  // sem janela: --install <disco1> [disco2 disco3 disco4]
            std::array<std::string, 4> d;
            for (int k = 0; k < 4 && i + 1 + k < argc; ++k) d[k] = argv[i + 1 + k];
            return install_headless(g_dir, d);
        }
    load_all();
    g_need_install = !fs::exists(game_exe()) && install_available(g_dir);
    if (g_need_install) g_page = PG_INSTALL;
    if (shots) { render_shots(shots, io); return 0; }
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--selftest")) {  // grava um conjunto fixo de opções (teste de integração)
            C_ires.sel = 2; C_geom.sel = 1; C_audio.sel = 1; C_texf.sel = 1;
            for (auto* o : {&C_ires, &C_geom, &C_audio, &C_texf}) o->changed = true;
            s_volume = 80; d_volume = true;
            return save_all() ? 0 : 2;
        }
    SDL_ShowWindow(g_win);

    bool quit = false;
    while (!quit) {
        if (g_running) {
            if (WaitForSingleObject(g_proc.hProcess, 0) == WAIT_OBJECT_0) {
                CloseHandle(g_proc.hProcess);
                CloseHandle(g_proc.hThread);
                g_running = false;
                scan_cards();
                SDL_ShowWindow(g_win);
            } else {
                SDL_Event e;
                while (SDL_PollEvent(&e)) if (e.type == SDL_EVENT_QUIT) quit = true;
                SDL_Delay(200);
                continue;
            }
        }
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (g_cap != CAP_NONE &&
                (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION)) {
                handle_capture(e);
                continue;
            }
            ImGui_ImplSDL3_ProcessEvent(&e);
            if (e.type == SDL_EVENT_QUIT) quit = true;
            if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && e.window.windowID == SDL_GetWindowID(g_win)) quit = true;
            if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
                if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) g_pads.push_back(p);
            }
            if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
                for (size_t i = 0; i < g_pads.size(); ++i)
                    if (SDL_GetGamepadID(g_pads[i]) == e.gdevice.which) { SDL_CloseGamepad(g_pads[i]); g_pads.erase(g_pads.begin() + i); break; }
            }
        }
        if (SDL_GetWindowFlags(g_win) & SDL_WINDOW_MINIMIZED) { SDL_Delay(50); continue; }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        ImVec2 size = io.DisplaySize;
        draw_background(g_tex_bg[g_page], size);
        draw_frame(size);
        ImGui::Render();
        glViewport(0, 0, (int)(io.DisplaySize.x * io.DisplayFramebufferScale.x), (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y));
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(g_win);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    return 0;
}
