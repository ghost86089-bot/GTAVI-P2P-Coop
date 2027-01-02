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
// Invokes GTA VI native _0x33E80177B03DA5B6(ped, lo64, hi32, true) on the script thread.
using EquipNativeFn = std::function<bool(PedRef ped, std::uint64_t lo, std::uint64_t hi)>;

// Locates game_scarlett_master.exe (build 1794606036) and resolves verified clothing patterns.
// Safe to call multiple times (only initializes once).
bool Init(const LogFn& log = {});

bool IsInitialized();
bool CanReadWorn();
bool CanEquip();
bool CanRemove();
bool CanReadWardrobe();

// Reads all worn pieces & 12-byte keys from `ped` (must be called on the script thread).
bool ReadWornKeys(PedRef ped, std::vector<WornKey>& out);

// Deterministic 64-bit fingerprint of a ped's worn pieces (order-independent).
std::uint64_t ComputeFingerprint(const std::vector<WornKey>& pieces);

// Builds a 12-byte piece key for `itemHash` matching `ped`'s body gender.
// Returns false if the item has no version for this ped's body.
bool BuildItemKeyForPed(PedRef ped, std::uint32_t itemHash, std::array<std::uint8_t, 12>& outKey);

// Reads owned wardrobe items from the local player's inventory and resolves keys valid for `targetPed`.
bool ReadWardrobeForPed(PedRef targetPed, std::vector<WardrobeEntry>& out);

// Non-blocking per-frame applier for one remote/ghost ped.
// Streams assets asynchronously and equips/removes pieces on the script thread without stalling.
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

private:
    struct PendingEquip {
        std::uint32_t item = 0;
        std::array<std::uint8_t, 12> key{};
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
    int lastEquippedCount_ = 0;
    int completedInBatch_ = 0;
    int failedInBatch_ = 0;
};

} // namespace coop_wardrobe
