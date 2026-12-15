#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "proc.hpp"

namespace fs = std::filesystem;

// O launcher é um programa de janela (WIN32): escreve direto no handle herdado.
void console_line(const std::string& s) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!h || h == INVALID_HANDLE_VALUE) return;
    std::string line = s + "\n";
    DWORD n;
    WriteFile(h, line.data(), (DWORD)line.size(), &n, nullptr);
    FlushFileBuffers(h);
}

std::wstring process_environment(const Environment& env) {
    // Bloco de ambiente: o atual com as variáveis pedidas por cima.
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
    return block;
}

// O filho só começa depois de entrar no Job. Fechar o último handle também
// derruba os netos se o launcher sair antes de poder pedir o cancelamento.
int run_process(const std::wstring& cmdline, const fs::path& cwd, const Environment& env,
                const OutputLine& on_line, const std::atomic<bool>& cancel,
                const std::function<void()>& on_wait) {
    if (cancel) return -1;
    std::wstring block = process_environment(env);
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) {
        if (job) CloseHandle(job);
        CloseHandle(rd);
        CloseHandle(wr);
        return -1;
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
                             CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, block.data(),
                             cwd.c_str(), &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(job); CloseHandle(rd); return -1; }
    if (!AssignProcessToJobObject(job, pi.hProcess) || ResumeThread(pi.hThread) == (DWORD)-1)
        TerminateProcess(pi.hProcess, 1);
    ULONGLONG last_wait = GetTickCount64();
    std::string buf;
    char chunk[4096];
    DWORD n;
    for (;;) {
        if (cancel) TerminateJobObject(job, 1);
        if (on_wait && GetTickCount64() - last_wait >= 1000) {
            last_wait = GetTickCount64();
            on_wait();
        }
        DWORD available = 0;
        if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &available, nullptr) || !available) {
            if (WaitForSingleObject(pi.hProcess, 50) != WAIT_OBJECT_0) continue;
            if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &available, nullptr) || !available) break;
        }
        if (!ReadFile(rd, chunk, sizeof chunk, &n, nullptr) || !n) break;
        buf.append(chunk, n);
        size_t pos;
        while ((pos = buf.find_first_of("\r\n")) != std::string::npos) {
            std::string line = buf.substr(0, pos);
            buf.erase(0, pos + 1);
            if (!line.empty() && on_line) on_line(line);
        }
    }
    if (!buf.empty() && on_line) on_line(buf);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(job);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
}
