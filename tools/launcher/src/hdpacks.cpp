#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include "hdjob.hpp"
#include "discscan.hpp"
#include "lang.hpp"
#include "stb_image.h"
#include "stb_image_write.h"
#include <algorithm>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

namespace hd {
namespace {
std::thread worker;
std::atomic<bool> cancelled;
std::mutex mutex;
Status state;
Job job;
bool done = false;
HANDLE lock_file = INVALID_HANDLE_VALUE;

bool valid_movie(const std::string& s) {
    return s.size() == 4 && s.compare(0, 2, "SC") == 0 && s.find_first_not_of("0123456789", 2) == s.npos;
}

void require_space(const fs::path& dir, uint64_t bytes) {
    if (fs::space(dir).available < bytes) throw Error(T("Not enough free disk space."));
}

DWORD CALLBACK on_copy(LARGE_INTEGER, LARGE_INTEGER, LARGE_INTEGER, LARGE_INTEGER,
                       DWORD, DWORD, HANDLE, HANDLE, LPVOID) {
    return cancelled ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
}

// A cópia só é necessária entre volumes ou em sistemas sem hard links.
void local_track(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (!(GetFileAttributesW(src.c_str()) & FILE_ATTRIBUTE_READONLY)) {
        fs::create_hard_link(src, dst, ec);
        if (!ec) return;
    }
    require_space(dst.parent_path(), fs::file_size(src));
    if (!CopyFileExW(src.c_str(), dst.c_str(), on_copy, nullptr, nullptr, COPY_FILE_FAIL_IF_EXISTS))
        throw Error(cancelled ? T("Canceled.") : T("Save failed."));
    SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_NORMAL);
}

void save(const TextDoc& doc, const fs::path& path) {
    // Não copia por cima de um arquivo em uso. A troca precisa ser atômica, inclusive para liste.txt.
    Work tmp(path.parent_path());
    auto file = tmp.path / "new";
    std::ofstream f(file, std::ios::binary);
    for (const auto& line : doc.lines) f << line << '\n';
    f.close();
    if (!f || !MoveFileExW(file.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw Error(T("Save failed."));
}

void enable(Job& j, TextDoc& settings, ModState& mods, int pending_scale) {
    check_path(j.dir, j.dir / "mods/state.toml");
    check_path(j.dir, j.dir / "settings.toml");
    mods.set_enabled(package, feature, true);
    mods.set_value(package, feature, "replacements", "true");
    mods.set_value(package, feature, "dump", "false");
    mods.set_value(package, feature, "pack", (j.dir / pack).generic_u8string(), "[feature.resources]");
    if (settings.lines.empty()) settings.lines = {"settings_format = 2", "legacy_builtin_settings_migrated = true", ""};
    settings.set("video", "renderer", quote("opengl"));
    auto resolution = settings.get("video", "internal_resolution");
    // O padrão do runtime é 4x. Nem mesmo um pacote 2x deve reduzi-lo.
    int old = resolution.empty() ? 4 : atoi(resolution.c_str());
    settings.set("video", "internal_resolution", quote(std::to_string(std::max({old, j.options.scale, pending_scale})) + "x"));
    save(settings, j.dir / "settings.toml");
    save(mods.doc, j.dir / "mods/state.toml");
}

std::string frame(int n) {
    char buf[32];
    snprintf(buf, sizeof buf, "%06d.png", n);
    return buf;
}

void verify_image(const fs::path& path, int scale) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    int w, h, channels;
    bool valid = f && stbi_info_from_file(f, &w, &h, &channels) && w == 320*scale && h == 240*scale;
    if (f) fclose(f);
    if (!valid) throw Error(T("Missing or invalid HD image."));
}

void write_png(void* ctx, void* data, int size) {
    static_cast<std::ofstream*>(ctx)->write(static_cast<char*>(data), size);
}

// Média de uma caixa 2x2 em alfa pré-multiplicado. O PNG de saída usa alfa reto.
// O bg-pack usa só o RGB da camada e refaz a máscara/STP com os texels do PS1.
void half(const fs::path& src, const fs::path& dst) {
    int w, h, channels;
    FILE* f = _wfopen(src.c_str(), L"rb");
    if (!f) throw Error(T("Missing or invalid HD image."));
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> pixels(
        stbi_load_from_file(f, &w, &h, &channels, 4), stbi_image_free);
    fclose(f);
    if (!pixels || w != 1280 || h != 960) throw Error(T("Missing or invalid HD image."));
    auto p = pixels.get();
    for (int y = 0; y < h; y += 2) {
        for (int x = 0; x < w; x += 2) {
            auto src = p + (y*w + x)*4;
            auto dst = p + ((y/2)*(w/2) + x/2)*4;
            int a = 0, rgb[3] = {};
            for (int i : {0, 4, w*4, w*4+4}) {
                a += src[i+3];
                for (int c = 0; c < 3; ++c) rgb[c] += src[i+c] * src[i+3];
            }
            for (int c = 0; c < 3; ++c) dst[c] = a ? (rgb[c] + a/2) / a : 0;
            dst[3] = (a + 2) / 4;
        }
    }
    std::ofstream out(dst, std::ios::binary);
    int ok = stbi_write_png_to_func(write_png, &out, w/2, h/2, 4, p, w*2);
    out.close();
    if (!ok || !out) throw Error(T("Save failed."));
}

// Uma camada do kdtool bg-extract. O nome e a ordem seguem bg_layer() em bg_view.c.
struct Layer {
    fs::path name;
    unsigned depth = 8000;
    bool semi = false, light = false;
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> pixels{nullptr, stbi_image_free};
};

std::vector<Layer> load_layers(const fs::path& view) {
    std::ifstream f(view / "view.json", std::ios::binary);
    std::string line;
    std::vector<Layer> layers;
    while (std::getline(f, line)) {
        unsigned group, depth;
        auto semi = line.find("\"semi\":");
        if (semi == line.npos || sscanf(line.c_str(), "{\"group\":%u,\"depth\":%u", &group, &depth) != 2) continue;
        Layer l;
        l.depth = depth;
        l.semi = line[semi + 7] == '1';
        auto blend = line.find("\"blend\":");
        l.light = l.semi && blend != line.npos && line[blend + 8] != '0';  // 0 = média com o fundo, 2 = soma
        l.name = depth == 8000 && !l.semi ? "layer_bg.png" : "layer_" + std::to_string(group) + ".png";
        if (std::any_of(layers.begin(), layers.end(), [&](const Layer& o) { return o.name == l.name; })) continue;
        if (!fs::is_regular_file(view / l.name)) continue;  // só ladrilhos fora do quadro
        int w = 0, h = 0, channels;
        FILE* png = _wfopen((view / l.name).c_str(), L"rb");
        if (png) {
            l.pixels.reset(stbi_load_from_file(png, &w, &h, &channels, 4));
            fclose(png);
        }
        if (!l.pixels || w != 320 || h != 240) throw Error(T("Missing or invalid HD image."));
        layers.push_back(std::move(l));
    }
    return layers;
}

// Cada camada só tem os próprios pixels: o resto é transparente (preto). Ampliada
// assim, a IA muda o tom perto do recorte e aparecem emendas (a porta da primeira
// sala, por exemplo). As partes vazias das camadas opacas recebem a cena montada,
// só para dar contexto: a máscara final do bg-pack vem dos texels do PS1. Os remendos
// animados misturados pela média também são imagem comum (o homem sentado em OMO01010)
// e recebem a cena, sem entrar nela. As luzes somam cor e continuam sobre preto.
void add_context(std::vector<Layer>& layers) {
    std::vector<Layer*> order;
    for (auto& l : layers) if (!l.semi) order.push_back(&l);
    std::stable_sort(order.begin(), order.end(), [](auto* a, auto* b) { return a->depth > b->depth; });
    std::vector<unsigned char> scene(320 * 240 * 4);
    for (auto* l : order)
        for (size_t i = 0; i < scene.size(); i += 4)
            if (l->pixels.get()[i + 3]) memcpy(&scene[i], l->pixels.get() + i, 4);
    for (auto& l : layers)
        for (size_t i = 0; !l.light && i < scene.size(); i += 4) {
            auto p = l.pixels.get() + i;
            if (!p[3]) memcpy(p, &scene[i], 3);
            p[3] = 255;
        }
}

// Previsão para um filme por vez. O espaço dos PNGs depende muito do conteúdo.
struct Budget { uint64_t temp, final; int seconds; };
Budget budget(const Options& opt, int longest, int total) {
    uint64_t pixels = 320 * 240 * opt.scale * opt.scale;
    int sub = opt.fps / 15;
    bool video = opt.model == "realesr-animevideov3";
    uint64_t png = pixels * 2;
    uint64_t peak = png * (sub > 1 ? sub + 1 : 1);
    if (!video && opt.scale == 2) peak = std::max(peak, png * 4);
    return {(240000 + peak) * longest, pixels / 6 * total * sub,
            int(total * ((video ? .06 : .45) + .04 * (sub - 1) * opt.scale / 2))};
}
std::string describe(Budget b) {
    auto mb = [](uint64_t bytes) { return int((bytes + 999999) / 1000000); };
    return TF("Estimate: %d MB temporary, %d MB final, %d min.", mb(b.temp), mb(b.final), std::max(1, (b.seconds+59)/60));
}
} // namespace

std::string estimate(const Options& opt, int discs) {
    // Ordem de grandeza antes da leitura. O cálculo é refinado pela lista de STRs.
    return describe(budget(opt, 4500, 12000 * discs));
}

void check_path(const fs::path& base, const fs::path& path) {
    fs::path p = base;
    auto rel = path.lexically_relative(base);
    if (rel.empty()) throw Error(T("Unsafe output path."));
    for (const auto& component : rel) {
        if (component == "..") throw Error(T("Unsafe output path."));
        p /= component;
        DWORD attrs = GetFileAttributesW(p.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
            throw Error(T("Unsafe output path."));
    }
}

Work::Work(const fs::path& parent) {
    fs::create_directories(parent);
    for (;;) {
        GUID id;
        if (FAILED(CoCreateGuid(&id))) throw Error(T("Save failed."));
        wchar_t name[40];
        StringFromGUID2(id, name, 40);
        // Nomes curtos deixam espaço para os nomes longos dos uploads no MAX_PATH.
        path = parent / (L"hd-" + std::wstring(name + 1, 13));
        if (fs::create_directory(path)) break;
    }
}
Work::~Work() {
    // Nunca reutiliza nem apaga uma pasta de trabalho preexistente.
    std::error_code ec;
    fs::remove_all(path, ec);
}

bool have_pack(const fs::path& dir, bool movies) {
    try {
        if (movies) {
            TextDoc list;
            list.load(dir / "fmv_hd/liste.txt");
            for (auto& s : list.lines)
                if (valid_movie(s) && fs::is_regular_file(dir / "fmv_hd" / s / "index.bin")) return true;
        } else {
            for (const auto& e : fs::directory_iterator(dir / pack / "replacements"))
                if (e.path().extension() == ".png" && e.is_regular_file()) return true;
        }
    } catch (const std::exception&) {}
    return false;
}

void Job::check() {
    if (cancelled) throw Error(T("Canceled."));
}

void Job::report(float progress, const std::string& text) {
    check();
    log << text << std::endl;
    show(progress, text);
}

// Também é chamada enquanto um programa roda: não pode lançar exceção.
void Job::show(float progress, const std::string& text) {
    float overall = (disc_index + progress) / disc_count;
    if (print_progress) {
        char value[32];
        snprintf(value, sizeof value, "progress %.3f ", overall);
        console_line(value + text);
    }
    std::lock_guard<std::mutex> guard(mutex);
    state.progress = overall;
    state.text = text;
}

std::function<void()> Job::watch(const fs::path& folder, int total, float base, float span, const std::string& text) {
    return [=, last = 0]() mutable {
        int n = 0;
        std::error_code ec;
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) ++n;
        if (n == last) return;
        last = n;
        std::string count = std::to_string(n) + (total ? "/" + std::to_string(total) : "");
        show(base + (total ? span * std::min(n, total) / total : 0), text + " " + count);
    };
}

void Job::run(const fs::path& cwd, const fs::path& exe, std::initializer_list<fs::path> args,
              const OutputLine& line, const std::function<void()>& on_wait) {
    check();
    std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    for (const auto& arg : args) cmd += L" \"" + arg.wstring() + L"\"";
    log << fs::path(cmd).u8string() << std::endl;
    int code = run_process(cmd, cwd, {}, [&](const std::string& s) {
        log << s << '\n';
        if (line) line(s);
    }, cancelled, on_wait);
    check();
    if (code) throw Error(TF("%s failed (code %d). See setup/hdpacks.log.", exe.filename().u8string().c_str(), code));
}

void Job::upscale(const fs::path& cwd, const fs::path& input, int count, float base, float span,
                  const std::string& text) {
    report(base, text);
    bool video = options.model == "realesr-animevideov3";
    int factor = video ? options.scale : 4;
    std::string model = video ? options.model : "realesrgan-" + options.model;
    fs::create_directory(cwd / "scaled");
    run(cwd, esr, {"-i", input, "-o", "scaled", "-n", model, "-s", std::to_string(factor), "-f", "png"},
        {}, watch(cwd / "scaled", count, base, span, text));
    fs::create_directory(cwd / "hd");
    for (int i = 0; i < count; ++i) {
        check();
        auto src = cwd / "scaled" / frame(i);
        auto dst = cwd / "hd" / frame(i);
        // Algumas versões acrescentam a extensão de saída ao nome inteiro.
        if (!fs::exists(src)) src += ".png";
        verify_image(src, factor);
        if (factor == options.scale) fs::rename(src, dst);
        else {
            half(src, dst);
            fs::remove(src);
        }
    }
}

void Job::backgrounds(const fs::path& cwd, const fs::path& source, int disc, const std::string& stamp) {
    auto output = dir / pack / "replacements";
    check_path(dir, output);
    fs::create_directories(output);
    std::string prefix = TF("Disc %d", disc) + " · ";
    report(0, prefix + T("Extracting backgrounds..."));
    run(cwd, kd, {"bg-extract", source, "views"}, {},
        watch(cwd / "views", 0, 0, 0, prefix + T("Extracting backgrounds...")));
    std::vector<fs::path> views;
    for (const auto& e : fs::directory_iterator(cwd / "views"))
        if (e.is_directory()) views.push_back(e.path());
    std::sort(views.begin(), views.end());
    int total = (int)views.size();
    if (!total) throw Error(T("Missing or invalid HD image."));

    // Os uploads são identificados por hash e podem se repetir em várias vistas
    // e discos. Ao mudar de modelo/escala, invalida os lotes de todos os discos.
    auto resume = dir / "setup/hd-backgrounds";
    check_path(dir, resume);
    fs::create_directories(resume);
    TextDoc generation;
    std::string key = "ctx2 " + options.model + " " + std::to_string(options.scale);
    check_path(dir, resume / "options");
    generation.load(resume / "options");
    if (generation.lines.size() != 2 || generation.lines[0] != key) {
        generation.lines = {key, cwd.filename().u8string()};
        save(generation, resume / "options");
    }
    constexpr int batch = 24;
    for (int begin = 0; begin < total; begin += batch) {
        int end = std::min(total, begin + batch);
        auto marker = resume / (std::to_string(disc) + "-" + std::to_string(begin) + ".txt");
        std::string tag = generation.lines[1] + " " + stamp + " " + std::to_string(total);
        TextDoc saved;
        check_path(dir, marker);
        bool ready = saved.load(marker) && saved.lines.size() > 1 && saved.lines.front() == tag;
        for (size_t i = 1; ready && i < saved.lines.size(); ++i) {
            auto name = fs::u8path(saved.lines[i]);
            ready = name == name.filename() && fs::is_regular_file(output / name);
        }
        std::string label = prefix + TF("View %d of %d", end, total);
        if (ready) {
            report(float(end)/total, label + " · " + T("Already built"));
            continue;
        }
        Work work(cwd);
        auto w = work.path;
        for (auto folder : {"raw", "input", "upscaled"}) fs::create_directory(w / folder);
        std::vector<fs::path> layers;
        for (int i = begin; i < end; ++i) {
            check();
            auto view = views[i].filename();
            fs::rename(views[i], w / "raw" / view);
            if (options.model == "simple") continue;
            fs::create_directory(w / "upscaled" / view);
            auto images = load_layers(w / "raw" / view);
            add_context(images);
            for (auto& image : images) {
                std::ofstream out(w / "input" / frame((int)layers.size()), std::ios::binary);
                int ok = stbi_write_png_to_func(write_png, &out, 320, 240, 4, image.pixels.get(), 320*4);
                out.close();
                if (!ok || !out) throw Error(T("Save failed."));
                layers.push_back(view / image.name);
            }
        }
        if (!layers.empty()) {
            upscale(w, "input", (int)layers.size(), float(begin)/total, .7f*(end-begin)/total,
                    prefix + TF("View %d of %d", begin+1, total) + " · " + T("Upscaling..."));
            for (int i = 0; i < (int)layers.size(); ++i)
                fs::rename(w / "hd" / frame(i), w / "upscaled" / layers[i]);
        }
        report((begin + .8f*(end-begin))/total, label + " · " + T("Packing..."));
        run(w, kd, {"bg-pack", "raw", "upscaled", "out", "--scale", std::to_string(options.scale)});
        saved.lines = {tag};
        // Só publica PNGs completos. Uma interrupção antes da marca refaz o lote inteiro.
        for (auto& e : fs::directory_iterator(w / "out")) {
            auto name = e.path().filename();
            check_path(dir, output / name);
            fs::rename(e.path(), output / name);
            saved.lines.push_back(name.u8string());
        }
        if (saved.lines.size() < 2) throw Error(T("Missing or invalid HD image."));
        save(saved, marker);
    }
}

namespace {
// kpc2: quadros extraídos com deblocking e cor interpolada (kdtool fmv-extract).
// cuts: os quadros criados entre duas cenas repetem o último da cena que termina.
std::string movie_key(const Options& opt) {
    return "kpc2 " + opt.model + " " + std::to_string(opt.scale) + " " + std::to_string(opt.fps) +
           (opt.fps > 15 ? " cuts" : "");
}

// Luma do quadro original em células de 8x8.
std::vector<int> thumbnail(const fs::path& png) {
    int w = 0, h = 0, channels;
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> p(nullptr, stbi_image_free);
    if (FILE* f = _wfopen(png.c_str(), L"rb")) {
        p.reset(stbi_load_from_file(f, &w, &h, &channels, 1));
        fclose(f);
    }
    if (!p || w != 320 || h != 240) throw Error(T("Missing or invalid HD image."));
    std::vector<int> cells(40 * 30);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) cells[y/8*40 + x/8] += p.get()[y*w + x];
    return cells;
}

// cut[i]: a cena muda entre os quadros i e i + 1. O salto precisa ser grande e se
// destacar dos dois pares de cada lado: em movimento rápido e em fades a diferença
// alta se repete nos vizinhos. Limiares medidos em 10 filmes (docs/DEVELOPMENT.md).
std::vector<bool> scene_cuts(const std::vector<double>& diff) {
    int n = (int)diff.size();
    std::vector<bool> cut(n);
    for (int i = 0; i < n; ++i) {
        double around = 0;
        for (int j = std::max(0, i - 2); j < std::min(n, i + 3); ++j)
            if (j != i) around = std::max(around, diff[j]);
        cut[i] = diff[i] > 8 && diff[i] > 1.45 * (around + 1);
    }
    return cut;
}

bool complete(const fs::path& root, const std::string& name, const Options& opt) {
    TextDoc marker;
    auto path = root / name;
    if (!marker.load(path / "hdpack.txt") || marker.lines.size() != 2 ||
        marker.lines[0] != movie_key(opt) || !fs::is_regular_file(path / "index.bin")) return false;
    int count = atoi(marker.lines[1].c_str());
    if (count <= 0 || count > 1000000) return false;
    for (int i = 0; i < count; ++i) {
        if (cancelled) throw Error(T("Canceled."));
        if (!fs::is_regular_file(path / "frames" / fs::path(frame(i)).replace_extension(".jpg"))) return false;
    }
    return true;
}

void list_movie(const fs::path& root, const std::string& name, bool include) {
    auto path = root / "liste.txt";
    TextDoc doc;
    if (fs::exists(path) && !doc.load(path)) throw Error(T("Save failed."));
    auto& lines = doc.lines;
    bool listed = std::find(lines.begin(), lines.end(), name) != lines.end();
    if (listed == include) return;
    if (include) lines.push_back(name);
    else lines.erase(std::remove(lines.begin(), lines.end(), name), lines.end());
    save(doc, path);
}
} // namespace

