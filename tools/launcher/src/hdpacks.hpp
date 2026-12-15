#pragma once
#include "store.hpp"

namespace hd {
constexpr const char* package = "psx.enhancement.hd-textures";
constexpr const char* feature = "hd-textures";
constexpr const char* pack = "mods/texture-packs/SLUS-01051";

struct Tool {
    const char *id, *name, *license, *project, *exe;
    const wchar_t* url;
    unsigned bytes;
    const char* sha256;
};

inline constexpr Tool tools[] = {
    {"realesrgan", "Real-ESRGAN ncnn Vulkan", "Real-ESRGAN BSD-3-Clause · ncnn port MIT",
     "https://github.com/xinntao/Real-ESRGAN", "realesrgan-ncnn-vulkan.exe",
     L"https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-windows.zip",
     45474481, "abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d"},
    {"rife", "RIFE ncnn Vulkan", "MIT", "https://github.com/nihui/rife-ncnn-vulkan", "rife-ncnn-vulkan.exe",
     L"https://github.com/nihui/rife-ncnn-vulkan/releases/download/20221029/rife-ncnn-vulkan-20221029-windows.zip",
     431540241, "d8e4d772d26cd8006ef0ad0bc82eb191b53c68677d1ae2f42506d74cbbbea606"},
};

enum class Task { Backgrounds, Movies, Install };
struct Options {
    Task task = Task::Backgrounds;
    int scale = 4, fps = 15, disc = 0;
    std::string model = "x4plus", movie;
    const Tool* tool = nullptr;
};
struct Status {
    bool running = false, failed = false;
    float progress = 0;
    std::string text;
};

bool installed(const fs::path& dir, const Tool& tool);
bool have_pack(const fs::path& dir, bool movies);
std::string estimate(const Options& options, int discs);
void start(const fs::path& dir, const std::vector<std::string>& discs, Options options, bool print_progress = false);
void cancel();
// Conclui a alteração do estado na thread da interface, preservando as edições do jogador.
Status poll(TextDoc& settings, ModState& mods, bool& changed, bool wait = false, int pending_scale = 0);
int headless(const fs::path& dir, const std::vector<std::string>& discs, int argc, char** argv);
} // namespace hd
