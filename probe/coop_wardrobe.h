#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace coop_wardrobe {

struct PedRef {
    std::uint64_t lo = 0;
    std::uint64_t hi = 0;
};

struct WornKey {
    std::uint32_t item = 0;
    std::uint32_t category = 0;
    std::array<std::uint8_t, 12> key{};
    bool hasKey = false;
};

struct WardrobeEntry {
    std::uint32_t item = 0;
    std::array<std::uint8_t, 12> key{};
};

using LogFn = std::function<void(const char*)>;
// Invokes GTA VI native _0x33E80177B03DA5B6(ped.lo, ped.hi, lo64, hi32, addFlag) on the script thread.
using EquipNativeFn = std::function<bool(PedRef ped, std::uint64_t lo, std::uint64_t hi)>;

// Native callbacks for full appearance collection cloning (copies hair, hair dye, piercings, tattoos, makeup & clothes).
struct OutfitCollectionNatives {
    std::function<std::uint32_t()> requestCollection;                                   // _0xF3C87E2F9F2FF6B1
    std::function<bool(PedRef ped, std::uint32_t collection)> copyPedToCollection;      // _0xB50C7619AE6B8700
    std::function<PedRef(std::uint32_t collection)> collectionAppearance;               // _0xAFA09F8BEEEE7FB7
    std::function<bool(std::uint64_t reqLo, std::uint64_t reqHi)> requestLoaded;        // _0xFCB8DFE9665755DB
    std::function<bool(PedRef ped, std::uint64_t reqLo, std::uint64_t reqHi)> applyFull; // _0x33E80177B03DA5B6(..., 0)
    std::function<void(std::uint32_t collection)> releaseCollection;                    // _0x8D7FC24751107432
};

// Locates game_scarlett_master.exe (build 1794606036) and resolves verified clothing patterns.
// Safe to call multiple times (only initializes once).
bool Init(const LogFn& log = {});

bool IsInitialized();
bool CanReadWorn();
bool CanEquip();
bool CanRemove();
bool CanReadWardrobe();
bool CanCloneFullAppearance();

// Reads all worn pieces & 12-byte keys from `ped` (must be called on the script thread).
bool ReadWornKeys(PedRef ped, std::vector<WornKey>& out);

// Deterministic 64-bit fingerprint of a ped's worn pieces (order-independent).
std::uint64_t ComputeFingerprint(const std::vector<WornKey>& pieces);

// Builds a 12-byte piece key for `itemHash` matching `ped`'s body gender.
// Returns false if the item has no version for this ped's body.
bool BuildItemKeyForPed(PedRef ped, std::uint32_t itemHash, std::array<std::uint8_t, 12>& outKey);

// Reads owned wardrobe items from the local player's inventory and resolves keys valid for `targetPed`.
bool ReadWardrobeForPed(PedRef targetPed, std::vector<WardrobeEntry>& out);

// Non-blocking full appearance cloner (copies 100% of hair, hair color, piercings, tattoos, makeup & clothes
// from a local source ped onto a target ped using GTA VI's native Outfit Collection pipeline).
class AppearanceCloner {
public:
    void Cancel(const OutfitCollectionNatives& natives);
    bool StartClone(PedRef srcPed, std::uint64_t nowMs, const OutfitCollectionNatives& natives, const LogFn& log = {});
    void Tick(PedRef dstPed, std::uint64_t nowMs, const OutfitCollectionNatives& natives, const LogFn& log = {});
    bool IsBusy() const { return active_; }
    const std::string& LastStatus() const { return lastStatus_; }

private:
    bool active_ = false;
    bool asked_ = false;
    std::uint32_t collection_ = 0;
    std::uint64_t reqLo_ = 0;
    std::uint64_t reqHi_ = 0;
    std::uint64_t startedMs_ = 0;
    std::string lastStatus_;
};

// Non-blocking per-frame piece applier for remote peers and interactive wardrobe browsing.
class OutfitApplier {
public:
    void Clear();

    // Syncs `ped` piece-for-piece to `desired` (equips missing pieces, removes extra clothing pieces).
    void SetDesiredFullOutfit(const std::vector<WornKey>& desired, std::uint64_t nowMs);

    // Equips a single clothing/hair piece by its 12-byte key (without stripping other pieces).
    void QueueSingleEquip(const std::array<std::uint8_t, 12>& key, std::uint64_t nowMs);

    // Removes a single worn item by item hash.
    void QueueSingleRemove(std::uint32_t itemHash, std::uint64_t nowMs);

    // Call once per frame on the script thread while `ped` is valid.
    void Tick(PedRef ped, std::uint64_t nowMs, const EquipNativeFn& equipFn, const LogFn& log = {});

    bool IsBusy() const;
    int EquippedCount() const { return lastEquippedCount_; }
    std::string StatusText() const;
    const std::string& LastEvent() const { return lastEvent_; }

private:
    struct PendingEquip {
        std::uint32_t item = 0;
        std::uint32_t category = 0;
        std::array<std::uint8_t, 12> key{};
        bool isSingleWardrobe = false;
        bool requested = false;
        bool equipped = false;
        std::uint64_t startedMs = 0;
        std::uint64_t equippedMs = 0;
        int attempts = 0;
    };

    std::vector<PendingEquip> equips_;
    std::vector<std::uint32_t> removes_;
    std::vector<WornKey> desiredFull_;
    bool hasPendingFullDiff_ = false;
    bool fullSyncMode_ = false;
    std::uint64_t lastDiffMs_ = 0;
    std::uint64_t removeCooldownUntilMs_ = 0;
    int lastEquippedCount_ = 0;
    int completedInBatch_ = 0;
    int failedInBatch_ = 0;
    std::string lastEvent_;
};

} // namespace coop_wardrobe