void Job::movie(const fs::path& cwd, const fs::path& source, const std::string& name,
                const std::string& label, float base, float span) {
    Work work(cwd);
    auto w = work.path;
    report(base, label + T("Extracting frames..."));
    auto raw = fs::path("raw") / name;
    run(w, kd, {"fmv-extract", source.is_absolute() ? source : fs::path("..") / source, "raw", "--movie", name});
    int count = 0;
    for (auto& e : fs::directory_iterator(w / raw / "frames"))
        if (e.path().extension() == ".png") ++count;
    if (!count) throw Error(T("Missing or invalid HD image."));
    Budget b = budget(options, count, count);
    require_space(dir, b.temp + b.final);
    upscale(w, raw / "frames", count, base + .08f * span, .45f * span, label + T("Upscaling..."));
    int sub = options.fps / 15;
    if (sub > 1) {
        report(base + .55f * span, label + T("Interpolating frames..."));
        fs::create_directory(w / "rife");
        run(w, rife, {"-i", "hd", "-o", "rife", "-m", "rife-v4.6", "-n", std::to_string(count*sub),
                      "-f", "%08d.png"}, {},
            watch(w / "rife", count*sub, base + .55f * span, .28f * span, label + T("Interpolating frames...")));
        fs::create_directory(w / "interpolated");
        // RIFE escreve o instante i * count / numframe no arquivo i + 1.
        for (int i = 0; i < count * sub; ++i) {
            check();
            char png[32];
            snprintf(png, sizeof png, "%08d.png", i + 1);
            verify_image(w / "rife" / png, options.scale);
            fs::rename(w / "rife" / png, w / "interpolated" / frame(i));
        }
        // O RIFE não reconhece cortes e mistura as duas cenas. Segura a primeira.
        std::vector<double> diff;
        auto last = thumbnail(w / raw / "frames" / frame(0));
        for (int i = 1; i < count; ++i) {
            check();
            auto next = thumbnail(w / raw / "frames" / frame(i));
            double sum = 0;
            for (size_t c = 0; c < next.size(); ++c) sum += std::abs(next[c] - last[c]);
            diff.push_back(sum / (320 * 240));
            last = std::move(next);
        }
        auto cuts = scene_cuts(diff);
        for (size_t i = 0; i < cuts.size(); ++i)
            for (int k = 1; cuts[i] && k < sub; ++k) {
                check();
                fs::copy_file(w / "interpolated" / frame(int(i) * sub), w / "interpolated" / frame(int(i) * sub + k),
                              fs::copy_options::overwrite_existing);
            }
    }
    report(base + .85f * span, label + T("Packing..."));
    run(w, kd, {"fmv-pack", raw, sub > 1 ? "interpolated" : "hd", "out", "--sub", std::to_string(sub)});
    auto root = dir / "fmv_hd", dest = root / name, staged = w / "out" / name;
    save(TextDoc{{movie_key(options), std::to_string(count*sub)}}, staged / "hdpack.txt");
    check();
    // O liste.txt do kdtool fica na área temporária. Deslista a versão antiga
    // antes da troca e só registra a nova depois de mover a pasta completa.
    fs::path backup;
    bool ours = false;
    if (fs::exists(dest)) {
        TextDoc old;
        check_path(dir, dest / "hdpack.txt");
        ours = old.load(dest / "hdpack.txt") && old.lines.size() == 2 &&
               (old.lines[0].rfind("kpc1 ", 0) == 0 || old.lines[0].rfind("kpc2 ", 0) == 0);
        // Conserva pacotes manuais e arquivos extras que o jogador pôs na pasta.
        if (ours) {
            for (const auto& e : fs::recursive_directory_iterator(dest)) {
                check();
                check_path(dest, e.path());
                auto rel = e.path().lexically_relative(dest);
                if (rel == "frames" || rel == "index.bin" || rel == "hdpack.txt") continue;
                auto stem = rel.stem().u8string();
                if (rel.parent_path() != "frames" || !e.is_regular_file() || rel.extension() != ".jpg" ||
                    stem.size() != 6 || stem.find_first_not_of("0123456789") != stem.npos) {
                    ours = false;
                    break;
                }
            }
        }
        backup = root / (name + "-" + w.filename().u8string());
    }
    check();
    list_movie(root, name, false);
    if (!backup.empty()) fs::rename(dest, backup);
    try {
        fs::rename(staged, dest);
    } catch (...) {
        if (!backup.empty()) fs::rename(backup, dest);
        throw;
    }
    list_movie(root, name, true);
    if (ours) fs::rename(backup, w / "old");
}

