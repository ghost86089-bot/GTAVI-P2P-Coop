// GTA VI build 1794606036 real per-ped clothing, hair, piercings, tattoos & wardrobe engine bridge.
// Patterns and metaped layout verified against build 1.0.2.1 (PE timestamp 1794606036),
// adapted from MIT-licensed ViceHook (0x000NULL/vicehook, Copyright (c) 2026 Ethan Aldrich).

#include "coop_wardrobe.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_set>

namespace coop_wardrobe {
namespace {

constexpr std::uint32_t kGta6Timestamp = 1794606036u;

// Verified build 1.0.2.1 (1794606036) RVAs — checked in O(1) before falling back to .text scan.
constexpr std::uint64_t kRvaEntityRef          = 0x526E340ull;
constexpr std::uint64_t kRvaMetaped            = 0x0FE83B0ull;
constexpr std::uint64_t kRvaMetapedRemove      = 0x27AB720ull;
constexpr std::uint64_t kRvaMetapedRemoveItem  = 0x19E50C0ull;
constexpr std::uint64_t kRvaItemKey            = 0x1A67930ull;
constexpr std::uint64_t kRvaAssetResident      = 0x19E4DD0ull;
constexpr std::uint64_t kRvaAssetRequest       = 0x07A0E80ull;
constexpr std::uint64_t kRvaLocalInventory     = 0x2EDE700ull;
constexpr std::uint64_t kRvaOutfitRequest      = 0x27993D0ull;

// Metaped appearance component offsets (build 1.0.2.1).
constexpr std::uint32_t kEcsOff      = 0x9C;
constexpr std::uint32_t kCountOff    = 0x160;
constexpr std::uint32_t kBlocksOff   = 0x168;
constexpr std::uint32_t kEntrySize   = 0x28;
constexpr std::uint32_t kItemOff     = 0x50;
constexpr std::uint32_t kCatOff      = 0x54;
constexpr std::uint32_t kRecordOff   = 0x08;
constexpr std::uint32_t kRecordScan  = 0x40;
constexpr std::uint32_t kModelOff    = 0x20;
constexpr std::uint32_t kGenderOff   = 0x264;
constexpr std::uint32_t kGenderOther = 0xF6A70676u;
constexpr std::uint32_t kMaxPieces   = 512;

struct Delegate {
    const void* ctx;
    std::uint64_t invoke;
    std::uint64_t copy;
    std::uint64_t destroy;
};
static_assert(sizeof(Delegate) == 32);

struct CategorySlice {
    const std::uint32_t* categories;
    std::uint32_t count;
    std::uint32_t reserved;
};

struct ResolvedAddrs {
    bool initialized = false;
    std::uint8_t* imageBase = nullptr;
    std::uint64_t imageSize = 0;
    std::uint8_t* entityRef = nullptr;
    std::uint8_t* metaped = nullptr;
    std::uint8_t* metapedRemove = nullptr;
    std::uint8_t* metapedRemoveItem = nullptr;
    std::uint8_t* itemKey = nullptr;
    std::uint8_t* assetResident = nullptr;
    std::uint8_t* assetRequest = nullptr;
    std::uint8_t* localInventory = nullptr;
    std::uint8_t* outfitRequest = nullptr;
};

ResolvedAddrs g_addrs{};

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
        return outImageSize >= 0x1000000ull;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool FindGta6Image(std::uint8_t*& outBase, std::uint64_t& outSize) {
    if (HMODULE mod = GetModuleHandleW(L"game_scarlett_master.exe")) {
        const auto* base = reinterpret_cast<const std::uint8_t*>(mod);
        if (TryReadGta6PeHeader(base, 0x2000, outSize)) {
            outBase = const_cast<std::uint8_t*>(base);
            return true;
        }
    }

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
            (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                            PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY)) != 0;

        if (readable && mbi.BaseAddress == mbi.AllocationBase && mbi.RegionSize >= 0x1000) {
            std::uint64_t imgSize = 0;
            if (TryReadGta6PeHeader(static_cast<const std::uint8_t*>(mbi.BaseAddress), mbi.RegionSize, imgSize)) {
                outBase = static_cast<std::uint8_t*>(mbi.BaseAddress);
                outSize = imgSize;
                return true;
            }
        }
        if (nextAddr <= addr) break;
        addr = nextAddr;
    }
    return false;
}

struct BytePattern {
    std::uint8_t bytes[96]{};
    std::uint8_t mask[96]{};
    std::size_t len = 0;
};

