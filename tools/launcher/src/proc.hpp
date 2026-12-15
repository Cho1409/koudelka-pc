#pragma once
#include <atomic>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

using Environment = std::vector<std::pair<std::wstring, std::wstring>>;
using OutputLine = std::function<void(const std::string&)>;

std::wstring process_environment(const Environment& env);
int run_process(const std::wstring& cmdline, const std::filesystem::path& cwd,
                const Environment& env, const OutputLine& on_line, const std::atomic<bool>& cancel,
                const std::function<void()>& on_wait = {});
void console_line(const std::string& text);