bool Job::movies(const fs::path& cwd, const fs::path& source, int disc) {
    auto root = dir / "fmv_hd";
    check_path(dir, root / "liste.txt");
    fs::create_directories(root);
    auto bin = (cwd / source).lexically_normal();
    if (!_wcsicmp(source.extension().c_str(), L".cue")) bin = cue_data_track(bin);
    // ls usa fopen ANSI. O primeiro BIN é um link local ou uma cópia temporária.
    auto local = cwd / "track.bin";
    if (bin.parent_path() == cwd) local = bin;
    else local_track(bin, local);
    struct Movie { std::string name; int frames; bool ready; };
    std::vector<Movie> titles;
    std::string prefix = TF("Disc %d", disc) + " · ";
    report(0, prefix + T("Listing movies..."));
    run(cwd, kd, {"ls", local.filename(), "/MOVIE"}, [&](const std::string& line) {
        std::istringstream in(line);
        std::string type, lba, file;
        unsigned size, sector;
        if (!(in >> type >> size >> lba >> sector >> file) || type != "-" || lba != "lba") return;
        if (file.rfind("/MOVIE/", 0) != 0) return;
        auto dot = file.find_last_of('.');
        if (dot == file.npos || _stricmp(file.c_str() + dot, ".str")) return;
        auto name = file.substr(7, dot - 7);
        if (!valid_movie(name) ||
            (!options.movie.empty() && name != options.movie)) return;
        // 150 setores/s a 15 fps.
        titles.push_back({name, int(size / 20480) + 1, false});
    });
    int n = (int)titles.size();
    if (!n) return false;
    int total = 0, longest = 0;
    for (auto& title : titles) {
        check_path(dir, root / title.name / "frames");
        title.ready = complete(root, title.name, options);
        if (!title.ready) {
            total += title.frames;
            longest = std::max(longest, title.frames);
        }
    }
    if (total) {
        auto b = budget(options, longest, total);
        report(0, prefix + describe(b));
        require_space(dir, b.temp + b.final);
    }
    for (int i = 0; i < n; ++i) {
        const auto& name = titles[i].name;
        std::string label = prefix + TF("Movie %d of %d", i+1, n) + " · " + name + " · ";
        if (titles[i].ready) {
            list_movie(root, name, true);
            report(float(i+1)/n, label + T("Already built"));
            continue;
        }
        movie(cwd, source, name, label, float(i)/n, 1.f/n);
    }
    return true;
}

