#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

namespace {

constexpr std::uint32_t kGta6Timestamp = 1794606036u;
constexpr DWORD kLoadFlags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS;

struct TitleInfo {
    std::uint32_t struct_size;
    std::uint32_t version;
    void* image_base;
    std::uint64_t image_size;
    const wchar_t* exe_path;
};
static_assert(sizeof(TitleInfo) == 32);

using HostedStartFn = std::int32_t(__cdecl*)(const TitleInfo*);

HMODULE g_selfModule = nullptr;
std::wstring g_fakeExePath; // Kept alive for the lifetime of the process.

std::filesystem::path SelfDir() {
    wchar_t buf[MAX_PATH * 4]{};
    const DWORD len = GetModuleFileNameW(g_selfModule, buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0 || len >= std::size(buf)) return {};
    return std::filesystem::path(buf).parent_path();
}

void LogLine(const std::filesystem::path& logPath, const char* msg) {
    if (logPath.empty()) return;
    if (std::FILE* f = _wfopen(logPath.c_str(), L"ab")) {
        std::fputs(msg, f);
        std::fputc('\n', f);
        std::fclose(f);
    }
}

bool TryReadGta6PeHeader(const std::uint8_t* base, std::size_t regionSize, std::uint64_t& outImageSize) {
    if (!base || regionSize < sizeof(IMAGE_DOS_HEADER)) return false;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        if (dos->e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)) ||
            static_cast<std::size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > regionSize) {
            return false;
        }
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
        if (nt->FileHeader.TimeDateStamp != kGta6Timestamp) return false;
        if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
        outImageSize = nt->OptionalHeader.SizeOfImage;
        return outImageSize >= 0x1000000ull; // >= 16 MiB sanity check
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool FindMappedTitleImage(void*& outBase, std::uint64_t& outSize) {
    // 1. Fast path: normal Windows module named game_scarlett_master.exe
    if (HMODULE mod = GetModuleHandleW(L"game_scarlett_master.exe")) {
        const auto* base = reinterpret_cast<const std::uint8_t*>(mod);
        if (TryReadGta6PeHeader(base, 0x2000, outSize)) {
            outBase = const_cast<std::uint8_t*>(base);
            return true;
        }
    }

    // 2. Universal path: scan mapped virtual memory (works for Suspect Native, Suspect Classic, VODKA, LARP).
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    auto addr = reinterpret_cast<std::uintptr_t>(si.lpMinimumApplicationAddress);
    const auto maxAddr = reinterpret_cast<std::uintptr_t>(si.lpMaximumApplicationAddress);

    while (addr < maxAddr) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi)) || mbi.RegionSize == 0) {
            break;
        }
        const auto nextAddr = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        const bool readable =
            mbi.State == MEM_COMMIT &&
            (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0 &&
            (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY)) != 0;

        if (readable && mbi.BaseAddress == mbi.AllocationBase && mbi.RegionSize >= 0x1000) {
            std::uint64_t imgSize = 0;
            if (TryReadGta6PeHeader(static_cast<const std::uint8_t*>(mbi.BaseAddress), mbi.RegionSize, imgSize)) {
                outBase = mbi.BaseAddress;
                outSize = imgSize;
                return true;
            }
        }
        if (nextAddr <= addr) break;
        addr = nextAddr;
    }
    return false;
}

DWORD WINAPI BootstrapThread(LPVOID) {
    const auto rootDir = SelfDir();
    const auto logPath = rootDir / L"p2p_loader.log";
    if (!logPath.empty()) {
        if (std::FILE* f = _wfopen(logPath.c_str(), L"wb")) {
            std::fputs("p2p_loader: starting universal ScriptHook VI bootstrap\n", f);
            std::fclose(f);
        }
    }

    // If a host already started ScriptHook VI (e.g. vodka-coop.exe), do not double-start.
    if (GetModuleHandleW(L"shvi_core.dll") != nullptr) {
        LogLine(logPath, "p2p_loader: shvi_core.dll is already loaded by host; skipping bootstrap");
        return 0;
    }

    const auto shviDir = rootDir / L"shvi";
    const auto coreDll = shviDir / L"shvi_core.dll";
    if (!std::filesystem::exists(coreDll)) {
        LogLine(logPath, "p2p_loader: ERROR missing shvi\\shvi_core.dll beside p2p_loader.dll");
        return 1;
    }

    // Wait up to 120 seconds for the GTA VI title image to be mapped by Suspect / runtime.
    void* imageBase = nullptr;
    std::uint64_t imageSize = 0;
    for (int attempt = 0; attempt < 600; ++attempt) {
        if (FindMappedTitleImage(imageBase, imageSize)) break;
        Sleep(200);
    }

    if (!imageBase) {
        LogLine(logPath, "p2p_loader: ERROR timed out waiting for GTA VI image (timestamp 1794606036)");
        return 1;
    }

    char msg[256];
    std::snprintf(msg, sizeof(msg), "p2p_loader: found GTA VI image base=%p size=0x%llx",
                  imageBase, static_cast<unsigned long long>(imageSize));
    LogLine(logPath, msg);

    SetEnvironmentVariableW(L"VICTORY_SCRIPTHOOK_DIR", rootDir.c_str());

    HMODULE core = LoadLibraryExW(coreDll.c_str(), nullptr, kLoadFlags);
    if (!core) {
        std::snprintf(msg, sizeof(msg), "p2p_loader: ERROR LoadLibraryExW(shvi_core.dll) failed (%lu)",
                      static_cast<unsigned long>(GetLastError()));
        LogLine(logPath, msg);
        return 1;
    }

    const auto entry = reinterpret_cast<HostedStartFn>(GetProcAddress(core, "victory_on_title_mapped"));
    if (!entry) {
        LogLine(logPath, "p2p_loader: ERROR shvi_core.dll missing victory_on_title_mapped export");
        return 1;
    }

    g_fakeExePath = (rootDir / L"game_scarlett_master.exe").wstring();
    TitleInfo info{};
    info.struct_size = sizeof(TitleInfo);
    info.version = 1;
    info.image_base = imageBase;
    info.image_size = imageSize;
    info.exe_path = g_fakeExePath.c_str();

    const std::int32_t rc = entry(&info);
    std::snprintf(msg, sizeof(msg), "p2p_loader: victory_on_title_mapped returned %d", rc);
    LogLine(logPath, msg);
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        g_selfModule = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
        if (HANDLE t = CreateThread(nullptr, 0, &BootstrapThread, nullptr, 0, nullptr)) {
            CloseHandle(t);
        }
    }
    return TRUE;
}
