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
#include <cstdlib>
#include <fstream>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <algorithm>
#include <functional>
#include <array>
#include <chrono>
#include "store.hpp"
#include "default_cheats.h"
#include "install.hpp"
#include "proc.hpp"
#include "hdpacks.hpp"
#include "discscan.hpp"
#include "lang.hpp"
#include "tinyfiledialogs.h"
#include <rl_achievements.h>
#include <rl_retroachievements.h>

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

// Fontes: a principal (serifada ou gótica) e, mescladas, uma serifada com cirílico
// e uma fonte CJK do Windows. Só entram os glifos do texto do idioma atual, então
// o atlas continua pequeno mesmo em japonês e chinês.
static ImVector<ImWchar> g_ranges;
static bool g_fonts_dirty = false;
// Coluna dos controles nas páginas de ajustes: 250 px, ou mais se um rótulo
// traduzido for mais largo (volta a 250 quando o idioma muda).
static float g_label_col = 250;

static fs::path find_font(std::initializer_list<const char*> files) {
    for (const char* f : files) {
        fs::path p = fs::u8path(f);
        if (p.is_relative()) p = g_dir / p;
        if (fs::exists(p)) return p;
    }
    return {};
}

static void build_ranges(ImGuiIO& io) {
    ImFontGlyphRangesBuilder b;
    static const ImWchar base[] = {0x0020, 0x00FF, 0x2013, 0x2026, 0x2190, 0x2193, 0x25C6, 0x25C6, 0x25A1, 0x25CB,
                                   0x3000, 0x3003, 0xFF01, 0xFF5E, 0};
    b.AddRanges(base);
    b.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    for (const std::string& t : lang_all_text(lang_get())) b.AddText(t.c_str());
    for (int l = 0; l < LANG_COUNT; ++l) b.AddText(lang_name(l));
    g_ranges.clear();
    b.BuildRanges(&g_ranges);
}

static ImFont* add_font(ImGuiIO& io, std::initializer_list<const char*> files, float size, bool bold = false) {
    fs::path main = find_font(files);
    ImFont* f = main.empty() ? io.Fonts->AddFontDefault()
                             : io.Fonts->AddFontFromFileTTF(main.string().c_str(), size, nullptr, g_ranges.Data);
    ImFontConfig merge;
    merge.MergeMode = true;
    fs::path cyr = find_font({bold ? "C:/Windows/Fonts/georgiab.ttf" : "C:/Windows/Fonts/georgia.ttf",
                              "C:/Windows/Fonts/times.ttf", "C:/Windows/Fonts/arial.ttf"});
    if (!cyr.empty() && cyr != main) io.Fonts->AddFontFromFileTTF(cyr.string().c_str(), size, &merge, g_ranges.Data);
    fs::path cjk = lang_get() == LANG_JA
        ? find_font({"C:/Windows/Fonts/YuGothM.ttc", "C:/Windows/Fonts/meiryo.ttc", "C:/Windows/Fonts/msgothic.ttc", "C:/Windows/Fonts/msyh.ttc"})
        : find_font({"C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/simsun.ttc", "C:/Windows/Fonts/YuGothM.ttc", "C:/Windows/Fonts/meiryo.ttc"});
    if (!cjk.empty()) io.Fonts->AddFontFromFileTTF(cjk.string().c_str(), size, &merge, g_ranges.Data);
    return f;
}

