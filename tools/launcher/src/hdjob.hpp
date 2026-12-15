#pragma once
#include "hdpacks.hpp"
#include "proc.hpp"
#include <fstream>
#include <stdexcept>

namespace hd {
struct Error : std::runtime_error { using runtime_error::runtime_error; };

struct Work {
    fs::path path;
    explicit Work(const fs::path& parent);
    Work(const Work&) = delete;
    ~Work();
};

void check_path(const fs::path& base, const fs::path& path);
fs::path data_dir(const fs::path& dir);
fs::path find_tool(const fs::path& data, const Tool& tool);

struct Job {
    fs::path dir, data, kd, esr, rife;
    Options options;
    std::ofstream log;
    bool print_progress = false;
    int disc_index = 0, disc_count = 1;
    void check();
    void show(float progress, const std::string& text);
    void report(float progress, const std::string& text);
    void run(const fs::path& cwd, const fs::path& exe, std::initializer_list<fs::path> args,
             const OutputLine& line = {}, const std::function<void()>& on_wait = {});
    // Anda a barra pela quantidade de arquivos que o programa já gravou em folder.
    std::function<void()> watch(const fs::path& folder, int total, float base, float span, const std::string& text);
    void install(const Tool& tool);
    void build(const std::vector<std::string>& discs);
    void upscale(const fs::path& cwd, const fs::path& input, int count, float base, float span, const std::string& text);
    void backgrounds(const fs::path& cwd, const fs::path& source, int disc, const std::string& stamp);
    bool movies(const fs::path& cwd, const fs::path& source, int disc);
    void movie(const fs::path& cwd, const fs::path& source, const std::string& name,
               const std::string& label, float base, float span);
};
} // namespace hd
