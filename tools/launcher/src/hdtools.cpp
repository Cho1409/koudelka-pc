#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <memory>
#include "hdjob.hpp"
#include "lang.hpp"

namespace hd {
fs::path data_dir(const fs::path& dir) {
    wchar_t buf[32768];
    DWORD n = GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", buf, std::size(buf));
    if (n && n < std::size(buf)) return (dir / buf).lexically_normal();
    check_path(dir, dir / "recompdata");
    return dir / "recompdata";
}

fs::path find_tool(const fs::path& data, const Tool& tool) {
    auto root = data / "tools" / tool.id;
    check_path(data, root);
    if (!fs::is_directory(root)) return {};
    for (const auto& e : fs::recursive_directory_iterator(root)) {
        check_path(root, e.path());
        if (e.is_regular_file() && !_wcsicmp(e.path().filename().c_str(), fs::path(tool.exe).c_str()))
            return e.path();
    }
    return {};
}

bool installed(const fs::path& dir, const Tool& tool) {
    try { return !find_tool(data_dir(dir), tool).empty(); }
    catch (const std::exception&) { return false; }
}

namespace {
using Http = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
struct Digest {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    ~Digest() {
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    }
};

void require(bool ok) {
    if (!ok) throw Error(T("Tool download or verification failed."));
}

void download(Job& job, const Tool& tool, HANDLE part) {
    URL_COMPONENTS url{};
    url.dwStructSize = sizeof url;
    url.dwHostNameLength = url.dwUrlPathLength = (DWORD)-1;
    require(WinHttpCrackUrl(tool.url, 0, 0, &url) && url.nScheme == INTERNET_SCHEME_HTTPS);
    std::wstring host(url.lpszHostName, url.dwHostNameLength);
    Http session(WinHttpOpen(L"KoudelkaPC", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                             nullptr, nullptr, 0), WinHttpCloseHandle);
    require(session && WinHttpSetTimeouts(session.get(), 5000, 5000, 10000, 10000));
    Http conn(WinHttpConnect(session.get(), host.c_str(), url.nPort, 0), WinHttpCloseHandle);
    require(!!conn);
    Http req(WinHttpOpenRequest(conn.get(), L"GET", url.lpszUrlPath, nullptr, nullptr, nullptr,
                                WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    // GitHub redireciona o arquivo para outro domínio. Proíbe qualquer salto para HTTP.
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    require(req && WinHttpSetOption(req.get(), WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy));
    require(WinHttpSendRequest(req.get(), nullptr, 0, nullptr, 0, 0, 0) &&
            WinHttpReceiveResponse(req.get(), nullptr));
    DWORD status = 0, len = sizeof status;
    require(WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                nullptr, &status, &len, nullptr) && status == 200);

    BYTE bytes[65536];
    DWORD total = 0, last = 0;
    for (;;) {
        job.check();
        DWORD n, written;
        require(WinHttpReadData(req.get(), bytes, sizeof bytes, &n));
        if (!n) break;
        require(n <= tool.bytes - total && WriteFile(part, bytes, n, &written, nullptr) && written == n);
        total += n;
        if (total - last >= tool.bytes / 200) {
            job.report(0.95f * total / tool.bytes, TF("Downloading %s...", tool.name));
            last = total;
        }
    }
    require(total == tool.bytes && FlushFileBuffers(part));
}

void verify(Job& job, const Tool& tool, HANDLE part) {
    LARGE_INTEGER size;
    require(GetFileSizeEx(part, &size) && size.QuadPart == tool.bytes);
    Digest digest;
    require(BCryptOpenAlgorithmProvider(&digest.alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
            BCryptCreateHash(digest.alg, &digest.hash, nullptr, 0, nullptr, 0, 0) == 0);
    BYTE bytes[65536], sha[32];
    DWORD n;
    for (;;) {
        job.check();
        require(ReadFile(part, bytes, sizeof bytes, &n, nullptr));
        if (!n) break;
        require(BCryptHashData(digest.hash, bytes, n, 0) == 0);
    }
    require(BCryptFinishHash(digest.hash, sha, sizeof sha, 0) == 0);
    char hex[65];
    for (int i = 0; i < 32; ++i) snprintf(hex + 2*i, 3, "%02x", sha[i]);
    require(!_stricmp(hex, tool.sha256));
}
} // namespace

void Job::install(const Tool& tool) {
    if (strlen(tool.sha256) != 64 || strspn(tool.sha256, "0123456789abcdefABCDEF") != 64)
        throw Error(T("Downloads are disabled until the SHA-256 is verified."));
    fs::path root = data / "tools", dest = root / tool.id;
    check_path(data, dest);
    check_path(data, data / "cache");
    require(!fs::exists(dest));
    Work cache(data / "cache");
    Work unpack(root);
    auto part = cache.path / (std::string(tool.id) + ".part");
    report(0, TF("Downloading %s...", tool.name));
    {
        HANDLE file = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        require(file != INVALID_HANDLE_VALUE);
        std::unique_ptr<void, decltype(&CloseHandle)> close(file, CloseHandle);
        download(*this, tool, file);
    }
    // Confere o arquivo em disco e impede a troca ou escrita até o tar terminar.
    HANDLE read = CreateFileW(part.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    require(read != INVALID_HANDLE_VALUE);
    std::unique_ptr<void, decltype(&CloseHandle)> close(read, CloseHandle);
    verify(*this, tool, read);
    report(.96f, T("Extracting tool..."));
    wchar_t sys[MAX_PATH];
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    require(n && n < MAX_PATH);
    auto tar = fs::path(sys) / "tar.exe";
    require(fs::is_regular_file(tar));
    // Verifica a árvore inteira antes da publicação, inclusive as subpastas.
    auto staged = unpack.path / "tools" / tool.id;
    fs::create_directories(staged);
    run(staged, tar, {"-xf", part});
    for (const auto& e : fs::recursive_directory_iterator(staged)) check_path(staged, e.path());
    require(!find_tool(unpack.path, tool).empty());
    check();
    fs::rename(staged, dest);
}
} // namespace hd