void Job::build(const std::vector<std::string>& discs) {
    for (auto& p : {dir / "setup/kdtool.exe", dir / "kdtool.exe", dir.parent_path() / "kdtool/kdtool.exe"})
        if (fs::is_regular_file(p)) { kd = p; break; }
    if (kd.empty()) throw Error(T("kdtool.exe was not found."));
    if (options.model != "simple") {
        esr = find_tool(data, tools[0]);
        if (esr.empty()) throw Error(TF("%s is not installed.", tools[0].name));
    }
    if (options.fps > 15) {
        rife = find_tool(data, tools[1]);
        if (rife.empty()) throw Error(TF("%s is not installed.", tools[1].name));
    }
    std::vector<std::pair<int, fs::path>> selected;
    for (int i = 0; i < (int)discs.size() && i < 4; ++i) {
        if (options.disc && i+1 != options.disc) continue;
        auto image = dir / fs::u8path(discs[i]);
        if (!fs::is_regular_file(image)) continue;
        selected.emplace_back(i + 1, image);
    }
    if (selected.empty()) throw Error(T("No discs found. Check the Discs page."));
    // Os filmes PAL (Europe, France, Germany, Italy, Spain) são 320x256 a
    // 12,5 fps; o kdtool e o pacote fmv_hd só tratam 320x240 a 15 fps por ora.
    if (options.task == Task::Movies) {
        const int region = region_by_serial(disc_serial(selected.front().second));
        if (region >= 1 && region <= 5)
            throw Error(T("HD movies are not available for the European releases yet. HD backgrounds work."));
    }
    disc_count = (int)selected.size();
    bool matched = false;
    for (const auto& [number, image] : selected) {
        check();
        Work work(dir / "setup");
        auto cwd = work.path;
        auto ext = image.extension();
        bool chd = !_wcsicmp(ext.c_str(), L".chd"), cue = !_wcsicmp(ext.c_str(), L".cue");
        auto track = cue ? cue_data_track(image) : image;
        auto stamp = std::to_string(fs::file_size(track)) + " " +
                     std::to_string((long long)fs::last_write_time(track).time_since_epoch().count());
        fs::path source = image.lexically_relative(cwd);
        if (source.empty()) source = image;
        // bg-extract e fmv-extract leem a linha de comando larga. Para a libchdr
        // e tocue, que usam fopen ANSI, garante um nome local só com ASCII.
        if (chd) {
            source = "disc.chd";
            local_track(image, cwd / source);
        }
        if (options.task == Task::Backgrounds) {
            backgrounds(cwd, source, number, stamp);
        } else {
            if (chd) {
                require_space(dir, 900000000);
                report(0, TF("Converting disc %d (CHD)...", number));
                run(cwd, kd, {"tocue", source, "disc.cue"});
                source = "disc.cue";
            }
            matched |= movies(cwd, source, number);
            if (matched && !options.movie.empty()) break;
        }
        ++disc_index;
    }
    if (options.task == Task::Movies && !matched) throw Error(T("No matching movies found."));
}