BytePattern ParsePattern(const char* hex) {
    BytePattern p{};
    const char* s = hex;
    while (*s && p.len < sizeof(p.bytes)) {
        while (*s == ' ') ++s;
        if (!*s) break;
        if (*s == '?') {
            p.bytes[p.len] = 0;
            p.mask[p.len] = 0;
            ++p.len;
            ++s;
            if (*s == '?') ++s;
            continue;
        }
        auto hexVal = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return -1;
        };
        const int hi = hexVal(s[0]);
        const int lo = s[1] ? hexVal(s[1]) : -1;
        if (hi < 0 || lo < 0) break;
        p.bytes[p.len] = static_cast<std::uint8_t>((hi << 4) | lo);
        p.mask[p.len] = 1;
        ++p.len;
        s += 2;
    }
    return p;
}

bool MatchAtGuarded(const std::uint8_t* ptr, const BytePattern* pat) {
    __try {
        for (std::size_t i = 0; i < pat->len; ++i) {
            if (pat->mask[i] && ptr[i] != pat->bytes[i]) return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::uint8_t* ScanRegionGuarded(std::uint8_t* start, std::size_t size, const BytePattern* pat) {
    if (!start || size < pat->len || pat->len == 0) return nullptr;
    __try {
        const std::uint8_t first = pat->bytes[0];
        const bool checkFirst = pat->mask[0] != 0;
        const std::size_t limit = size - pat->len;
        for (std::size_t i = 0; i <= limit; ++i) {
            if (checkFirst && start[i] != first) continue;
            bool ok = true;
            for (std::size_t j = 1; j < pat->len; ++j) {
                if (pat->mask[j] && start[i + j] != pat->bytes[j]) {
                    ok = false;
                    break;
                }
            }
            if (ok) return start + i;
        }
        return nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

std::uint8_t* ResolvePattern(std::uint8_t* base, std::uint64_t imageSize, std::uint64_t knownRva, const char* hex) {
    const BytePattern pat = ParsePattern(hex);
    if (pat.len == 0) return nullptr;

    if (knownRva + pat.len <= imageSize) {
        std::uint8_t* candidate = base + knownRva;
        if (MatchAtGuarded(candidate, &pat)) {
            return candidate;
        }
    }

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if ((sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) continue;
        const std::uint64_t va = sec[i].VirtualAddress;
        const std::uint64_t sz = sec[i].Misc.VirtualSize ? sec[i].Misc.VirtualSize : sec[i].SizeOfRawData;
        if (va + sz > imageSize) continue;
        if (std::uint8_t* found = ScanRegionGuarded(base + va, static_cast<std::size_t>(sz), &pat)) {
            return found;
        }
    }
    return nullptr;
}

// ---- SEH-guarded low-level engine helpers (plain data only) ----

bool LookOfGuarded(PedRef ped, std::uint64_t* outObj, std::uint32_t* outEcs, std::uint64_t* outMeta) {
    *outObj = 0;
    *outEcs = 0;
    *outMeta = 0;
    if (!g_addrs.entityRef || !g_addrs.metaped) return false;
    __try {
        using EntityRefFn = std::uint64_t (*)(const PedRef*);
        using MetapedFn = std::uint64_t (*)(std::uint32_t);
        const std::uint64_t obj = reinterpret_cast<EntityRefFn>(g_addrs.entityRef)(&ped);
        *outObj = obj;
        if (obj) {
            const std::uint32_t ecs = *reinterpret_cast<const std::uint32_t*>(obj + kEcsOff);
            *outEcs = ecs;
            if (ecs) {
                *outMeta = reinterpret_cast<MetapedFn>(g_addrs.metaped)(ecs);
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool PieceKeyGuarded(std::uint64_t pedObj, std::uint64_t entry, std::uint32_t item, std::uint8_t outKey[12]) {
    __try {
        const std::uint64_t record = *reinterpret_cast<const std::uint64_t*>(entry + kRecordOff);
        if (record >= 0x10000) {
            for (std::uint32_t at = 0; at <= kRecordScan; at += 4) {
                const auto* k = reinterpret_cast<const std::uint8_t*>(record + at);
                if (*reinterpret_cast<const std::uint32_t*>(k) == item && k[11] == 0xFF) {
                    std::memcpy(outKey, k, 12);
                    return true;
                }
            }
        }
        if (!g_addrs.itemKey) return false;
        const std::uint64_t model = *reinterpret_cast<const std::uint64_t*>(pedObj + kModelOff);
        if (model < 0x10000) return false;
        const std::uint32_t g = *reinterpret_cast<const std::uint32_t*>(model + kGenderOff);
        const std::uint32_t pack = record >= 0x10000 ? *reinterpret_cast<const std::uint32_t*>(record + 4) : 0;
        alignas(16) std::uint8_t k[16]{};
        using ItemKeyFn = void (*)(std::uint8_t*, std::uint32_t, std::uint32_t, std::uint32_t);
        reinterpret_cast<ItemKeyFn>(g_addrs.itemKey)(k, item, (g != 0 && g != kGenderOther) ? 1u : 0u, pack);
        k[10] = 0x0F;
        if (*reinterpret_cast<const std::uint32_t*>(k) != item || k[11] != 0xFF) return false;
        std::memcpy(outKey, k, 12);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool BuildKeyForPedGuarded(std::uint64_t pedObj, std::uint32_t item, std::uint8_t outKey[12]) {
    if (!g_addrs.itemKey || !pedObj || !item) return false;
    __try {
        const std::uint64_t model = *reinterpret_cast<const std::uint64_t*>(pedObj + kModelOff);
        if (model < 0x10000) return false;
        const std::uint32_t g = *reinterpret_cast<const std::uint32_t*>(model + kGenderOff);
        alignas(16) std::uint8_t k[16]{};
        using ItemKeyFn = void (*)(std::uint8_t*, std::uint32_t, std::uint32_t, std::uint32_t);
        reinterpret_cast<ItemKeyFn>(g_addrs.itemKey)(k, item, (g != 0 && g != kGenderOther) ? 1u : 0u, 0u);
        k[10] = 0x0F;
        if (*reinterpret_cast<const std::uint32_t*>(k) != item || k[11] != 0xFF) return false;
        std::memcpy(outKey, k, 12);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct RawWornKey {
    std::uint32_t item;
    std::uint32_t category;
    std::uint8_t key[12];
    std::uint8_t hasKey;
};

int ReadKeysGuarded(std::uint64_t meta, std::uint64_t pedObj, RawWornKey* out, int cap) {
    __try {
        const std::uint32_t count = *reinterpret_cast<const std::uint32_t*>(meta + kCountOff);
        if (count > kMaxPieces) return -1;
        const int limit = static_cast<int>(count) < cap ? static_cast<int>(count) : cap;
        for (int i = 0; i < limit; ++i) {
            const std::uint64_t block = *reinterpret_cast<const std::uint64_t*>(meta + kBlocksOff + std::uint64_t(i / 3) * 8);
            if (block < 0x10000) return -1;
            const std::uint64_t entry = block + std::uint64_t(i % 3) * kEntrySize;
            const std::uint64_t def = *reinterpret_cast<const std::uint64_t*>(entry);
            if (def < 0x10000) return -1;
            RawWornKey& r = out[i];
            std::memset(&r, 0, sizeof(r));
            r.item = *reinterpret_cast<const std::uint32_t*>(def + kItemOff);
            r.category = *reinterpret_cast<const std::uint32_t*>(def + kCatOff);
            r.hasKey = (r.item != 0 && PieceKeyGuarded(pedObj, entry, r.item, r.key)) ? 1 : 0;
        }
        return static_cast<int>(count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int AssetResidentGuarded(const std::uint8_t key12[12]) {
    if (!g_addrs.assetResident) return -1;
    alignas(16) std::uint8_t k[16]{};
    std::memcpy(k, key12, 12);
    __try {
        using Fn = bool (*)(const std::uint8_t*);
        return reinterpret_cast<Fn>(g_addrs.assetResident)(k) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int AssetRequestGuarded(const std::uint8_t key12[12]) {
    if (!g_addrs.assetRequest) return -1;
    alignas(16) std::uint8_t k[16]{};
    std::memcpy(k, key12, 12);
    alignas(16) std::uint8_t out[16]{};
    alignas(16) float pos[4]{};
    alignas(16) Delegate none[2]{};
    __try {
        using Fn = void* (*)(std::uint8_t*, const std::uint8_t*, std::uint32_t, const float*, const Delegate*, const Delegate*);
        reinterpret_cast<Fn>(g_addrs.assetRequest)(out, k, 0u, pos, &none[0], &none[1]);
        return std::memcmp(out, k, 12) == 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int OutfitRequestGuarded(std::uint32_t collection) {
    if (!g_addrs.outfitRequest || !collection || collection == 0xFFFFFFFFu) return -1;
    alignas(32) static const std::uint8_t none[32]{};
    __try {
        using Fn = bool (*)(std::uint32_t, std::uint8_t, const void*, const void*);
        return reinterpret_cast<Fn>(g_addrs.outfitRequest)(collection, 6u, none, none) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool RemoveItemGuarded(std::uint32_t ecs, std::uint32_t item) {
    if (!g_addrs.metapedRemoveItem || !ecs || !item) return false;
    __try {
        using Fn = void (*)(std::uint32_t, std::uint32_t, std::uint32_t);
        reinterpret_cast<Fn>(g_addrs.metapedRemoveItem)(ecs, item, 0u);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool RemoveCategoriesGuarded(std::uint64_t pedObj, const std::uint32_t* cats, std::uint32_t count) {
    if (!g_addrs.metapedRemove || !pedObj || !cats || count == 0 || count > 64) return false;
    CategorySlice slice{cats, count, 0u};
    __try {
        using Fn = void (*)(std::uint64_t, const CategorySlice*, void*, std::uint8_t);
        reinterpret_cast<Fn>(g_addrs.metapedRemove)(pedObj, &slice, nullptr, 0x1Du);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ReadLocalWardrobeGuarded(std::uint32_t* out, int cap) {
    if (!g_addrs.localInventory || !out || cap <= 0) return -1;
    __try {
        using InvFn = std::uint8_t* (*)();
        std::uint8_t* inv = reinterpret_cast<InvFn>(g_addrs.localInventory)();
        if (!inv || reinterpret_cast<std::uintptr_t>(inv) < 0x10000) return -1;
        std::uint8_t* container = *reinterpret_cast<std::uint8_t**>(inv + 0x90);
        if (!container || reinterpret_cast<std::uintptr_t>(container) < 0x10000) return -1;
        std::uint8_t* children = *reinterpret_cast<std::uint8_t**>(container + 8);
        const std::uint16_t count = *reinterpret_cast<const std::uint16_t*>(container + 0x10);
        if (count > 4096) return -1;
        if (count > 0 && (!children || reinterpret_cast<std::uintptr_t>(children) < 0x10000)) return -1;
        int n = 0;
        for (std::uint16_t i = 0; i < count && n < cap; ++i) {
            std::uint8_t* child = *reinterpret_cast<std::uint8_t**>(children + std::size_t(i) * 8);
            if (!child || reinterpret_cast<std::uintptr_t>(child) < 0x10000) continue;
            std::uint8_t* info = *reinterpret_cast<std::uint8_t**>(child + 0x38);
            if (!info || reinterpret_cast<std::uintptr_t>(info) < 0x10000) continue;
            const std::uint32_t key = *reinterpret_cast<const std::uint32_t*>(info - 8);
            if (!key) continue;
            out[n++] = key;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool IsValidPieceKey(const std::array<std::uint8_t, 12>& k) {
    std::uint32_t item = 0;
    std::memcpy(&item, k.data(), 4);
    return item != 0 && k[11] == 0xFF;
}

bool ValidCollection(std::uint32_t c) {
    return c != 0 && c != 0xFFFFFFFFu;
}

} // namespace

bool Init(const LogFn& log) {
    if (g_addrs.initialized) return CanEquip();
    g_addrs.initialized = true;

    std::uint8_t* base = nullptr;
    std::uint64_t size = 0;
    if (!FindGta6Image(base, size)) {
        if (log) log("wardrobe: GTA VI build 1794606036 image not found; piece-by-piece outfit sync disabled");
        return false;
    }
    g_addrs.imageBase = base;
    g_addrs.imageSize = size;

    g_addrs.entityRef = ResolvePattern(base, size, kRvaEntityRef,
        "56 48 83 EC 20 E8 ? ? ? ? 48 85 C0 74 1E 48 89 C6 48 8B 00 BA 59 16 82 94 48 89 F1 FF 50 08 84 C0 74 09 48 89 F0");
    g_addrs.metaped = ResolvePattern(base, size, kRvaMetaped,
        "89 C8 25 00 00 3E 00 3D 00 00 06 00 75 34 81 E1 FF FF 01 00 0F AF 0D ? ? ? ? 48 8B 05 ? ? ? ? 83 C1 07 0F B7 04 48 48 3D FF FF 00 00 74 11 48 8B 0D ? ? ? ? 48 0F AF 41 78 48 03 41 70 C3 31 C0 C3 CC CC CC CC CC CC CC CC CC CC CC 56");
    g_addrs.metapedRemove = ResolvePattern(base, size, kRvaMetapedRemove,
        "41 56 56 57 55 53 48 83 EC 30 48 85 C9 74 48 83 7A 08 00 48 89 D7 74 3F 8B A9 9C 00 00 00");
    g_addrs.metapedRemoveItem = ResolvePattern(base, size, kRvaMetapedRemoveItem,
        "56 57 55 53 48 83 EC 28 44 89 C3 89 D6 89 CD E8 ? ? ? ? 48 85 C0 74 23 89 E9 48 89 C7");
    g_addrs.itemKey = ResolvePattern(base, size, kRvaItemKey,
        "56 57 55 53 48 83 EC 28 44 89 C0 44 89 C5 89 11 44 89 49 04 66 C7 41 09 00 03 48 89 CE C6 41 0B FF");
    g_addrs.assetResident = ResolvePattern(base, size, kRvaAssetResident,
        "56 57 48 83 EC 28 48 89 CE 48 8D 7C 24 20 48 89 F9 48 89 F2 E8 ? ? ? ? 8A 56 0A");
    g_addrs.assetRequest = ResolvePattern(base, size, kRvaAssetRequest,
        "56 57 48 83 EC 78 4C 89 C8 4C 8B 8C 24 B8 00 00 00 48 89 CF 48 8B 8C 24 B0 00 00 00 48 89 D6 48 8D 54 24 50 C4 C1 7C 10 01");
    g_addrs.localInventory = ResolvePattern(base, size, kRvaLocalInventory,
        "48 8B 05 ? ? ? ? 48 85 C0 74 0B 8B 88 9C 00 00 00 E9 ? ? ? ? 31 C0 C3 CC CC CC CC CC CC 41 57 41 56 56 57 53 48 83 EC 20 0F B6 42 30");
    g_addrs.outfitRequest = ResolvePattern(base, size, kRvaOutfitRequest,
        "41 56 56 57 53 48 81 EC 98 00 00 00 89 CE 48 8D 0D ? ? ? ? 4D 89 CE 4C 89 C7 89 D3 E8 ? ? ? ? 89 F1 E8 ? ? ? ? 48 85 C0 74 ? 80 78 7B 01");

    if (log) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "wardrobe: init build=1794606036 read=%d equip=%d remove=%d wardrobe=%d fullClone=%d",
                      CanReadWorn() ? 1 : 0, CanEquip() ? 1 : 0, CanRemove() ? 1 : 0,
                      CanReadWardrobe() ? 1 : 0, CanCloneFullAppearance() ? 1 : 0);
        log(buf);
    }
    return CanEquip();
}

bool IsInitialized() { return g_addrs.initialized; }
bool CanReadWorn() { return g_addrs.entityRef && g_addrs.metaped && g_addrs.itemKey; }
bool CanEquip() { return g_addrs.entityRef && g_addrs.metaped && g_addrs.assetResident && g_addrs.assetRequest; }
bool CanRemove() { return g_addrs.entityRef && g_addrs.metaped && g_addrs.metapedRemoveItem; }
bool CanReadWardrobe() { return g_addrs.localInventory && g_addrs.entityRef && g_addrs.itemKey; }
bool CanCloneFullAppearance() { return g_addrs.outfitRequest != nullptr; }

bool ReadWornKeys(PedRef ped, std::vector<WornKey>& out) {
    out.clear();
    if (!CanReadWorn() || (ped.lo == 0 && ped.hi == 0)) return false;
    std::uint64_t obj = 0, meta = 0;
    std::uint32_t ecs = 0;
    if (!LookOfGuarded(ped, &obj, &ecs, &meta) || !obj || !meta) return false;

    std::array<RawWornKey, 128> raw{};
    const int n = ReadKeysGuarded(meta, obj, raw.data(), static_cast<int>(raw.size()));
    if (n < 0) return false;

    const int take = n < static_cast<int>(raw.size()) ? n : static_cast<int>(raw.size());
    out.reserve(static_cast<std::size_t>(take));
    for (int i = 0; i < take; ++i) {
        WornKey wk{};
        wk.item = raw[i].item;
        wk.category = raw[i].category;
        wk.hasKey = raw[i].hasKey != 0;
        if (wk.hasKey) {
            std::memcpy(wk.key.data(), raw[i].key, 12);
        }
        out.push_back(wk);
    }
    return true;
}

std::uint64_t ComputeFingerprint(const std::vector<WornKey>& pieces) {
    std::vector<std::uint32_t> items;
    items.reserve(pieces.size());
    for (const auto& p : pieces) {
        if (p.item != 0) items.push_back(p.item);
    }
    std::sort(items.begin(), items.end());
    std::uint64_t h = 14695981039346656037ull;
    for (std::uint32_t it : items) {
        h ^= static_cast<std::uint64_t>(it);
        h *= 1099511628211ull;
    }
    return h;
}

bool BuildItemKeyForPed(PedRef ped, std::uint32_t itemHash, std::array<std::uint8_t, 12>& outKey) {
    if (!CanReadWorn() || !itemHash || (ped.lo == 0 && ped.hi == 0)) return false;
    std::uint64_t obj = 0, meta = 0;
    std::uint32_t ecs = 0;
    if (!LookOfGuarded(ped, &obj, &ecs, &meta) || !obj) return false;
    return BuildKeyForPedGuarded(obj, itemHash, outKey.data());
}

bool ReadWardrobeForPed(PedRef targetPed, std::vector<WardrobeEntry>& out) {
    out.clear();
    if (!CanReadWardrobe() || (targetPed.lo == 0 && targetPed.hi == 0)) return false;
    std::uint64_t obj = 0, meta = 0;
    std::uint32_t ecs = 0;
    if (!LookOfGuarded(targetPed, &obj, &ecs, &meta) || !obj) return false;

    std::vector<std::uint32_t> rawItems(512, 0);
    const int n = ReadLocalWardrobeGuarded(rawItems.data(), static_cast<int>(rawItems.size()));
    if (n <= 0) return false;

    std::unordered_set<std::uint32_t> seen;
    out.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const std::uint32_t item = rawItems[i];
        if (!item || !seen.insert(item).second) continue;
        WardrobeEntry e{};
        e.item = item;
        if (BuildKeyForPedGuarded(obj, item, e.key.data())) {
            out.push_back(e);
        }
    }
    return !out.empty();
}

// ---- Non-blocking AppearanceCloner (copies 100% of hair, hair dye, piercings, tattoos & clothes) ----

void AppearanceCloner::Cancel(const OutfitCollectionNatives& natives) {
    if (active_ && ValidCollection(collection_) && natives.releaseCollection) {
        natives.releaseCollection(collection_);
    }
    active_ = false;
    asked_ = false;
    collection_ = 0;
    reqLo_ = 0;
    reqHi_ = 0;
}

bool AppearanceCloner::StartClone(PedRef srcPed, std::uint64_t nowMs,
                                  const OutfitCollectionNatives& natives, const LogFn& log) {
    if (!CanCloneFullAppearance() || (srcPed.lo == 0 && srcPed.hi == 0)) return false;
    if (!natives.requestCollection || !natives.copyPedToCollection || !natives.collectionAppearance ||
        !natives.requestLoaded || !natives.applyFull || !natives.releaseCollection) {
        return false;
    }

    Cancel(natives);

    const std::uint32_t col = natives.requestCollection();
    if (!ValidCollection(col)) {
        lastStatus_ = "No outfit slot";
        if (log) log("wardrobe: AppearanceCloner failed: game gave no outfit collection");
        return false;
    }
    if (!natives.copyPedToCollection(srcPed, col)) {
        natives.releaseCollection(col);
        lastStatus_ = "Copy failed";
        if (log) log("wardrobe: AppearanceCloner failed: CopyPedToCollection returned false");
        return false;
    }

    const int reqRes = OutfitRequestGuarded(col);
    if (reqRes < 0) {
        natives.releaseCollection(col);
        lastStatus_ = "Request fault";
        if (log) log("wardrobe: AppearanceCloner failed: outfit_request faulted");
        return false;
    }

    const PedRef app = natives.collectionAppearance(col);
    collection_ = col;
    reqLo_ = app.lo;
    reqHi_ = app.hi & 0xFFFFFFFFull;
    asked_ = (reqRes > 0);
    startedMs_ = nowMs;
    active_ = true;
    lastStatus_ = "Cloning look...";
    if (log) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "wardrobe: AppearanceCloner started col=0x%08X asked=%d", col, asked_ ? 1 : 0);
        log(buf);
    }
    return true;
}

void AppearanceCloner::Tick(PedRef dstPed, std::uint64_t nowMs,
                            const OutfitCollectionNatives& natives, const LogFn& log) {
    if (!active_) return;
    if (dstPed.lo == 0 && dstPed.hi == 0) {
        Cancel(natives);
        return;
    }

    const bool loaded = natives.requestLoaded(reqLo_, reqHi_);
    if (!loaded) {
        const std::uint64_t timeoutMs = asked_ ? 5000 : 1200;
        if (nowMs - startedMs_ >= timeoutMs) {
            if (log) {
                char buf[128];
                std::snprintf(buf, sizeof(buf), "wardrobe: AppearanceCloner timeout col=0x%08X", collection_);
                log(buf);
            }
            lastStatus_ = "Clone timeout";
            Cancel(natives);
        }
        return;
    }

    const bool applied = natives.applyFull(dstPed, reqLo_, reqHi_);
    if (log) {
        char buf[160];
        std::snprintf(buf, sizeof(buf),
                      "wardrobe: AppearanceCloner applied=%d col=0x%08X (hair, piercings, tattoos & clothes)",
                      applied ? 1 : 0, collection_);
        log(buf);
    }
    lastStatus_ = applied ? "Full Look Synced" : "Apply failed";
    Cancel(natives);
}

// ---- Non-blocking per-frame OutfitApplier ----

void OutfitApplier::Clear() {
    equips_.clear();
    removes_.clear();
    desiredFull_.clear();
    hasPendingFullDiff_ = false;
    fullSyncMode_ = false;
    removeCooldownUntilMs_ = 0;
    completedInBatch_ = 0;
    failedInBatch_ = 0;
}

void OutfitApplier::SetDesiredFullOutfit(const std::vector<WornKey>& desired, std::uint64_t nowMs) {
    desiredFull_.clear();
    for (const auto& p : desired) {
        if (p.hasKey && IsValidPieceKey(p.key)) {
            desiredFull_.push_back(p);
        }
    }
    hasPendingFullDiff_ = !desiredFull_.empty();
    fullSyncMode_ = true;
    lastDiffMs_ = nowMs;
}

void OutfitApplier::QueueSingleEquip(const std::array<std::uint8_t, 12>& key, std::uint64_t nowMs) {
    if (!IsValidPieceKey(key)) return;
    std::uint32_t item = 0;
    std::memcpy(&item, key.data(), 4);
    fullSyncMode_ = false;
    hasPendingFullDiff_ = false;
    equips_.clear();
    PendingEquip pe{};
    pe.item = item;
    pe.key = key;
    pe.isSingleWardrobe = true;
    pe.startedMs = nowMs;
    equips_.push_back(pe);
    lastEvent_ = "Loading...";
}

void OutfitApplier::QueueSingleRemove(std::uint32_t itemHash, std::uint64_t nowMs) {
    (void)nowMs;
    if (!itemHash) return;
    fullSyncMode_ = false;
    hasPendingFullDiff_ = false;
    if (std::find(removes_.begin(), removes_.end(), itemHash) == removes_.end()) {
        removes_.push_back(itemHash);
    }
    lastEvent_ = "Removing...";
}

void OutfitApplier::Tick(PedRef ped, std::uint64_t nowMs, const EquipNativeFn& equipFn, const LogFn& log) {
    if (!CanEquip() || !equipFn || (ped.lo == 0 && ped.hi == 0)) return;
    if (!hasPendingFullDiff_ && equips_.empty() && removes_.empty()) return;

    std::uint64_t obj = 0, meta = 0;
    std::uint32_t ecs = 0;
    if (!LookOfGuarded(ped, &obj, &ecs, &meta) || !obj || !meta) return;

    std::vector<WornKey> current;
    if (!ReadWornKeys(ped, current)) return;
    lastEquippedCount_ = static_cast<int>(current.size());

    std::unordered_set<std::uint32_t> currentItems;
    currentItems.reserve(current.size());
    for (const auto& c : current) {
        if (c.item != 0) currentItems.insert(c.item);
    }

    // 1. Compute full-outfit diff if a new full outfit was requested.
    if (hasPendingFullDiff_) {
        hasPendingFullDiff_ = false;
        equips_.clear();
        removes_.clear();
        completedInBatch_ = 0;
        failedInBatch_ = 0;

        std::unordered_set<std::uint32_t> desiredItems;
        std::unordered_set<std::uint32_t> desiredCats;
        desiredItems.reserve(desiredFull_.size());
        for (const auto& d : desiredFull_) {
            desiredItems.insert(d.item);
            if (d.category != 0) desiredCats.insert(d.category);
            if (currentItems.find(d.item) == currentItems.end()) {
                PendingEquip pe{};
                pe.item = d.item;
                pe.category = d.category;
                pe.key = d.key;
                pe.startedMs = nowMs;
                equips_.push_back(pe);
            }
        }

        // Remove conflicting or extra pieces before equipping new hair/piercings/tattoos/clothes.
        if (CanRemove() && desiredFull_.size() >= 5) {
            std::vector<std::uint32_t> catsToClear;
            for (const auto& c : current) {
                if (c.item != 0 && desiredItems.find(c.item) == desiredItems.end()) {
                    if (c.hasKey) removes_.push_back(c.item);
                    if (c.category != 0 && desiredCats.find(c.category) != desiredCats.end() &&
                        std::find(catsToClear.begin(), catsToClear.end(), c.category) == catsToClear.end()) {
                        catsToClear.push_back(c.category);
                    }
                }
            }
            if (!catsToClear.empty() && g_addrs.metapedRemove) {
                const std::uint32_t n = static_cast<std::uint32_t>(std::min<std::size_t>(catsToClear.size(), 64));
                RemoveCategoriesGuarded(obj, catsToClear.data(), n);
                removeCooldownUntilMs_ = nowMs + 80; // Wait ~5 frames for metaped rebuild before equipping
            }
        }

        if (log && (!equips_.empty() || !removes_.empty())) {
            char msg[160];
            std::snprintf(msg, sizeof(msg),
                          "wardrobe: full outfit diff -> equip=%zu remove=%zu (target has %zu, desired %zu)",
                          equips_.size(), removes_.size(), current.size(), desiredFull_.size());
            log(msg);
        }
    }

    // 2. Process up to 3 piece removals per frame.
    if (CanRemove() && !removes_.empty()) {
        int doneThisFrame = 0;
        while (!removes_.empty() && doneThisFrame < 3) {
            const std::uint32_t item = removes_.back();
            removes_.pop_back();
            if (currentItems.find(item) != currentItems.end()) {
                RemoveItemGuarded(ecs, item);
                ++doneThisFrame;
                lastEvent_ = "Removed";
            }
        }
        if (doneThisFrame > 0) {
            removeCooldownUntilMs_ = nowMs + 50;
        }
    }

    if (nowMs < removeCooldownUntilMs_) return;

    // 3. Stream assets in parallel and equip pieces as soon as they become resident.
    constexpr std::uint64_t kLoadTimeoutMs = 6000;
    constexpr std::uint64_t kEquipVerifyMs = 1500;
    int equipsThisFrame = 0;

    for (auto it = equips_.begin(); it != equips_.end();) {
        auto& pe = *it;

        if (currentItems.find(pe.item) != currentItems.end()) {
            ++completedInBatch_;
            if (pe.isSingleWardrobe) {
                lastEvent_ = pe.attempts > 0 ? "Equipped!" : "Already worn";
                if (log) {
                    char msg[128];
                    std::snprintf(msg, sizeof(msg), "wardrobe: item 0x%08X %s on P2",
                                  pe.item, pe.attempts > 0 ? "EQUIPPED" : "already worn");
                    log(msg);
                }
            }
            it = equips_.erase(it);
            continue;
        }

        if (pe.equipped && nowMs - pe.equippedMs >= kEquipVerifyMs) {
            ++failedInBatch_;
            if (pe.isSingleWardrobe) lastEvent_ = "Not applied";
            if (log) {
                char msg[128];
                std::snprintf(msg, sizeof(msg), "wardrobe: item 0x%08X (cat 0x%08X) did not appear after equip",
                              pe.item, pe.category);
                log(msg);
            }
            it = equips_.erase(it);
            continue;
        }
        if (!pe.equipped && nowMs - pe.startedMs >= kLoadTimeoutMs) {
            ++failedInBatch_;
            if (pe.isSingleWardrobe) lastEvent_ = "Load timeout";
            if (log) {
                char msg[128];
                std::snprintf(msg, sizeof(msg), "wardrobe: item 0x%08X timed out waiting for asset", pe.item);
                log(msg);
            }
            it = equips_.erase(it);
            continue;
        }

        if (!pe.equipped) {
            const int res = AssetResidentGuarded(pe.key.data());
            if (res < 0) {
                ++failedInBatch_;
                if (pe.isSingleWardrobe) lastEvent_ = "Asset error";
                it = equips_.erase(it);
                continue;
            }
            if (res == 0) {
                if (!pe.requested) {
                    const int req = AssetRequestGuarded(pe.key.data());
                    pe.requested = true;
                    if (req <= 0) {
                        ++failedInBatch_;
                        if (pe.isSingleWardrobe) lastEvent_ = "Not wearable";
                        if (log) {
                            char msg[128];
                            std::snprintf(msg, sizeof(msg), "wardrobe: item 0x%08X refused by asset_request (req=%d)",
                                          pe.item, req);
                            log(msg);
                        }
                        it = equips_.erase(it);
                        continue;
                    }
                }
                ++it;
                continue;
            }

            if (equipsThisFrame < 4) {
                std::uint64_t lo = 0;
                std::uint64_t hi = 0;
                std::memcpy(&lo, pe.key.data(), 8);
                std::memcpy(&hi, pe.key.data() + 8, 4);
                const bool took = equipFn(ped, lo, hi);
                pe.equipped = true;
                pe.equippedMs = nowMs;
                ++pe.attempts;
                ++equipsThisFrame;
                if (pe.isSingleWardrobe && log) {
                    char msg[128];
                    std::snprintf(msg, sizeof(msg), "wardrobe: equip native called for 0x%08X -> took=%d",
                                  pe.item, took ? 1 : 0);
                    log(msg);
                }
            }
        }
        ++it;
    }
}

bool OutfitApplier::IsBusy() const {
    return hasPendingFullDiff_ || !equips_.empty() || !removes_.empty();
}

std::string OutfitApplier::StatusText() const {
    char buf[64];
    if (IsBusy()) {
        std::snprintf(buf, sizeof(buf), "Syncing (%zu left)", equips_.size() + removes_.size());
        return buf;
    }
    if (!lastEvent_.empty()) return lastEvent_;
    if (lastEquippedCount_ > 0) {
        std::snprintf(buf, sizeof(buf), "%d pieces", lastEquippedCount_);
        return buf;
    }
    return "Ready";
}

} // namespace coop_wardrobe