static void build_fonts(ImGuiIO& io) {
    io.Fonts->Clear();
    build_ranges(io);
    g_label_col = 250;
    const float scale = 1.0f;
    const char* serif[] = {"C:/Windows/Fonts/georgia.ttf", "assets/fonts/LatoLatin-Regular.ttf"};
    const char* serif_b[] = {"C:/Windows/Fonts/georgiab.ttf", "assets/fonts/LatoLatin-Bold.ttf"};
    const char* goth[] = {"C:/Windows/Fonts/OLDENGL.TTF", "C:/Windows/Fonts/georgiab.ttf", "assets/fonts/LatoLatin-Bold.ttf"};
    F_body = add_font(io, {serif[0], serif[1]}, 18 * scale);
    F_bold = add_font(io, {serif_b[0], serif_b[1]}, 19 * scale, true);
    F_small = add_font(io, {serif[0], serif[1]}, 15 * scale);
    F_side = add_font(io, {serif[0], serif[1]}, 21 * scale);
    F_title = add_font(io, {goth[0], goth[1], goth[2]}, 40 * scale, true);
    F_huge = add_font(io, {goth[0], goth[1], goth[2]}, 104 * scale, true);
    io.FontDefault = F_body;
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

static void para(const char* text, ImVec4 col = ImVec4(0, 0, 0, 0), float width = 0);

static void heading(const char* title, const char* subtitle) {
    ImGui::PushFont(F_title);
    ImGui::TextColored(GOLD, "%s", T(title));
    ImGui::PopFont();
    if (subtitle) para(T(subtitle), MUTED, 0);  // quebra a linha: traduções podem ser mais longas
    ornament(ImGui::GetContentRegionAvail().x);
}

static void section(const char* name) {
    ImGui::Spacing();
    ImGui::PushFont(F_bold);
    ImGui::TextColored(GOLD, "%s", T(name));
    ImGui::PopFont();
}

static bool big_button(const char* label, ImVec2 size, bool primary) {
    ImGui::PushFont(primary ? F_title : F_bold);
    ImGui::PushStyleColor(ImGuiCol_Button, primary ? ImVec4(0.40f, 0.05f, 0.05f, 0.95f) : ImVec4(0.12f, 0.07f, 0.05f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, primary ? ImVec4(0.58f, 0.09f, 0.07f, 1) : ImVec4(0.30f, 0.09f, 0.06f, 1));
    ImGui::PushStyleColor(ImGuiCol_Text, primary ? ImVec4(1.0f, 0.86f, 0.52f, 1) : PARCH);
    ImGui::PushStyleColor(ImGuiCol_Border, GOLD_DIM);
    // Alarga o botão se a tradução não couber na largura pedida.
    size.x = std::max(size.x, ImGui::CalcTextSize(T(label)).x + 2 * ImGui::GetStyle().FramePadding.x);
    bool r = ImGui::Button((std::string(T(label)) + "###" + label).c_str(), size);
    ImGui::PopStyleColor(4);
    ImGui::PopFont();
    return r;
}

// Texto com quebra de linha que também quebra entre ideogramas (o ImGui só quebra
// em espaços, o que estraga parágrafos em japonês e chinês).
static void para(const char* text, ImVec4 col, float width) {
    if (col.w == 0) col = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    float wrap = width > 0 ? width : ImGui::GetContentRegionAvail().x;
    ImFont* font = ImGui::GetFont();
    float fs = ImGui::GetFontSize();
    auto cjk = [](unsigned c) { return c >= 0x2E80 && c < 0xA000 || c >= 0xF900 && c < 0xFB00 || c >= 0xFF00 && c < 0xFFF0; };
    const char* s = text;
    while (*s) {
        const char *p = s, *brk = nullptr;
        float w = 0;
        while (*p && *p != '\n') {
            unsigned c;
            int n = ImTextCharFromUtf8(&c, p, nullptr);
            float cw = font->CalcTextSizeA(fs, FLT_MAX, 0, p, p + n).x;
            if (w + cw > wrap && p != s) break;
            if (c == ' ' || cjk(c)) brk = c == ' ' ? p + 1 : p;  // pode quebrar antes de um ideograma
            w += cw;
            p += n;
            if (cjk(c)) brk = p;  // ou depois dele
        }
        const char* end = p;
        if (*p && *p != '\n' && brk && brk > s) end = brk;
        const char* line_end = end;
        while (line_end > s && line_end[-1] == ' ') --line_end;
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        ImGui::TextUnformatted(s, line_end);
        ImGui::PopStyleColor();
        s = end;
        if (*s == '\n') ++s;
        while (*s == ' ') ++s;
    }
}

static void help(const char* text) {
    ImGui::SameLine();
    ImGui::TextColored(GOLD_DIM, "(?)");
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        para(T(text), ImVec4(0, 0, 0, 0), 380);
        ImGui::EndTooltip();
    }
}

// Largura de coluna fixa de tabela que cabe o título traduzido.
static float colw(const char* en, float min) { return std::max(min, ImGui::CalcTextSize(T(en)).x + 8); }

// Rótulo à esquerda, controle alinhado numa coluna.
static void label(const char* text) {
    ImGui::AlignTextToFramePadding();
    g_label_col = std::max(g_label_col, ImGui::GetCursorPosX() + ImGui::CalcTextSize(T(text)).x + 16);
    ImGui::TextUnformatted(T(text));
    ImGui::SameLine(g_label_col);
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
    {"Native (320x240)", "2x (640x480)", "3x (960x720)", "4x (1280x960)", "5x (1600x1200)", "6x (1920x1440)", "8x (2560x1920)"}};
static Opt C_geom{"video", "geometry_correction", true, {"false", "true"}, {"Off", "On"}};
static Opt C_persp{"video", "perspective_texturing", true, {"false", "true"}, {"Off", "On"}};
static Opt C_smooth{"video", "antialiasing", true, {"false", "true"}, {"Sharp (pixels)", "Smooth (linear)"}};
static Opt C_texf{"video", "texture_filtering", false, {"nearest", "bilinear", "stable", "xbr"},
    {"Pixels (nearest)", "Bilinear", "Stable bilinear (3D only)", "xBR"}};
static Opt C_fmv{"video", "fmv_filter", false, {"nearest", "bilinear", "sharp", "bicubic"},
    {"Pixels (nearest)", "Bilinear", "Sharp", "Bicubic"}};
static Opt C_dither{"video", "dithering", false, {"off", "on", "fine"}, {"Off", "Original", "Fine"}};
static Opt C_crt{"video", "crt_filter", false, {"raw", "crt", "composite", "trinitron"},
    {"Off", "CRT TV", "Composite", "Trinitron"}};
static Opt C_scan{"video", "scanlines", true, {"false", "true"}, {"Off", "On"}};
static Opt C_aa{"video", "antialiasing_mode", false, {"off", "fxaa", "fxaa_hq"}, {"Off", "FXAA", "FXAA (high quality)"}};
static Opt C_lod{"video", "texture_lod", false, {"off", "mipmap"}, {"Off", "On"}};
static Opt C_aniso{"video", "anisotropic_filtering", true, {"1", "2", "4", "8", "16"}, {"Off", "2x", "4x", "8x", "16x"}};
static Opt C_chroma{"video", "fmv_chroma_smoothing", true, {"false", "true"}, {"Off", "On"}};
static Opt C_audio{"audio", "spu_hq", true, {"false", "true"}, {"Off", "On"}};
static Opt C_rewind{"video", "rewind", true, {"false", "true"}, {"Off", "On"}};
static Opt C_rw_depth{"video", "rewind_depth", true, {"50", "100", "150", "200"}, {"50 steps", "100 steps", "150 steps", "200 steps"}};
static Opt C_rw_step{"video", "rewind_interval", true, {"1", "4", "8", "12", "15"},
    {"Every frame", "Every 4 frames", "Every 8 frames", "Every 12 frames", "Every 15 frames"}};
static Opt C_ff_speed{"hotkeys", "fast_forward_speed", true, {"2", "3", "4", "5"}, {"2x", "3x", "4x", "5x"}};
static Opt C_ff_mode{"hotkeys", "fast_forward_mode", false, {"hold", "toggle"}, {"Hold the key", "Press to turn on and off"}};
static Opt* g_opts[] = {&C_ires, &C_geom, &C_persp, &C_smooth, &C_texf, &C_fmv, &C_dither, &C_crt, &C_scan, &C_aa, &C_lod, &C_aniso, &C_chroma, &C_audio,
                        &C_rewind, &C_rw_depth, &C_rw_step, &C_ff_speed, &C_ff_mode};

struct Setting { const char* section; const char* key; bool changed = false; };
static TextDoc g_settings, g_keys, g_pad, g_lini, g_cfg;  // g_cfg: config.ini ([KeyMap], atalhos do jogo)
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
static hd::Status g_hd;
static bool g_hd_movies = true;
static bool g_hd_refresh = true, g_have_bg, g_have_movies;
static bool g_hd_tools[2];
static int g_hd_disc_count;

struct Cheat { std::string name, codes; bool on = false; };
static std::vector<Cheat> g_cheats;
static std::vector<ModPackage> g_packages;
static std::vector<std::string> g_discs;
static std::string g_disc_folder;  // pasta escolhida na página Discos (UTF-8)
static bool d_discs = false;       // g_discs mudou: regravar a lista do game.toml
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

static void save_cheats();

static void load_cheats() {
    g_cheats.clear();
    TextDoc d;
    std::error_code ec;
    const bool seed = !fs::exists(P("cheats.txt"), ec);
    if (seed) {
        /* First run: offer the consolidated list for this version, all off. */
        std::string text = k_default_cheats;
        size_t a = 0;
        while (a < text.size()) {
            size_t b = text.find('\n', a);
            if (b == std::string::npos) b = text.size();
            d.lines.push_back(text.substr(a, b - a));
            a = b + 1;
        }
    } else {
        d.load(P("cheats.txt"));
    }
    for (const auto& raw : d.lines) {
        std::string l = trim(raw);
        if (l.empty() || l[0] == '#') continue;
        if (l.size() > 3 && l[0] == '[' && l[2] == ']') {
            g_cheats.push_back({trim(l.substr(3)), "", l[1] == 'x' || l[1] == 'X'});
        } else if (!g_cheats.empty()) {
            g_cheats.back().codes += (g_cheats.back().codes.empty() ? "" : "\n") + l;
        }
    }
    if (seed) save_cheats();
}

/* Guest addresses a cheat writes (80/30 codes; conditions only read). Two
 * cheats that write the same address fight each other every frame. */
static std::vector<unsigned> cheat_writes(const std::string& codes) {
    std::vector<unsigned> out;
    size_t a = 0;
    while (a < codes.size()) {
        size_t b = codes.find('\n', a);
        if (b == std::string::npos) b = codes.size();
        std::string l = trim(codes.substr(a, b - a));
        a = b + 1;
        if (l.size() < 8) continue;
        unsigned v = 0;
        if (sscanf(l.c_str(), "%8x", &v) != 1) continue;
        const unsigned type = v >> 24, addr = v & 0x1FFFFFu;
        if (type == 0x80) { out.push_back(addr & ~1u); out.push_back((addr & ~1u) + 1); }
        else if (type == 0x30) out.push_back(addr);
    }
    return out;
}

/* Turning cheat i on turns off every other cheat that writes an address it
 * writes. Returns how many were turned off. */
static int cheat_resolve_conflicts(int i) {
    const auto mine = cheat_writes(g_cheats[i].codes);
    int off = 0;
    for (int j = 0; j < (int)g_cheats.size(); ++j) {
        if (j == i || !g_cheats[j].on) continue;
        for (unsigned a : cheat_writes(g_cheats[j].codes))
            if (std::find(mine.begin(), mine.end(), a) != mine.end()) { g_cheats[j].on = false; ++off; break; }
    }
    return off;
}

static void save_cheats() {
    TextDoc d;
    d.lines = {"# Koudelka PC - cheats (PS1 GameShark / Action Replay codes).",
               "# [x] = on, [ ] = off. One code per line: AAAAAAAA VVVV", ""};
    for (const auto& c : g_cheats) {
        d.lines.push_back(std::string(c.on ? "[x] " : "[ ] ") + (c.name.empty() ? "Untitled" : c.name));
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

// Save states do psxrecomp: saves/<bios>/state_<entry>_disc<N>..._slotNN.pst (ou _quick.pst).
struct SaveState { fs::path path; std::string slot; int disc = 0; std::string when; uintmax_t size = 0; };
static std::vector<SaveState> g_states;

static std::string file_time(const fs::path& p) {
    std::error_code ec;
    auto t = fs::last_write_time(p, ec);
    if (ec) return "";
    auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        t - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    time_t tt = std::chrono::system_clock::to_time_t(sys);
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M", localtime(&tt));
    return b;
}

static void scan_states() {
    g_states.clear();
    std::error_code ec;
    if (!fs::is_directory(P("saves"), ec)) return;
    for (auto it = fs::recursive_directory_iterator(P("saves"), ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (it.depth() > 1) { it.disable_recursion_pending(); continue; }
        const fs::path& f = it->path();
        std::string n = f.filename().string();
        if (f.extension() != ".pst" || n.rfind("state_", 0) != 0) continue;
        SaveState st;
        st.path = f;
        size_t d = n.find("_disc");
        if (d != std::string::npos) st.disc = atoi(n.c_str() + d + 5);
        size_t q = n.rfind("_quick.");
        size_t sl = n.rfind("_slot");
        if (q != std::string::npos) st.slot = "quick";
        else if (sl != std::string::npos) st.slot = std::to_string(atoi(n.c_str() + sl + 5));
        else continue;
        st.when = file_time(f);
        st.size = fs::file_size(f, ec);
        g_states.push_back(st);
    }
    std::sort(g_states.begin(), g_states.end(), [](const SaveState& a, const SaveState& b) { return a.when > b.when; });
}

// O jogo grava uma sessão de diagnóstico a cada partida (saves/diagnostics). Guarda as 10 mais recentes.
static void prune_diagnostics() {
    std::error_code ec;
    fs::path dir = P("saves/diagnostics");
    if (!fs::is_directory(dir, ec)) return;
    std::vector<fs::path> s;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_directory() && e.path().filename().string().rfind("session-", 0) == 0) s.push_back(e.path());
    std::sort(s.begin(), s.end());
    while (s.size() > 10) { fs::remove_all(s.front(), ec); s.erase(s.begin()); }
}

// Atalhos do jogo (config.ini [KeyMap], lidos pelo runtime do psxrecomp). Linha ausente = padrão.
struct Hotkey { const char* id; const char* name; const char* def; };
static const Hotkey k_hotkeys[] = {
    {"QuickSave", "Quick save state", "F5"},
    {"QuickLoad", "Quick load state", "Shift+F5"},
    {"SaveStateMenu", "Save state slots", "F7"},
    {"Rewind", "Rewind (hold)", "F8"},
    {"Turbo", "Fast forward (hold)", "Tab"},
    {"TurboToggle", "Fast forward on/off", "F9"},
    {"OpenLauncher", "In-game menu", "Ctrl+L, F10"},
    {"Fullscreen", "Fullscreen", "Alt+Return, Ctrl+F"},
    {"DisplayPerf", "Show FPS", "F"},
    {"Scanlines", "Scanlines on/off", "F6"},
    {"VolumeUp", "Volume up", "Keypad +"},
    {"VolumeDown", "Volume down", "Keypad -"},
};
static std::string hotkey_get(const Hotkey& h, bool* is_default = nullptr) {
    bool found = false;
    std::string v = unquote(g_cfg.get("KeyMap", h.id, &found));
    if (is_default) *is_default = !found;
    if (!found) return h.def;
    if (v.empty() || v == "None" || v == "(unbound)") return "";
    return v;
}
static void hotkey_set(const Hotkey& h, const std::string& v) {
    if (g_cfg.lines.empty()) g_cfg.lines = {"; Koudelka PC - game hotkeys. Written by the launcher; safe to hand-edit.", ""};
    g_cfg.set("KeyMap", h.id, v.empty() ? "None" : v);
}
static std::string hotkey_label(const char* id) {
    for (const auto& h : k_hotkeys)
        if (!strcmp(h.id, id)) { std::string v = hotkey_get(h); return v.empty() ? "-" : v; }
    return "-";
}
// Botão do controle (keybinds.ini [player1]) que já usa esta tecla, ou "".
static std::string key_conflict(const std::string& combo);

// Caminho guardado no game.toml: relativo à pasta do jogo quando o disco está
// dentro dela, senão absoluto; sempre com "/" (a barra invertida é escape em TOML).
static std::string disc_entry(const fs::path& p) {
    std::error_code ec;
    fs::path rel = fs::relative(p, g_dir, ec);
    if (!ec && !rel.empty() && rel.begin()->string() != "..") return rel.generic_u8string();
    return p.generic_u8string();
}

// Versão do jogo compilado (o [game] id do game.toml é o serial do disco 1):
// índice em kRegions, USA se não der para saber. Lida em load_all.
static int g_region = 0;
static int installed_region() { return g_region; }
static void read_installed_region() {
    TextDoc gt;
    gt.load(game_toml());
    int r = region_by_serial(unquote(gt.get("game", "id")));
    g_region = r < 0 ? 0 : r;
}

// Cópia do disco n em disc/, com o nome que o game.toml da versão espera.
static std::string default_disc(int n) {
    char def[96];
    snprintf(def, sizeof def, "disc/Koudelka (%s) (Disc %d).cue", kRegions[installed_region()].name, n);
    return def;
}

// Procura os 4 discos na pasta (pelo serial, qualquer nome) e os usa. Só valem
// discos da versão compilada. Devolve quantos achou; com verbose, mostra o
// resultado na barra de status.
static int use_disc_folder(const std::string& folder_u8, bool verbose) {
    DiscScan s = scan_disc_folder(fs::u8path(folder_u8), installed_region());
    if (s.count > 0) {
        g_disc_folder = fs::u8path(folder_u8).generic_u8string();  // "/": vai entre aspas no launcher.ini
        for (int i = (int)g_discs.size(); i < 4; ++i) {
            std::string def = default_disc(i + 1);
            g_discs.push_back(def);
            d_discs = true;
        }
        for (int i = 0; i < 4; ++i) {
            if (s.found[i].empty()) continue;
            std::string e = disc_entry(s.found[i]);
            if (e != g_discs[i]) { g_discs[i] = e; d_discs = true; }
        }
    }
    if (verbose) {
        std::string m = TF("Found %d of 4 discs in this folder.", s.count);
        if (s.ignored) m += " " + TF("%d other disc image(s) ignored (another game or region).", s.ignored);
        status(m);
    }
    return s.count;
}

static void load_discs() {
    read_installed_region();
    g_discs = read_disc_list(game_toml());
    if (g_discs.empty()) g_discs.push_back(default_disc(1));
    d_discs = false;
    g_disc_folder = unquote(g_lini.get("launcher", "disc_folder"));
    // Discos movidos ou renomeados: procura de novo na pasta escolhida.
    if (!g_disc_folder.empty()) {
        bool missing = false;
        for (const auto& d : g_discs) missing |= !fs::exists(g_dir / fs::u8path(d));
        if (missing && use_disc_folder(g_disc_folder, false) > 0 && d_discs) {
            write_disc_list(game_toml(), g_discs);
            d_discs = false;
        }
    }
}

static void load_all() {
    read_installed_region();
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
    g_cfg = TextDoc();
    g_cfg.load(P("config.ini"));

    g_lini.load(P("launcher.ini"));
    g_hd_movies = g_lini.get("launcher", "hd_movies") != "false";
    g_hd_refresh = true;
    g_boot_disc = atoi(g_lini.get("launcher", "boot_disc").c_str());
    g_backup_on_play = g_lini.get("launcher", "backup_saves") != "false";
    g_close_on_play = g_lini.get("launcher", "close_on_play") == "true";

    load_discs();
    g_boot_disc = std::clamp(g_boot_disc, 0, (int)g_discs.size() - 1);
    g_packages = scan_mods(P("mods"));
    load_cheats();
    scan_cards();
    scan_states();
    prune_diagnostics();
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
    if (!g_cfg.lines.empty()) ok &= g_cfg.save(P("config.ini"));
    g_lini.set("launcher", "hd_movies", g_hd_movies ? "true" : "false");
    g_lini.set("launcher", "boot_disc", std::to_string(g_boot_disc));
    g_lini.set("launcher", "backup_saves", g_backup_on_play ? "true" : "false");
    g_lini.set("launcher", "close_on_play", g_close_on_play ? "true" : "false");
    if (!g_disc_folder.empty()) g_lini.set("launcher", "disc_folder", quote(g_disc_folder));
    if (d_discs) { ok &= write_disc_list(game_toml(), g_discs); d_discs = false; }
    g_lini.set("launcher", "language", lang_code(lang_get()));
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

// Inicia KoudelkaPC.exe --no-launcher com o disco de boot escolhido. 0 = ok,
// -1 = sem exe, senão o código do GetLastError.
static int start_game() {
    if (g_hd.running || fs::exists(P("setup/hdpacks.lock"))) return ERROR_BUSY;
    if (g_backup_on_play) for (const auto& c : g_cards) if (c.valid) backup_card(c.path);
    fs::path exe = game_exe();
    if (!fs::exists(exe)) return -1;
    fs::path disc = g_dir / fs::u8path(g_discs[g_boot_disc]);
    std::wstring cmd = L"\"" + exe.wstring() + L"\" --no-launcher";
    if (fs::exists(disc)) cmd += L" --disc \"" + disc.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    // A saída do jogo (stdout/stderr) vai para KoudelkaPC_log.txt; a partida anterior fica em .prev.txt.
    std::error_code ec;
    bool rotated = true;
    if (fs::exists(P("KoudelkaPC_log.txt"))) {
        fs::remove(P("KoudelkaPC_log.prev.txt"), ec);
        fs::rename(P("KoudelkaPC_log.txt"), P("KoudelkaPC_log.prev.txt"), ec);
        rotated = !ec;
    }
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    // Se não deu para girar o log, acrescenta ao fim em vez de apagar a partida anterior.
    HANDLE log = CreateFileW(P("KoudelkaPC_log.txt").wstring().c_str(), rotated ? GENERIC_WRITE : FILE_APPEND_DATA,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, rotated ? CREATE_ALWAYS : OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    const bool redirect = log != INVALID_HANDLE_VALUE;
    if (redirect) {
        si.dwFlags |= STARTF_USESTDHANDLES;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        si.hStdOutput = log;
        si.hStdError = log;
    }
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    std::wstring env;
    if (!g_hd_movies) env = process_environment({{L"PSX_FMV_HD_DIR", L"0"}});
    BOOL ok = CreateProcessW(exe.wstring().c_str(), buf.data(), nullptr, nullptr, redirect,
                             CREATE_UNICODE_ENVIRONMENT, env.empty() ? nullptr : env.data(),
                             g_dir.wstring().c_str(), &si, &g_proc);
    DWORD err = ok ? 0 : GetLastError();
    if (redirect) CloseHandle(log);
    return (int)err;
}

static void launch(SDL_Window* win) {
    if (!save_all()) status(T("Warning: could not save all settings."));
    int err = start_game();
    if (err == ERROR_BUSY) { status(T("Another HD pack job is running.")); return; }
    if (err == -1) { status(T("KoudelkaPC.exe not found in this folder.")); return; }
    if (err) { status(TF("Failed to start the game (error %d).", err)); return; }
    g_running = true;
    if (g_close_on_play) { SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q); return; }
    SDL_HideWindow(win);
}

// ---------------------------------------------------------------- captura de botões
enum Capture { CAP_NONE, CAP_KEY, CAP_PAD, CAP_HOTKEY };
static Capture g_cap = CAP_NONE;
static std::string g_cap_key;  // nome da entrada (cross, l1...)
static std::vector<SDL_Gamepad*> g_pads;

static void handle_capture(const SDL_Event& e) {
    if (g_cap == CAP_NONE) return;
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) { g_cap = CAP_NONE; return; }
    if (g_cap == CAP_HOTKEY && e.type == SDL_EVENT_KEY_DOWN) {
        SDL_Keycode k = e.key.key;
        if (k == SDLK_LCTRL || k == SDLK_RCTRL || k == SDLK_LSHIFT || k == SDLK_RSHIFT || k == SDLK_LALT || k == SDLK_RALT ||
            k == SDLK_LGUI || k == SDLK_RGUI)
            return;  // espera a tecla de verdade
        const char* n = SDL_GetKeyName(k);
        if (n && !strcmp(n, ",")) {  // o runtime usa a vírgula para separar teclas no [KeyMap]
            status(T("The comma key cannot be used as a hotkey."));
            g_cap = CAP_NONE;
            return;
        }
        if (n && *n) {
            std::string v;
            if (e.key.mod & SDL_KMOD_CTRL) v += "Ctrl+";
            if (e.key.mod & SDL_KMOD_ALT) v += "Alt+";
            if (e.key.mod & SDL_KMOD_SHIFT) v += "Shift+";
            v += n;
            for (const auto& h : k_hotkeys) if (g_cap_key == h.id) hotkey_set(h, v);
        }
        g_cap = CAP_NONE;
        return;
    }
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
enum Page { PG_HOME, PG_DISCS, PG_SAVES, PG_VIDEO, PG_SOUND, PG_CONTROLS, PG_CHEATS, PG_MODS, PG_HDPACKS, PG_ABOUT, PG_INSTALL, PG_COUNT };
static const char* k_pages[PG_COUNT] = {"Home", "Discs", "Saves", "Graphics", "Sound", "Controls", "Cheats", "Mods", "HD Packs", "About", "Install"};
static const char* k_bg[PG_COUNT] = {"home", "discs", "saves", "video", "sound", "controls", "cheats", "mods", "hdpacks", "about", "install"};
static int g_page = PG_HOME;
static bool g_need_install = false;  // sem KoudelkaPC.exe: só a página de instalação
static SDL_Window* g_win;

static bool combo_choice(const char* id, Opt& c) {
    const char* preview = c.sel < 0 ? T("Game default") : T(c.labels[c.sel]);
    bool changed = false;
    if (ImGui::BeginCombo(id, preview)) {
        if (ImGui::Selectable(T("Game default"), c.sel < 0) && c.sel >= 0) { c.sel = -1; changed = true; }
        for (int i = 0; i < (int)c.labels.size(); ++i)
            if (ImGui::Selectable(T(c.labels[i]), c.sel == i) && c.sel != i) { c.sel = i; changed = true; }
        ImGui::EndCombo();
    }
    if (changed) c.changed = true;
    return changed;
}

static void combo_int(const char* id, int* v, const std::vector<const char*>& items, bool* dirty) {
    if (ImGui::BeginCombo(id, T(items[*v]))) {
        for (int i = 0; i < (int)items.size(); ++i)
            if (ImGui::Selectable(T(items[i]), *v == i) && *v != i) { *v = i; *dirty = true; }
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
    ImGui::TextColored(PARCH, "%s", T("Wales, 1898. The Nemeton monastery keeps its dead."));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 8));
    ornament(420);
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::BeginDisabled(g_hd.running);
    if (big_button("Play", ImVec2(260, 64), true)) launch(g_win);
    ImGui::EndDisabled();
    ImGui::Dummy(ImVec2(0, 16));

    ImGui::BeginChild("resumo", ImVec2(460, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    fs::path disc = g_dir / fs::u8path(g_discs[g_boot_disc]);
    float col = 170;
    for (const char* k : {"Boot disc", "Memory cards", "Internal resolution", "Executable"})
        col = std::max(col, ImGui::GetCursorPosX() + ImGui::CalcTextSize(T(k)).x + 16);
    ImGui::TextColored(MUTED, "%s", T("Boot disc"));
    ImGui::SameLine(col);
    ImGui::Text(T("Disc %d"), g_boot_disc + 1);
    ImGui::SameLine();
    ImGui::TextColored(fs::exists(disc) ? OKC : BADC, "%s", fs::exists(disc) ? T("ready") : T("not found"));
    ImGui::TextColored(MUTED, "%s", T("Memory cards"));
    ImGui::SameLine(col);
    ImGui::Text(T("%d file(s), %d save(s)"), (int)g_cards.size(), card_saves());
    ImGui::TextColored(MUTED, "%s", T("Internal resolution"));
    ImGui::SameLine(col);
    ImGui::TextUnformatted(C_ires.sel < 0 ? T("Game default") : T(C_ires.labels[C_ires.sel]));
    ImGui::TextColored(MUTED, "%s", T("Executable"));
    ImGui::SameLine(col);
    ImGui::TextColored(fs::exists(game_exe()) ? OKC : BADC, "%s", game_exe().filename().string().c_str());
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::BeginChild("dica", ImVec2(460, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    para(T("In game, F10 or Ctrl+L opens the menu (disc swap, save state, video). "
                                      "The game only writes to the memory card in rooms marked [S]."), MUTED);
    para(TF("Save state: %s saves, %s loads. Fast forward: %s.", hotkey_label("QuickSave").c_str(),
            hotkey_label("QuickLoad").c_str(), hotkey_label("Turbo").c_str()).c_str(), MUTED);
    ImGui::EndChild();
}

static void page_discs() {
    heading("Discs", "Koudelka spans 4 discs. Choose which one the game starts from.");
    para(T("Choose the folder with your disc images. The launcher finds the 4 discs of the installed release by their "
           "serial, whatever the file names (.cue, .chd or .bin)."), MUTED);
    if (ImGui::Button(T("Choose disc folder..."))) {
        const char* r = tinyfd_selectFolderDialog(T("Folder with the Koudelka discs"),
                                                  g_disc_folder.empty() ? nullptr : g_disc_folder.c_str());
        if (r && *r) {
            if (use_disc_folder(r, true) > 0 && !save_all()) status(T("Warning: could not save all settings."));
        }
    }
    if (!g_disc_folder.empty()) {
        ImGui::SameLine();
        if (ImGui::Button(T("Scan again"))) {
            if (use_disc_folder(g_disc_folder, true) > 0 && !save_all()) status(T("Warning: could not save all settings."));
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(MUTED, "%s", fs::u8path(g_disc_folder).make_preferred().u8string().c_str());
    }
    ImGui::Spacing();
    ImGui::BeginChild("discs", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    const char* const* serials = kRegions[installed_region()].serials;
    if (ImGui::BeginTable("t", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn(T("Boot"), ImGuiTableColumnFlags_WidthFixed, colw("Boot", 70));
        ImGui::TableSetupColumn(T("Disc"), ImGuiTableColumnFlags_WidthFixed, colw("Disc", 120));
        ImGui::TableSetupColumn(T("Serial"), ImGuiTableColumnFlags_WidthFixed, colw("Serial", 130));
        ImGui::TableSetupColumn(T("File"));
        ImGui::TableHeadersRow();
        for (int i = 0; i < (int)g_discs.size(); ++i) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushID(i);
            if (ImGui::RadioButton("##boot", g_boot_disc == i)) g_boot_disc = i;
            ImGui::PopID();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text(T("Disc %d"), i + 1);
            ImGui::TableNextColumn();
            ImGui::TextColored(MUTED, "%s", i < 4 ? serials[i] : "");
            ImGui::TableNextColumn();
            bool ok = fs::exists(g_dir / fs::u8path(g_discs[i]));
            ImGui::TextColored(ok ? OKC : BADC, "%s", ok ? T("found") : T("missing"));
            ImGui::SameLine();
            // Só o nome do arquivo (a pasta já aparece acima); o caminho inteiro na dica.
            ImGui::TextColored(MUTED, "%s", fs::u8path(g_discs[i]).filename().u8string().c_str());
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", fs::u8path(g_discs[i]).make_preferred().u8string().c_str());
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    section("Changing discs during play");
    para(T("When the story asks for the next disc, open the menu with F10 or Ctrl+L and pick the requested disc. "
                             "There is no need to close the game. Starting from another disc is only useful to continue a "
                             "save that is already on it."));
    ImGui::Spacing();
    if (ImGui::Button(T("Open disc folder")))
        open_folder(g_disc_folder.empty() ? (g_dir / fs::u8path(g_discs[0])).parent_path() : fs::u8path(g_disc_folder));
}

// Importa um memory card de outro emulador (.mcr/.mcd/.srm/.gme...) para card1 ou card2.
static std::string g_import_src;
static MemoryCard g_import_card;
static void import_card_popup() {
    if (ImGui::BeginPopup("import")) {
        const MemoryCard& in = g_import_card;
        ImGui::TextUnformatted(fs::u8path(g_import_src).filename().u8string().c_str());
        if (!in.valid) {
            ImGui::TextColored(BADC, "%s", T("File not recognized as a 128 KB memory card."));
        } else {
            ImGui::TextColored(MUTED, T("%d save(s), %d of 15 blocks free"), (int)in.saves.size(), in.free_blocks);
            ImGui::TextUnformatted(T("Replace which card? The current one is backed up first."));
            for (const char* n : {"card1.mcd", "card2.mcd"}) {
                if (ImGui::Button(n, ImVec2(140, 0))) {
                    fs::path dst = P("saves") / n;
                    std::error_code ec;
                    fs::create_directories(P("saves"), ec);
                    if (fs::exists(dst) && backup_card(dst).empty()) {
                        status(T("Backup failed."));  // sem backup, não substitui o cartão
                        ImGui::CloseCurrentPopup();
                        break;
                    }
                    // Cartões com cabeçalho (.gme etc.): copia só os últimos 128 KB.
                    std::ifstream f(fs::u8path(g_import_src), std::ios::binary);
                    std::vector<char> d((std::istreambuf_iterator<char>(f)), {});
                    bool ok = d.size() >= 131072;
                    if (ok) {
                        std::ofstream o(dst, std::ios::binary | std::ios::trunc);
                        o.write(d.data() + (d.size() - 131072), 131072);
                        ok = (bool)o;
                    }
                    status(ok ? TF("Imported into %s.", n) : std::string(T("Import failed.")));
                    scan_cards();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
            }
            ImGui::NewLine();
        }
        if (ImGui::Button(T("Cancel"), ImVec2(140, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

static void states_section() {
    section("Save states");
    para(TF("A save state stores the exact moment, anywhere in the game: %s saves, %s loads, %s opens the slots. "
            "Use memory card saves for your real progress: a state may not load after the game is rebuilt or updated.",
            hotkey_label("QuickSave").c_str(), hotkey_label("QuickLoad").c_str(), hotkey_label("SaveStateMenu").c_str()).c_str(), MUTED);
    section("Rewind");
    para(TF("Rewind takes the game back a few seconds, for example after a bad move in battle. While playing, hold %s: "
            "the game runs backwards while the key is held, and play goes on from that moment when you let go. "
            "Turn it on below first (it is off by default). How far back it goes depends on the buffer and capture "
            "settings; the default is about the last 12 seconds.",
            hotkey_label("Rewind").c_str()).c_str(), MUTED);
    label("Rewind");
    combo_choice("##rw", C_rewind);
    help("Keeps the last moments in memory: hold the Rewind key to go back in time. Uses some extra memory and CPU.");
    ImGui::BeginDisabled(C_rewind.sel != 1);
    label("Rewind buffer");
    combo_choice("##rwd", C_rw_depth);
    label("Capture");
    combo_choice("##rwi", C_rw_step);
    help("Buffer x capture = how far back you can go. 50 steps every 15 frames is about 12 seconds.");
    ImGui::EndDisabled();
    ImGui::Spacing();
    if (ImGui::Button(T("Open states folder"))) {
        fs::path d = g_states.empty() ? P("saves") : g_states.front().path.parent_path();
        open_folder(d);
    }
    ImGui::SameLine();
    if (ImGui::Button((std::string(T("Refresh")) + "##st").c_str())) scan_states();
    if (g_states.empty()) {
        ImGui::TextColored(MUTED, "%s", T("No save states yet."));
        return;
    }
    static fs::path del;
    if (ImGui::BeginTable("st", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn(T("Slot"), ImGuiTableColumnFlags_WidthFixed, colw("Slot", 80));
        ImGui::TableSetupColumn(T("Disc"), ImGuiTableColumnFlags_WidthFixed, colw("Disc", 70));
        ImGui::TableSetupColumn(T("Saved on"), ImGuiTableColumnFlags_WidthFixed, colw("Saved on", 170));
        ImGui::TableSetupColumn(T("Size"), ImGuiTableColumnFlags_WidthFixed, colw("Size", 80));
        ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < g_states.size(); ++i) {
            const auto& st = g_states[i];
            ImGui::PushID((int)i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(st.slot == "quick" ? T("Quick") : st.slot.c_str());
            ImGui::TableNextColumn();
            if (st.disc) ImGui::Text("%d", st.disc); else ImGui::TextUnformatted("-");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(st.when.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%.1f MB", st.size / 1048576.0);
            ImGui::TableNextColumn();
            if (ImGui::SmallButton(T("Delete"))) del = st.path;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    std::string modal = std::string(T("Delete save state?")) + "###del_state";
    if (!del.empty()) ImGui::OpenPopup(modal.c_str());
    if (ImGui::BeginPopupModal(modal.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(del.filename().u8string().c_str());
        ImGui::TextColored(MUTED, "%s", T("This cannot be undone. Memory card saves are not affected."));
        if (ImGui::Button(T("Delete"), ImVec2(140, 0))) {
            std::error_code ec;
            if (fs::remove(del, ec) && !ec) {
                fs::path thumb = del;  // miniatura e quadro em alta do mesmo slot, se houver
                for (const char* ext : {".thumb", ".hdres"}) { thumb.replace_extension(ext); fs::remove(thumb, ec); }
            } else {
                status(T("Could not delete the save state."));
            }
            del.clear();
            scan_states();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel"), ImVec2(140, 0))) { del.clear(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

// ---------------------------------------------------------------- RetroAchievements
// The game plays the set (src/achievements.c); here the player only signs in.
// The library keeps retroachievements.json (user name and token, never the
// password) in the game folder, where the game reads it.
static bool g_ra_started = false;
static std::string g_ra_error;
static char g_ra_user[128];
static char g_ra_pass[256];

static uint32_t ra_no_memory(uint32_t, uint8_t*, uint32_t, void*) { return 0; }

static void ra_notice(const rl_ra_notice_t* n, void*) {
    if (n->kind == RL_RA_NOTICE_SIGN_IN_FAILED || n->kind == RL_RA_NOTICE_SIGN_IN_AGAIN ||
        n->kind == RL_RA_NOTICE_SERVER_ERROR)
        g_ra_error = n->text;
    else if (n->kind == RL_RA_NOTICE_SIGNED_IN) {
        // The game reads the sign-in from this file: without it, it stays signed out.
        std::error_code ec;
        if (fs::exists(P("retroachievements.json"), ec)) g_ra_error.clear();
        else g_ra_error = T("Signed in, but the sign-in could not be saved in the game folder. Check that it is writable and sign in again.");
    }
}

static void ra_start() {
    if (g_ra_started) return;
    g_ra_started = true;
    // The launcher is not the game: keep the library from joining RecompLauncher's
    // session (RL_SESSION) or Test Mode while it starts, then give them back to the game.
    std::wstring saved[2];
    bool had[2];
    const wchar_t* names[2] = {L"RL_SESSION", L"RL_ACH_TEST"};
    for (int i = 0; i < 2; ++i) {
        const wchar_t* v = _wgetenv(names[i]);
        had[i] = v != nullptr;
        if (v) saved[i] = v;
        _wputenv_s(names[i], L"");
    }
    rl_ach_init("psx", ra_no_memory, nullptr);
    for (int i = 0; i < 2; ++i)
        if (had[i]) _wputenv_s(names[i], saved[i].c_str());
    rl_ra_set_data_dir(g_dir.u8string().c_str());
    rl_ra_on_notice(ra_notice, nullptr);
    rl_ra_enable("KoudelkaPC", KL_VERSION);
}

static void ra_section() {
    section("RetroAchievements");
    ImGui::BeginChild("ra", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ra_start();
    int st = rl_ra_status();
    if (st == RL_RA_OFF) {
        ImGui::TextColored(MUTED, "%s", T("RetroAchievements is not available in this build."));
    } else if (st == RL_RA_SIGNED_OUT || st == RL_RA_SIGNING_IN) {
        para(T("Sign in with your RetroAchievements account to earn its Koudelka achievements while you play. "
               "Your password is not kept: only a sign-in token, in the game folder."), MUTED);
        label("User name");
        ImGui::SetNextItemWidth(260);
        ImGui::InputText("##ra_user", g_ra_user, sizeof g_ra_user);
        label("Password");
        ImGui::SetNextItemWidth(260);
        bool enter = ImGui::InputText("##ra_pass", g_ra_pass, sizeof g_ra_pass,
                                      ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
        const bool can_submit = st != RL_RA_SIGNING_IN && g_ra_user[0] && g_ra_pass[0];
        ImGui::BeginDisabled(!can_submit);
        bool clicked = ImGui::Button(st == RL_RA_SIGNING_IN ? T("Signing in...") : T("Sign in"));
        if (can_submit && (clicked || enter)) {
            g_ra_error.clear();
            rl_ra_login(g_ra_user, g_ra_pass);
            memset(g_ra_pass, 0, sizeof g_ra_pass);  // never kept
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(T("Create an account")))
            ShellExecuteW(nullptr, L"open", L"https://retroachievements.org/createaccount.php", nullptr, nullptr, SW_SHOWNORMAL);
        if (!g_ra_error.empty()) ImGui::TextColored(BADC, "%s", g_ra_error.c_str());
    } else {
        ImGui::TextColored(OKC, T("Signed in as %s"), rl_ra_user());
        ImGui::SameLine();
        if (ImGui::Button(T("Sign out"))) {
            rl_ra_logout();
            std::error_code ec;
            if (fs::exists(P("retroachievements.json"), ec))
                g_ra_error = T("Signed out here, but retroachievements.json could not be deleted from the game folder. Delete it by hand.");
            else
                g_ra_error.clear();
        }
    }
    if (st != RL_RA_OFF) {
        if (installed_region() != 0)
            ImGui::TextColored(BADC, "%s", T("RetroAchievements only has achievements for the USA release."));
        para(T("Casual mode: RetroAchievements allows recomps in casual mode only. Unlocks show in the game and on "
               "your RetroAchievements profile. Cheats pause it."), MUTED);
        if (ImGui::Button(T("Achievement list")))
            ShellExecuteW(nullptr, L"open", L"https://retroachievements.org/game/11369", nullptr, nullptr, SW_SHOWNORMAL);
        ImGui::TextColored(MUTED, "%s", RL_RA_CREDIT);
    }
    ImGui::EndChild();
}

static void page_saves() {
    heading("Saves", "Game memory cards (saves folder). Make backups before taking risks.");
    ImGui::Checkbox(T("Back up the cards automatically every time I click Play"), &g_backup_on_play);
    if (ImGui::Button(T("Refresh"))) scan_cards();
    ImGui::SameLine();
    if (ImGui::Button(T("Open saves folder"))) open_folder(P("saves"));
    ImGui::SameLine();
    if (ImGui::Button(T("Open backups"))) open_folder(P("saves/backups"));
    ImGui::SameLine();
    if (ImGui::Button(T("Import a memory card..."))) {
        const char* pats[] = {"*.mcd", "*.mcr", "*.srm", "*.mc", "*.ps", "*.gme", "*.vmp"};
        const char* r = tinyfd_openFileDialog(T("Import a memory card"), "", 7, pats, T("PS1 memory card"), 0);
        if (r) { g_import_src = r; g_import_card = read_card(fs::u8path(g_import_src)); ImGui::OpenPopup("import"); }
    }
    import_card_popup();
    if (g_cards.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(MUTED, "%s", T("No memory card yet. It is created the first time the game saves."));
        states_section();
        ra_section();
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
            ImGui::TextColored(BADC, "%s", T("File not recognized as a 128 KB memory card."));
        } else {
            ImGui::TextColored(MUTED, T("%d save(s), %d of 15 blocks free"), (int)card.saves.size(), card.free_blocks);
            if (!card.saves.empty() && ImGui::BeginTable("s", 3, ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn(T("Block"), ImGuiTableColumnFlags_WidthFixed, colw("Block", 60));
                ImGui::TableSetupColumn(T("Size"), ImGuiTableColumnFlags_WidthFixed, colw("Size", 80));
                ImGui::TableSetupColumn(T("Saved game"));
                ImGui::TableHeadersRow();
                for (auto& s : card.saves) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::Text("%d", s.first_block);
                    ImGui::TableNextColumn(); ImGui::Text(T("%d block(s)"), s.blocks);
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(s.title.c_str());
                    ImGui::SameLine(); ImGui::TextColored(MUTED, "%s", s.code.c_str());
                }
                ImGui::EndTable();
            }
        }
        if (ImGui::Button(T("Back up now"))) {
            fs::path b = backup_card(card.path);
            status(b.empty() ? std::string(T("Backup failed.")) : TF("Backup saved to saves/backups/%s", b.filename().string().c_str()));
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Restore a backup..."))) ImGui::OpenPopup("restore");
        if (ImGui::BeginPopup("restore")) {
            std::error_code ec;
            std::vector<fs::path> list;
            if (fs::is_directory(P("saves/backups"), ec))
                for (const auto& e : fs::directory_iterator(P("saves/backups"), ec))
                    if (e.path().filename().string().rfind(card.path.stem().string() + "_", 0) == 0) list.push_back(e.path());
            std::sort(list.rbegin(), list.rend());
            if (list.empty()) ImGui::TextColored(MUTED, "%s", T("No backups of this card."));
            for (auto& b : list)
                if (ImGui::Selectable(b.filename().string().c_str())) { confirm = b.string(); confirm_target = card.path; }
            ImGui::EndPopup();
        }
        ImGui::EndChild();
        ImGui::PopID();
    }
    states_section();
    ra_section();
    std::string modal = std::string(T("Restore backup?")) + "###restore_modal";
    if (!confirm.empty()) ImGui::OpenPopup(modal.c_str());
    if (ImGui::BeginPopupModal(modal.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text(T("Replace %s with\n%s?"), confirm_target.filename().string().c_str(), fs::path(confirm).filename().string().c_str());
        ImGui::TextColored(MUTED, "%s", T("The current card is backed up first, so you can undo this."));
        if (ImGui::Button(T("Restore"), ImVec2(140, 0))) {
            backup_card(confirm_target);
            std::error_code ec;
            fs::copy_file(confirm, confirm_target, fs::copy_options::overwrite_existing, ec);
            status(ec ? T("Restore failed.") : T("Backup restored."));
            scan_cards();
            confirm.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel"), ImVec2(140, 0))) { confirm.clear(); ImGui::CloseCurrentPopup(); }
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
    C_fmv.sel = level == 2 ? 3 : level;
    C_aa.sel = level;              // off, FXAA, FXAA HQ
    C_lod.sel = level == 2 ? 1 : 0;
    C_aniso.sel = level == 2 ? 4 : 0;
    C_chroma.sel = level ? 1 : 0;
    for (auto* c : {&C_ires, &C_geom, &C_persp, &C_crt, &C_scan, &C_smooth, &C_texf, &C_fmv, &C_aa, &C_lod, &C_aniso, &C_chroma})
        c->changed = true;
}

// ---------------------------------------------------------------- pacotes HD
static void update_hd(bool wait = false) {
    bool changed;
    int pending = C_ires.changed && C_ires.sel >= 0 ? atoi(C_ires.values[C_ires.sel]) : 0;
    auto result = hd::poll(g_settings, g_mods, changed, wait, pending);
    if (changed) {
        g_settings_existed = true;
        s_renderer = 0;
        d_renderer = false;
        load_opt(C_ires);
    }
    if (g_hd.running && !result.running) g_hd_refresh = true;
    g_hd = result;
}

static void refresh_hd() {
    if (!g_hd_refresh) return;
    g_hd_refresh = false;
    g_hd_disc_count = 0;
    std::error_code ec;
    for (auto& d : g_discs)
        if (fs::is_regular_file(g_dir / fs::u8path(d), ec)) ++g_hd_disc_count;
    for (int i = 0; i < 2; ++i) g_hd_tools[i] = hd::installed(g_dir, hd::tools[i]);
    g_have_bg = hd::have_pack(g_dir, false);
    g_have_movies = hd::have_pack(g_dir, true);
}

static void start_hd(hd::Options options) {
    if (g_hd.running) return;
    hd::start(g_dir, g_discs, options);
    update_hd();
    ImGui::SetScrollY(0);
}

static void hd_options(bool movies) {
    static int scales[] = {1, 1}, models[] = {g_hd_tools[0] ? 0 : 2, 2};
    static int fps = 0;
    int& scale = scales[movies];
    int& model = models[movies];
    bool dirty = false;
    ImGui::PushID(movies);
    section(movies ? "Movies" : "Backgrounds");
    label("Upscaler");
    ImGui::SetNextItemWidth(std::min(395.f, ImGui::GetContentRegionAvail().x));
    combo_int("##up", &model, {"Real-ESRGAN (realesrgan-x4plus)", "Real-ESRGAN (realesrgan-x4plus-anime)",
              movies ? "Real-ESRGAN (realesr-animevideov3)" : "Simple (no AI)"}, &dirty);
    label("Scale");
    ImGui::SetNextItemWidth(76);
    combo_int("##scale", &scale, {"2x", "4x"}, &dirty);
    if (movies) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(T("Frame rate"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::min(180.f, ImGui::GetContentRegionAvail().x));
        combo_int("##fps", &fps, {"15 (original)", "30", "60"}, &dirty);
    }
    hd::Options opt;
    opt.task = movies ? hd::Task::Movies : hd::Task::Backgrounds;
    opt.scale = scale ? 4 : 2;
    opt.model = model == 0 ? "x4plus" : model == 1 ? "x4plus-anime" : movies ? "realesr-animevideov3" : "simple";
    if (movies) {
        opt.fps = 15 << fps;
        ImGui::PushFont(F_small);
        para(hd::estimate(opt, std::max(1, g_hd_disc_count)).c_str(), MUTED);
        ImGui::PopFont();
    }
    int missing = opt.model != "simple" && !g_hd_tools[0] ? 0 : opt.fps > 15 && !g_hd_tools[1] ? 1 : -1;
    ImGui::BeginDisabled(missing >= 0);
    if (big_button(movies ? "Build movie pack" : "Build background pack", ImVec2(220, 34), false)) start_hd(opt);
    ImGui::EndDisabled();
    if (missing >= 0) {
        ImGui::SameLine();
        para(TF("%s is not installed.", T(hd::tools[missing].name)).c_str(), MUTED);
    }
    ImGui::PopID();
}

static void page_hdpacks() {
    refresh_hd();
    heading("HD Packs", "Build packs on this PC from the discs selected on the Discs page.");
    if (!g_hd.text.empty()) para(g_hd.text.c_str(), g_hd.failed ? BADC : g_hd.running ? GOLD : OKC);
    if (g_hd.running) {
        ImGui::ProgressBar(g_hd.progress, ImVec2(-1, 0));
        if (ImGui::Button(T("Cancel"))) hd::cancel();
        return;
    }
    section("Optional tools");
    ImGui::PushFont(F_small);
    bool disabled = false;
    for (int i = 0; i < 2; ++i) {
        const auto& tool = hd::tools[i];
        bool installed = g_hd_tools[i];
        ImGui::PushID(i);
        ImGui::BeginDisabled(installed || !*tool.sha256);
        if (ImGui::Button(T("Download"))) {
            hd::Options opt;
            opt.task = hd::Task::Install;
            opt.tool = &tool;
            start_hd(opt);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(T("Project"))) SDL_OpenURL(tool.project);
        ImGui::SameLine();
        ImGui::TextColored(installed ? OKC : MUTED, "%s", installed ? T("Installed") : T("Not installed"));
        ImGui::SameLine();
        para(TF("%s · %.1f MB · %s", T(tool.name), tool.bytes/1e6, T(tool.license)).c_str());
        ImGui::PopID();
        disabled |= !installed && !*tool.sha256;
    }
    if (disabled) para(T("Downloads are disabled until the SHA-256 is verified."), MUTED);
    ImGui::PopFont();
    hd_options(false);
    hd_options(true);
}

static bool toggle_switch(const char* id, bool* v);

static void hd_switches() {
    refresh_hd();
    section("HD Packs");
    for (bool movie : {false, true}) {
        bool have = movie ? g_have_movies : g_have_bg;
        bool found;
        bool on = have && (movie ? g_hd_movies : g_mods.get_enabled(hd::package, hd::feature, &found));
        ImGui::BeginDisabled(!have);
        label(movie ? "HD movies" : "HD backgrounds");
        if (toggle_switch(movie ? "##movies" : "##bg", &on)) {
            if (movie) g_hd_movies = on;
            else g_mods.set_enabled(hd::package, hd::feature, on);
        }
        ImGui::EndDisabled();
        if (!have) {
            ImGui::SameLine();
            para(T("Build it on the HD Packs page"), MUTED);
        }
    }
}

static void page_video() {
    heading("Graphics", "Resolution, window and filters. Changes apply the next time the game starts.");
    ImGui::TextColored(MUTED, "%s", T("Presets:"));
    ImGui::SameLine();
    if (ImGui::Button(T("Original"))) preset(0);
    ImGui::SameLine();
    if (ImGui::Button(T("Balanced"))) preset(1);
    ImGui::SameLine();
    if (ImGui::Button(T("High"))) preset(2);

    section("Display");
    label("Renderer");
    combo_int("##ren", &s_renderer, {"OpenGL", "Vulkan", "Software"}, &d_renderer);
    help("OpenGL is the default and the most tested with Koudelka. Vulkan usually has less latency; Software is the reference mode and is slow.");
    label("Display mode");
    combo_int("##fs", &s_fullscreen, {"Window", "Fullscreen (borderless)", "Exclusive fullscreen"}, &d_fullscreen);
    label("Window size");
    combo_int("##w", &s_width, {"960 x 720", "1280 x 960", "1600 x 1200", "1920 x 1440", "2560 x 1920", "2880 x 2160"}, &d_width);
    label("Vertical sync");
    combo_int("##vs", &s_vsync, {"Off", "On", "VRR (G-Sync / FreeSync)"}, &d_vsync);

    hd_switches();
    section("Motion");
    label("Character animation");
    {
        // Pacote slus-01051.smooth-animation (src/smooth_animation.c), guardado em mods/state.toml.
        bool found = false;
        int anim = g_mods.get_enabled("slus-01051.smooth-animation", "smooth-animation", &found) ? 1 : 0;
        bool dirty = false;
        combo_int("##anim", &anim, {"30 fps (original)", "60 fps"}, &dirty);
        if (dirty) g_mods.set_enabled("slus-01051.smooth-animation", "smooth-animation", anim == 1);
    }
    help("Characters and monsters move at 60 fps in exploration and battle. The game speed does not change. Real-time cutscenes and movies keep their recorded frame rate.");

    section("Image");
    label("Internal resolution");
    combo_choice("##ires", C_ires);
    help("Renders 3D models at a higher resolution. Use HD Packs to upscale backgrounds.");
    label("Geometry correction (PGXP)");
    combo_choice("##geom", C_geom);
    help("Removes the wobble from 3D polygons.");
    label("Texture perspective");
    combo_choice("##persp", C_persp);
    help("Fixes textures that warp on 3D floors and walls.");
    label("Image smoothing");
    combo_choice("##sm", C_smooth);
    label("Texture filter");
    combo_choice("##tf", C_texf);
    label("Anti-aliasing");
    combo_choice("##aa", C_aa);
    help("Smooths the jagged edges of the 3D models. OpenGL only.");
    label("Texture mipmaps");
    combo_choice("##lod", C_lod);
    help("Removes the shimmer of distant 3D textures at high resolutions. OpenGL only.");
    label("Anisotropic filtering");
    combo_choice("##aniso", C_aniso);
    help("Keeps floors and walls seen at an angle sharp. Needs texture mipmaps.");
    label("Video filter (FMV)");
    combo_choice("##fmv", C_fmv);
    label("Video color smoothing (FMV)");
    combo_choice("##chroma", C_chroma);
    help("Removes the color blocks around edges in the movies. OpenGL only.");
    label("Dithering");
    combo_choice("##dith", C_dither);
    help("The PS1 uses a dot pattern to simulate more colors. Fine makes the pattern less visible at high resolutions.");
    label("CRT filter");
    combo_choice("##crt", C_crt);
    help("Simulates a tube TV.");
    label("Scanlines");
    combo_choice("##scan", C_scan);
    ImGui::Spacing();
    ImGui::TextColored(MUTED, "%s", T("Widescreen is not offered: the pre-rendered backgrounds only exist in 4:3."));
}

static void page_sound() {
    heading("Sound", "Audio volume and quality.");
    section("Output");
    label("Master volume");
    if (ImGui::SliderInt("##vol", &s_volume, 0, 100, "%d%%")) d_volume = true;
    label("Enhanced audio");
    combo_choice("##hq", C_audio);
    help("High-quality interpolation for the SPU (the PS1 sound chip). Makes music and voices cleaner.");
    ImGui::Spacing();
    para(T("The game's own sound options (stereo/mono, music and effects volume) are still in the "
                                      "in-game Config menu and are saved to the memory card."), MUTED);
}

static const char* k_inputs[][2] = {
    {"up", "Up"}, {"down", "Down"}, {"left", "Left"}, {"right", "Right"},
    {"cross", "X (confirm)"}, {"circle", "Circle"}, {"square", "Square"}, {"triangle", "Triangle"},
    {"l1", "L1"}, {"r1", "R1"}, {"l2", "L2"}, {"r2", "R2"}, {"l3", "L3"}, {"r3", "R3"},
    {"start", "Start"}, {"select", "Select"}};

static std::string key_conflict(const std::string& combo) {
    if (combo.find('+') != std::string::npos && combo.size() > 1 && combo.back() != '+') return "";  // com Ctrl/Alt/Shift
    for (auto& in : k_inputs) {
        std::string k = g_keys.get("player1", in[0]);
        size_t a = 0;
        while (a <= k.size()) {
            size_t b = k.find(',', a);
            if (b == std::string::npos) b = k.size();
            std::string one = trim(k.substr(a, b - a));
            if (!one.empty() && _stricmp(one.c_str(), combo.c_str()) == 0) return T(in[1]);
            a = b + 1;
        }
    }
    return "";
}

static void restore_file(const char* name, TextDoc& doc) {
    fs::path b = P(name);
    b += ".orig";
    if (doc.load(b)) status(TF("%s restored to default (save to keep it).", name));
}

static void page_controls() {
    heading("Controls", "Click a button and press the key or controller button. Esc cancels.");
    ImGui::TextColored(MUTED, T("Connected controllers: %d"), (int)g_pads.size());
    for (auto* p : g_pads) { ImGui::SameLine(); ImGui::TextColored(OKC, "%s", SDL_GetGamepadName(p)); }
    ImGui::Spacing();
    if (ImGui::BeginTable("ctl", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn(T("PS1 button"), ImGuiTableColumnFlags_WidthFixed, colw("PS1 button", 170));
        ImGui::TableSetupColumn(T("Keyboard"), ImGuiTableColumnFlags_WidthFixed, colw("Keyboard", 230));
        ImGui::TableSetupColumn(T("Controller"));
        ImGui::TableHeadersRow();
        for (auto& in : k_inputs) {
            ImGui::TableNextRow();
            ImGui::PushID(in[0]);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(T(in[1]));
            ImGui::TableNextColumn();
            bool waiting = g_cap == CAP_KEY && g_cap_key == in[0];
            std::string k = waiting ? T("press a key...") : g_keys.get("player1", in[0]);
            if (k.empty()) k = "-";
            if (ImGui::Button((k + "##k").c_str(), ImVec2(210, 0))) { g_cap = CAP_KEY; g_cap_key = in[0]; }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) g_keys.set("player1", in[0], "None");
            ImGui::TableNextColumn();
            waiting = g_cap == CAP_PAD && g_cap_key == in[0];
            std::string p = waiting ? T("press on the controller...") : g_pad.get("mapping", in[0]);
            if (p.empty()) p = "-";
            if (ImGui::Button((p + "##p").c_str(), ImVec2(210, 0))) { g_cap = CAP_PAD; g_cap_key = in[0]; }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::TextColored(MUTED, "%s", T("Right-click a key to leave the input unbound."));
    section("Controller");
    int dz = atoi(g_pad.get("controller", "deadzone").c_str());
    int pct = (int)(dz * 100.0 / 32767 + 0.5);
    label("Analog stick dead zone");
    if (ImGui::SliderInt("##dz", &pct, 0, 50, "%d%%")) g_pad.set("controller", "deadzone", std::to_string(pct * 32767 / 100));
    if (ImGui::Button(T("Restore default keyboard"))) restore_file("keybinds.ini", g_keys);
    ImGui::SameLine();
    if (ImGui::Button(T("Restore default controller"))) restore_file("input.ini", g_pad);

    section("Game hotkeys");
    para(T("Keys that work while playing. Click to change (Ctrl, Alt and Shift combinations work), right-click to leave "
           "a hotkey unbound."), MUTED);
    if (ImGui::BeginTable("hk", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn(T("Action"), ImGuiTableColumnFlags_WidthFixed, colw("Action", 230));
        ImGui::TableSetupColumn(T("Keyboard"), ImGuiTableColumnFlags_WidthFixed, colw("Keyboard", 230));
        ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        for (const auto& h : k_hotkeys) {
            ImGui::TableNextRow();
            ImGui::PushID(h.id);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(T(h.name));
            ImGui::TableNextColumn();
            bool def = false;
            std::string v = hotkey_get(h, &def);
            bool waiting = g_cap == CAP_HOTKEY && g_cap_key == h.id;
            std::string shown = waiting ? T("press a key...") : v.empty() ? "-" : v;
            if (ImGui::Button((shown + "##hk").c_str(), ImVec2(210, 0))) { g_cap = CAP_HOTKEY; g_cap_key = h.id; }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) hotkey_set(h, "");
            ImGui::TableNextColumn();
            std::string clash = v.empty() ? "" : key_conflict(v);
            if (!clash.empty()) ImGui::TextColored(BADC, "%s", TF("also used by %s", clash.c_str()).c_str());
            else if (def) ImGui::TextColored(MUTED, "%s", T("default"));
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (ImGui::Button(T("Restore default hotkeys")))
        for (const auto& h : k_hotkeys) g_cfg.erase("KeyMap", h.id);

    section("Fast forward");
    label("Speed");
    combo_choice("##ffs", C_ff_speed);
    label("Fast-forward key");
    combo_choice("##ffm", C_ff_mode);
    help("Hold: the game runs faster while the key is held. Press to turn on and off: each press switches it.");
}

// Nome curto para a tela, a partir do nome guardado em cheats.txt ("Grupo - Nome").
// Os da lista padrão têm nome traduzido; um cheat do usuário mostra o próprio nome.
struct CheatLabel { const char* file; const char* group; const char* name; };
static const CheatLabel k_cheat_labels[] = {
    {"Party - Infinite HP and Max HP", "Party", "Infinite HP"},
    {"Party - Infinite MP and Max MP", "Party", "Infinite MP"},
    {"Party - All Base Stats 99", "Party", "Maximum stats"},
    {"Party - All Bonus Stats 99", "Party", "Maximum bonus stats"},
    {"Party - Level 99", "Party", "Level 99"},
    {"Party - Max Character EXP", "Party", "Maximum experience"},
    {"Party - All Weapon EXP 999", "Party", "Maximum weapon skill"},
    {"Party - All Listed Magic EXP 999", "Party", "Maximum magic skill"},
    {"Exploration - No Random Battles", "Exploration", "No random battles"},
    {"Exploration - Constant Random Battles", "Exploration", "Battles at every step"},
    {"Inventory - Infinite Items and Ammo", "Items", "Infinite items and ammo"},
    {"Inventory - SA Pistol Shots", "Items", "SA pistol always loaded"},
    {"Timer - Stop Timer", "Play time", "Stop the play time clock"},
    {"Timer - Reset to Zero", "Play time", "Reset the play time clock"},
    {"Timer - Reset to Zero Alternative", "Play time", "Reset the play time clock (other method)"},
};
static const char* k_cheat_groups[] = {"Party", "Exploration", "Items", "Play time", "Other"};

static const CheatLabel* cheat_label(const std::string& name) {
    for (const auto& l : k_cheat_labels)
        if (name == l.file) return &l;
    return nullptr;
}

// Interruptor liga/desliga (um "switch" desenhado à mão). Devolve true se mudou.
static bool toggle_switch(const char* id, bool* v) {
    const float h = ImGui::GetFrameHeight() * 0.85f, w = h * 1.9f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    p.y += (ImGui::GetFrameHeight() - h) * 0.5f;
    ImGui::SetCursorScreenPos(p);
    bool changed = ImGui::InvisibleButton(id, ImVec2(w, h));
    if (changed) *v = !*v;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool hov = ImGui::IsItemHovered();
    ImU32 bg = *v ? IM_COL32(150, 24, 18, 255) : IM_COL32(48, 34, 28, 255);
    if (hov) bg = *v ? IM_COL32(178, 36, 26, 255) : IM_COL32(68, 50, 40, 255);
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), bg, h * 0.5f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), IM_COL32(200, 160, 90, 140), h * 0.5f);
    const float r = h * 0.5f - 3;
    ImVec2 c(*v ? p.x + w - h * 0.5f : p.x + h * 0.5f, p.y + h * 0.5f);
    dl->AddCircleFilled(c, r, *v ? IM_COL32(255, 214, 130, 255) : IM_COL32(170, 150, 130, 255));
    return changed;
}

static void page_cheats() {
    heading("Cheats", "Turn on what you want. Changes apply the next time you start the game.");
    int on = 0;
    for (const auto& c : g_cheats) on += c.on;
    ImGui::BeginDisabled(on == 0);
    if (ImGui::Button(T("Turn all off")))
        for (auto& c : g_cheats) c.on = false;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(MUTED, T("%d on"), on);
    if (installed_region() != 0) {
        ImGui::Spacing();
        para(TF("These codes are for the USA release. On the %s release only infinite items and the stopped timer "
                "work; the other cheats are skipped.", kRegions[installed_region()].name).c_str(), BADC);
    }

    const int ngroups = (int)(sizeof k_cheat_groups / sizeof k_cheat_groups[0]);
    for (int g = 0; g < ngroups; ++g) {
        bool header = false;
        for (int i = 0; i < (int)g_cheats.size(); ++i) {
            auto& c = g_cheats[i];
            const CheatLabel* l = cheat_label(c.name);
            const char* group = l ? l->group : "Other";
            if (strcmp(group, k_cheat_groups[g]) != 0) continue;
            if (!header) { section(k_cheat_groups[g]); header = true; }
            ImGui::PushID(i);
            if (toggle_switch("##on", &c.on) && c.on) {
                if (cheat_resolve_conflicts(i) > 0) status(T("Another cheat that changes the same thing was turned off."));
            }
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(c.on ? PARCH : MUTED, "%s", l ? T(l->name) : c.name.c_str());
            ImGui::PopID();
        }
    }
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::PushFont(F_small);
    ImGui::TextColored(MUTED, "%s", T("Advanced: your own GameShark codes go in cheats.txt."));
    ImGui::PopFont();
    ImGui::SameLine();
    if (ImGui::SmallButton(T("Open cheats.txt"))) {
        save_cheats();
        ShellExecuteW(nullptr, L"open", P("cheats.txt").wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

static void page_mods() {
    heading("Mods", "psxrecomp mod packages. To install one, put its folder in mods/installed.");
    if (ImGui::Button(T("Open mods folder"))) open_folder(P("mods/installed"));
    ImGui::SameLine();
    if (ImGui::Button(T("Scan again"))) g_packages = scan_mods(P("mods"));
    ImGui::Spacing();
    if (g_packages.empty()) ImGui::TextColored(MUTED, "%s", T("No mods found."));
    for (size_t i = 0; i < g_packages.size(); ++i) {
        auto& p = g_packages[i];
        ImGui::PushID((int)i);
        ImGui::BeginChild("m", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::PushFont(F_bold);
        ImGui::TextColored(GOLD, "%s", p.name.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextColored(MUTED, "v%s  %s  %s", p.version.c_str(), p.author.empty() ? "" : TF("by %s", p.author.c_str()).c_str(),
                           p.installed ? T("(installed)") : T("(bundled)"));
        if (!p.description.empty()) {
            para(p.description.c_str());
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



// Junta num .zip o que ajuda a investigar um problema: o log da última partida, o relatório do runtime e a
// sessão de diagnóstico mais recente (entradas, configurações e memory cards; nada do disco nem da BIOS).
static fs::path make_report() {
    std::error_code ec;
    char stamp[32];
    time_t t = time(nullptr);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
    fs::path reports = P("reports");
    fs::path stage = reports / (std::string("KoudelkaPC_report_") + stamp);
    fs::create_directories(stage, ec);
    int failed = 0;
    for (const char* f : {"KoudelkaPC_log.txt", "KoudelkaPC_log.prev.txt", "psx_last_run_report.json", "psx_crash.txt",
                          "psx_freeze_heartbeat.json", "settings.toml", "launcher.ini", "setup/install.log"})
        if (fs::exists(P(f)) && !fs::copy_file(P(f), stage / fs::u8path(f).filename(), fs::copy_options::overwrite_existing, ec))
            ++failed;
    fs::path newest;
    if (fs::is_directory(P("saves/diagnostics"), ec))
        for (const auto& e : fs::directory_iterator(P("saves/diagnostics"), ec))
            if (e.is_directory() && e.path().filename() > newest.filename()) newest = e.path();
    if (!newest.empty()) {
        fs::copy(newest, stage / newest.filename(), fs::copy_options::recursive, ec);
        if (ec) ++failed;
    }
    if (failed) status(TF("%d file(s) could not be copied into the report.", failed));
    // tar.exe do Windows 10/11 grava .zip com -a.
    wchar_t sys[MAX_PATH];
    UINT sl = GetSystemDirectoryW(sys, MAX_PATH);
    fs::path tar = sl && sl < MAX_PATH ? fs::path(sys) / L"tar.exe" : fs::path();
    fs::path zip = stage;
    zip += ".zip";
    if (!tar.empty() && fs::exists(tar)) {
        std::wstring cmd = L"\"" + tar.wstring() + L"\" -a -c -f \"" + zip.wstring() + L"\" -C \"" + stage.wstring() + L"\" .";
        std::vector<wchar_t> buf(cmd.begin(), cmd.end());
        buf.push_back(0);
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(tar.wstring().c_str(), buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            DWORD code = 1;
            if (WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
            else TerminateProcess(pi.hProcess, 1);  // tar travou: fica a pasta
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            if (code == 0 && fs::exists(zip)) { fs::remove_all(stage, ec); return zip; }
        }
    }
    return stage;  // sem tar: fica a pasta
}

static void about_row(const char* name, const fs::path& p) {
    ImGui::PushID(name);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(MUTED, "%s", T(name));
    ImGui::SameLine(170);
    ImGui::TextUnformatted(p.u8string().c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton(T("Open"))) {
        if (fs::is_directory(p) || !p.has_extension()) open_folder(p);
        else ShellExecuteW(nullptr, L"open", p.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::PopID();
}

static void page_about() {
    heading("About", "This port, and where your files and settings live.");
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.22f, 0.12f, 0.03f, 0.70f));
    ImGui::PushStyleColor(ImGuiCol_Border, GOLD_DIM);
    ImGui::BeginChild("apoio", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    para(T("Koudelka PC is a free, open-source project made for the community. I develop and maintain it "
                             "in my free time. If you enjoy the project and want to support its development, star it on "
                             "GitHub, report the bugs you find or contribute code."));
    ImGui::TextColored(GOLD, "Adso");
    ImGui::Spacing();
    if (big_button("GitHub project", ImVec2(230, 40), false))
        ShellExecuteW(nullptr, L"open", L"https://github.com/Cho1409/koudelka-pc", nullptr, nullptr, SW_SHOWNORMAL);
    ImGui::SameLine();
    if (big_button("Report a bug", ImVec2(190, 40), false))
        ShellExecuteW(nullptr, L"open", L"https://github.com/Cho1409/koudelka-pc/issues", nullptr, nullptr, SW_SHOWNORMAL);
    ImGui::EndChild();
    ImGui::PopStyleColor(2);

    section("The project");
    para(T("Static recompilation of Koudelka (PlayStation, 1999) for PC. The game's code is translated to C "
                             "and compiled on your own PC from your disc: this launcher includes no game data. Fan project, "
                             "non-profit and not affiliated with SNK, Sacnoth or Sony. Koudelka is a trademark of its "
                             "respective owners."));

    section("Versions");
    ImGui::TextColored(MUTED, "%s", T("Launcher"));
    ImGui::SameLine(170);
    ImGui::TextUnformatted(KL_VERSION);
    ImGui::TextColored(MUTED, "%s", T("Game"));
    ImGui::SameLine(170);
    if (fs::exists(game_exe())) {
        std::error_code ec;
        auto t = fs::last_write_time(game_exe(), ec);
        auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            t - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
        time_t tt = std::chrono::system_clock::to_time_t(sys);
        char b[64];
        strftime(b, sizeof b, "%Y-%m-%d %H:%M", localtime(&tt));
        ImGui::Text("%s, %s", game_exe().filename().u8string().c_str(), TF("built on %s", b).c_str());
    } else {
        ImGui::TextColored(BADC, "%s", T("not installed yet"));
    }

    section("Folders and files");
    about_row("Game folder", g_dir);
    about_row("Saves", P("saves"));
    about_row("Discs", P("disc"));
    about_row("Mods", P("mods"));
    about_row("Settings", P("settings.toml"));

    section("Report a problem");
    para(T("If the game crashes or misbehaves, create a report and attach it to an issue on GitHub. It holds the log of "
           "the last session, your settings and memory cards; never the game disc or BIOS."), MUTED);
    if (ImGui::Button(T("Create report"))) {
        g_status.clear();
        fs::path r = make_report();
        if (g_status.empty()) status(TF("Report saved to reports/%s", r.filename().u8string().c_str()));
        open_folder(P("reports"));
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Open game log"))) {
        if (!fs::exists(P("KoudelkaPC_log.txt"))) status(T("No log yet. It is written the next time you play."));
        else if ((INT_PTR)ShellExecuteW(nullptr, L"open", P("KoudelkaPC_log.txt").wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
            open_folder(g_dir);
    }

    section("Credits");
    para(T("Built with psxrecomp and recomp-ui (RetroPortingToolkit), Dear ImGui, SDL3, libchdr and OpenBIOS. "
                             "Inspired by Dino Crisis Modern Edition, Parasite Eve PC and Dragon's Crown Pro PC. Original "
                             "launcher backgrounds. Third-party licenses are in the setup/source folder."));
}

// ---------------------------------------------------------------- instalação
static std::array<std::string, 4> g_inst_discs;
static bool g_inst_cleanup = true;
static bool g_inst_show_form = true;

static std::string pick_disc(const char* title) {
    const char* pats[] = {"*.cue", "*.chd", "*.bin"};
    const char* r = tinyfd_openFileDialog(title, "", 3, pats, T("Disc image (.cue, .chd, .bin)"), 0);
    return r ? std::string(r) : std::string();
}

static std::string mmss(double s) {
    char b[16];
    snprintf(b, sizeof b, "%d:%02d", (int)s / 60, (int)s % 60);
    return b;
}

static void page_install() {
    heading("Install", "Koudelka PC does not include the game. It is recompiled here, on your PC, from your disc.");
    InstallStatus st = install_status();
    if (st.finished && st.ok) {
        g_need_install = false;
        load_all();
        g_page = PG_HOME;
        status(T("Installation complete. Enjoy!"));
        return;
    }
    if (!install_available(g_dir)) {
        ImGui::TextColored(BADC, "%s", T("This folder is missing the installation files (setup folder)."));
        return;
    }
    if (st.running) {
        static const char* steps[] = {"Prepare the discs", "Recompile the game", "Assemble the game folder"};
        for (int i = 0; i < 3; ++i) {
            ImVec4 c = i < st.step ? OKC : i == st.step ? GOLD : MUTED;
            ImGui::TextColored(c, "%s  %s", i < st.step ? T("[done]") : i == st.step ? T("[now]") : "[     ]", T(steps[i]));
        }
        ImGui::Spacing();
        ImGui::ProgressBar(st.progress, ImVec2(-1, 0));
        ImGui::TextUnformatted(st.detail.c_str());
        ImGui::TextColored(MUTED, T("Time: %s. Recompiling takes 5 to 15 minutes; you can leave it running."),
                           mmss(GetTickCount64() / 1000.0 - st.started).c_str());
        ImGui::PushFont(F_small);
        ImGui::BeginChild("log", ImVec2(0, 210), ImGuiChildFlags_Borders);
        size_t from = st.tail.size() > 40 ? st.tail.size() - 40 : 0;
        for (size_t i = from; i < st.tail.size(); ++i) ImGui::TextColored(MUTED, "%s", st.tail[i].c_str());
        ImGui::SetScrollHereY(1.0f);
        ImGui::EndChild();
        ImGui::PopFont();
        if (ImGui::Button(T("Cancel"))) install_cancel();
        return;
    }
    if (st.finished && !st.ok) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.35f, 0.05f, 0.04f, 0.6f));
        ImGui::BeginChild("erro", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        para(st.error.c_str());
        if (ImGui::Button(T("Open the log")))
            ShellExecuteW(nullptr, L"open", P("setup/install.log").wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }
    para(T("Choose the image of disc 1 of your Koudelka (USA, Europe, France, Germany, Italy, Spain or Japan) as .cue, .chd or .bin. "
                             "Discs 2 to 4 are found automatically if they are in the same folder; otherwise, choose each "
                             "one here. The launcher copies the discs to the disc folder, translates the game's code to C "
                             "and compiles everything with the bundled compiler. Nothing is downloaded from the internet."));
    ImGui::Spacing();
    for (int i = 0; i < 4; ++i) {
        ImGui::PushID(i);
        char lbl[128];
        snprintf(lbl, sizeof lbl, i ? T("Disc %d") : T("Disc %d (required)"), i + 1);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(lbl);
        ImGui::SameLine(200);
        std::string shown = g_inst_discs[i].empty() ? std::string(T("(none)")) : fs::u8path(g_inst_discs[i]).filename().u8string();
        ImGui::SetNextItemWidth(380);
        ImGui::BeginDisabled();
        ImGui::InputText("##p", shown.data(), shown.size() + 1, ImGuiInputTextFlags_ReadOnly);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(T("Browse..."))) {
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
            if (ImGui::Button(T("Clear"))) g_inst_discs[i].clear();
        }
        ImGui::PopID();
    }
    if (ImGui::Button(T("Find the discs in a folder..."))) {
        const char* r = tinyfd_selectFolderDialog(T("Folder with the Koudelka discs"), nullptr);
        if (r && *r) {
            DiscScan s = scan_disc_folder(fs::u8path(r));
            for (int i = 0; i < 4; ++i)
                if (!s.found[i].empty()) g_inst_discs[i] = s.found[i].u8string();
            std::string m = s.count ? TF("Found %d of 4 discs of the %s release in this folder.", s.count, kRegions[s.region].name)
                                    : TF("Found %d of 4 discs in this folder.", s.count);
            if (s.ignored) m += " " + TF("%d other disc image(s) ignored (another game or region).", s.ignored);
            status(m);
        }
    }
    ImGui::Spacing();
    ImGui::Checkbox(T("Delete the build tools and temporary files at the end (frees about 1 GB)"), &g_inst_cleanup);
    ImGui::Spacing();
    ImGui::BeginDisabled(g_inst_discs[0].empty());
    if (big_button("Install", ImVec2(240, 56), true)) install_start(g_dir, g_inst_discs, g_inst_cleanup);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(MUTED, "%s", T("Needs about 4 GB free during installation."));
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
    const float row_h = std::min(34.f, (size.y - 64 - ImGui::GetCursorPosY()) /
                                  (g_need_install ? PG_COUNT : PG_COUNT-1) - ImGui::GetStyle().ItemSpacing.y);
    for (int i = 0; i < PG_COUNT; ++i) {
        if (i == PG_INSTALL && !g_need_install) continue;
        bool sel = g_page == i;
        ImGui::BeginDisabled(g_need_install && i != PG_INSTALL && i != PG_ABOUT);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushStyleColor(ImGuiCol_Text, sel ? GOLD : PARCH);
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.35f, 0.06f, 0.05f, 0.75f));
        if (ImGui::Selectable((std::string(T(k_pages[i])) + "###pg" + std::to_string(i)).c_str(), sel, 0, ImVec2(side - 36, row_h))) { g_page = i; g_cap = CAP_NONE; g_hd_refresh = true; }
        ImGui::PopStyleColor(2);
        if (sel) dl->AddRectFilled(ImVec2(p.x - 18, p.y), ImVec2(p.x - 14, p.y + row_h), U(GOLD));
        ImGui::EndDisabled();
    }
    ImGui::PopFont();
    // Idioma, no pé da barra lateral.
    ImGui::SetCursorPosY(size.y - 58);
    ImGui::PushFont(F_small);
    ImGui::TextColored(MUTED, "%s", T("Language"));
    ImGui::PopFont();
    ImGui::SetNextItemWidth(side - 36);
    if (ImGui::BeginCombo("##lang", lang_name(lang_get()))) {
        for (int l = 0; l < LANG_COUNT; ++l)
            if (ImGui::Selectable(lang_name(l), lang_get() == l) && lang_get() != l) {
                lang_set(l);
                g_lini.set("launcher", "language", lang_code(l));
                g_lini.save(P("launcher.ini"));
                g_fonts_dirty = true;
            }
        ImGui::EndCombo();
    }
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
        case PG_HDPACKS: page_hdpacks(); break;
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
    else ImGui::TextColored(MUTED, "Koudelka PC %s%s", g_need_install ? "· " : "", g_need_install ? T("installing") : "");
    const float right = size.x - side, gap = 28, w_quit = 110, w_save = 130, w_play = 200;
    float x = right - 24 - w_play - gap - w_save - gap - w_quit;
    ImGui::SameLine(x);
    ImGui::SetCursorPosY(17);
    if (big_button("Quit", ImVec2(w_quit, 40), false)) { SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q); }
    ImGui::SameLine(x + w_quit + gap);
    ImGui::SetCursorPosY(17);
    ImGui::BeginDisabled(g_need_install);
    if (big_button("Save", ImVec2(w_save, 40), false)) status(save_all() ? T("Settings saved.") : T("Save failed."));
    ImGui::SameLine(x + w_quit + gap + w_save + gap);
    ImGui::SetCursorPosY(11);
    ImGui::BeginDisabled(g_hd.running);
    if (big_button("Play", ImVec2(w_play, 52), true)) launch(g_win);
    ImGui::EndDisabled();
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

    if (argc > 1 && (!strcmp(argv[1], "--build-hd-backgrounds") || !strcmp(argv[1], "--build-hd-movies") ||
                     !strcmp(argv[1], "--install-hd-tool"))) {
        g_lini.load(P("launcher.ini"));
        lang_set(lang_from_code(g_lini.get("launcher", "language")));
        if (strcmp(argv[1], "--install-hd-tool")) load_discs();
        return hd::headless(g_dir, g_discs, argc, argv);
    }

    // Modos do RecompLauncher (recomplauncher.json), sem janela:
    //   --prepare [--disc1=<arquivo> ... --disc4=<arquivo>]   recompila a partir dos discos
    //   --play                                                 abre o jogo direto, sem o launcher
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--prepare")) {
            TextDoc l;
            l.load(P("launcher.ini"));
            lang_set(lang_from_code(unquote(l.get("launcher", "language"))));
            // Caminhos em UTF-8 a partir da linha de comando larga (argv vem na página de código ANSI).
            std::array<std::string, 4> d;
            int wargc = 0;
            LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
            for (int k = 1; wargv && k < wargc; ++k)
                for (int n = 1; n <= 4; ++n) {
                    std::wstring pre = L"--disc" + std::to_wstring(n) + L"=";
                    if (!wcsncmp(wargv[k], pre.c_str(), pre.size()))
                        d[n - 1] = fs::path(wargv[k] + pre.size()).u8string();
                }
            if (wargv) LocalFree(wargv);
            return install_prepare(g_dir, d);
        }
        // --scan-discs <pasta>: mostra no stdout os discos que a página Discos acharia.
        if (!strcmp(argv[i], "--scan-discs") && i + 1 < argc) {
            int wargc = 0;
            LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
            fs::path dir = wargv && i + 1 < wargc ? fs::path(wargv[i + 1]) : fs::path(argv[i + 1]);
            if (wargv) LocalFree(wargv);
            DiscScan s = scan_disc_folder(dir);
            for (int n = 0; n < 4; ++n)
                printf("disc %d: %s\n", n + 1, s.found[n].empty() ? "(missing)" : s.found[n].u8string().c_str());
            printf("found %d, ignored %d, release %s\n", s.count, s.ignored, kRegions[s.region].id);
            fflush(stdout);
            return s.count == 4 ? 0 : 1;
        }
        if (!strcmp(argv[i], "--play")) {
            load_all();
            if (start_game() != 0) return 1;
            WaitForSingleObject(g_proc.hProcess, INFINITE);
            DWORD code = 1;
            GetExitCodeProcess(g_proc.hProcess, &code);
            CloseHandle(g_proc.hProcess);
            CloseHandle(g_proc.hThread);
            return (int)code;
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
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
    {   // idioma: launcher.ini [launcher] language (padrão: inglês); --lang <código> sobrepõe
        TextDoc l;
        l.load(P("launcher.ini"));
        lang_set(lang_from_code(unquote(l.get("launcher", "language"))));
        for (int i = 1; i + 1 < argc; ++i) if (!strcmp(argv[i], "--lang")) lang_set(lang_from_code(argv[i + 1]));
    }
    build_fonts(io);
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
            // Só o disco 1: procura os outros ao lado dele, como a página Instalação.
            if (!d[0].empty() && d[1].empty() && d[2].empty() && d[3].empty()) d = install_guess_discs(d[0]);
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
        if (g_hd.running) update_hd();
        if (g_ra_started) rl_ra_idle();  // sign-in answers arrive here
        if (g_running) {
            if (WaitForSingleObject(g_proc.hProcess, 0) == WAIT_OBJECT_0) {
                CloseHandle(g_proc.hProcess);
                CloseHandle(g_proc.hThread);
                g_running = false;
                scan_cards();
                scan_states();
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
        if (g_fonts_dirty) {  // troca de idioma: refaz o atlas de fontes fora do quadro
            g_fonts_dirty = false;
            build_fonts(io);
            ImGui_ImplOpenGL3_DestroyFontsTexture();
            ImGui_ImplOpenGL3_CreateFontsTexture();
        }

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

    hd::cancel();
    update_hd(true);
    install_shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    return 0;
}