namespace {
std::string failure(const std::exception& e) {
    if (dynamic_cast<const Error*>(&e)) return e.what();
    if (job.log) job.log << e.what() << std::endl;
    return T("HD pack operation failed. See setup/hdpacks.log.");
}

// Sobras de um launcher encerrado à força. Só o nome exato criado por Work conta
// (hd- + 13 caracteres do GUID), e só com o hdpacks.lock na mão.
void clean_leftovers(const fs::path& parent) {
    std::vector<fs::path> old;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(parent, ec)) {
        auto name = e.path().filename().u8string();
        if (name.size() != 16 || name.compare(0, 3, "hd-") || name[11] != '-') continue;
        if (name.find_first_not_of("0123456789ABCDEF-", 3) != name.npos) continue;
        if (e.is_directory(ec) && !e.is_symlink(ec)) old.push_back(e.path());
    }
    for (const auto& p : old) fs::remove_all(p, ec);
}

void execute(std::vector<std::string> discs) {
    std::string error;
    try {
        job.data = data_dir(job.dir);
        auto setup = job.dir / "setup";
        check_path(job.dir, setup / "hdpacks.log");
        check_path(job.dir, setup / "hdpacks.lock");
        fs::create_directories(setup);
        lock_file = CreateFileW((setup / "hdpacks.lock").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (lock_file == INVALID_HANDLE_VALUE) throw Error(T("Another HD pack job is running."));
        job.log.open(setup / "hdpacks.log", std::ios::trunc);
        if (!job.log) throw Error(T("Save failed."));
        clean_leftovers(setup);
        if (job.options.task == Task::Install) job.install(*job.options.tool);
        else job.build(discs);
    } catch (const std::exception& e) { error = failure(e); }
    std::lock_guard<std::mutex> guard(mutex);
    state.failed = !error.empty();
    if (state.failed) state.text = error;
    done = true;
}
} // namespace

