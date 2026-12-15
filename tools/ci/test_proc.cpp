// Exercita o cancelamento com um filho silencioso que também cria um processo.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../launcher/src/proc.hpp"
#include <cstdio>

int main(int argc, char** argv) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(path) + L"\"";
    if (argc > 1) {
        if (!strcmp(argv[1], "child")) {
            STARTUPINFOW si{};
            si.cb = sizeof si;
            PROCESS_INFORMATION pi{};
            cmd += L" grandchild";
            if (!CreateProcessW(path, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
                return 2;
            printf("%lu\n", pi.dwProcessId);
            fflush(stdout);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        Sleep(8000);
        return 3;
    }
    std::atomic<bool> cancel{false};
    HANDLE grandchild = nullptr;
    int rc = run_process(cmd + L" child", std::filesystem::current_path(), {}, [&](const std::string& line) {
        grandchild = OpenProcess(SYNCHRONIZE, FALSE, std::stoul(line));
        cancel = true;
    }, cancel);
    if (!grandchild) return 4;
    bool killed = WaitForSingleObject(grandchild, 2000) == WAIT_OBJECT_0;
    CloseHandle(grandchild);
    return rc == 1 && killed ? 0 : 5;
}