void start(const fs::path& dir, const std::vector<std::string>& discs, Options options, bool print_progress) {
    if (worker.joinable()) return;
    cancelled = done = false;
    job = Job{};
    job.dir = dir;
    job.options = options;
    job.print_progress = print_progress;
    state = {true, false, 0, T("Preparing...")};
    worker = std::thread(execute, discs);
}

void cancel() { cancelled = true; }

Status poll(TextDoc& settings, ModState& mods, bool& changed, bool wait, int pending_scale) {
    changed = false;
    if (!worker.joinable()) return state;
    if (!wait) {
        std::lock_guard<std::mutex> guard(mutex);
        if (!done) return state;
    }
    worker.join();
    state.running = false;
    if (!state.failed) {
        state.progress = 1;
        state.text = T("Ready.");
        if (job.options.task == Task::Backgrounds) {
            try {
                TextDoc next = settings;
                ModState next_mods = mods;
                enable(job, next, next_mods, pending_scale);
                settings = std::move(next);
                mods = std::move(next_mods);
                changed = true;
                state.text = T("HD backgrounds enabled. OpenGL is on and internal resolution is at least the pack scale.");
            } catch (const std::exception& e) {
                state.failed = true;
                state.text = failure(e);
            }
        } else if (job.options.task == Task::Movies) state.text = T("Movie pack ready. Use OpenGL for HD movies.");
    }
    if (job.log) job.log << state.text << std::endl;
    job.log.close();
    if (lock_file != INVALID_HANDLE_VALUE) CloseHandle(lock_file);
    lock_file = INVALID_HANDLE_VALUE;
    return state;
}

static bool parse(Options& opt, int argc, char** argv) {
    std::string command = argv[1];
    if (command == "--install-hd-tool") {
        if (argc != 3) return false;
        opt.task = Task::Install;
        for (auto& tool : tools) if (argv[2] == std::string(tool.id)) opt.tool = &tool;
        return opt.tool != nullptr;
    }
    bool movie = command == "--build-hd-movies";
    if (movie) {
        opt.task = Task::Movies;
        opt.model = "realesr-animevideov3";
    } else if (command != "--build-hd-backgrounds") return false;
    for (int i = 2; i < argc; i += 2) {
        if (i+1 >= argc) return false;
        std::string key = argv[i], v = argv[i+1];
        if (key == "--scale" && (v == "2" || v == "4")) opt.scale = atoi(v.c_str());
        else if (key == "--disc" && v.size() == 1 && v[0] >= '1' && v[0] <= '4') opt.disc = v[0]-'0';
        else if (movie && key == "--fps" && (v == "15" || v == "30" || v == "60")) opt.fps = atoi(v.c_str());
        else if (movie && key == "--movie" && valid_movie(v)) opt.movie = v;
        else if (key == "--upscaler" && (v == "x4plus" || v == "x4plus-anime" ||
                 (movie ? v == "realesr-animevideov3" : v == "simple"))) opt.model = v;
        else return false;
    }
    return true;
}

int headless(const fs::path& dir, const std::vector<std::string>& discs, int argc, char** argv) {
    Options options;
    if (!parse(options, argc, argv)) {
        console_line(T("Invalid HD pack arguments."));
        return 1;
    }
    TextDoc settings;
    ModState mods;
    settings.load(dir / "settings.toml");
    mods.doc.load(dir / "mods/state.toml");
    console_line("progress 0 " + std::string(T("Preparing...")));
    start(dir, discs, options, true);
    bool changed;
    auto result = poll(settings, mods, changed, true);
    console_line(result.failed ? result.text : "progress 1 " + result.text);
    return result.failed ? 1 : 0;
}
} // namespace hd
