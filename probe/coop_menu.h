#pragma once

#include <shvi/vi_ui.hpp>
#include "coop_health.h"
#include "coop_phone.h"
#include "coop_shortcuts.h"

#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace coop_menu {

// Testing target 0 is P1. Clone targets follow their permanent slots.
inline constexpr std::array<const char*, 4> kPlayerTags{"P1", "P2", "P3", "P4"};

inline const char* slot_tag(std::size_t slot) {
    return kPlayerTags.at(slot + 1);
}

enum class Operation {
    Create, Remove, RetryCleanup, Revive, Assign, AssignProtagonist, Reunite, Camera, Transfer, SetTestingTarget,
    ToggleAppearance, BorrowNearby, BorrowAimed, BorrowQuickNearest, SetCloneCharacter,
    CopyWeaponsToClone, CopyWeaponsToAll, CycleCloneWeapon, SetCloneWeapon,
    ToggleClonePickups, ToggleSharePickups, ToggleFriendlyFire, ToggleCloneRevive, CycleHealthBars, ToggleAmmoDisplay,
    ToggleInfiniteAmmo, CyclePhoneCamera, CycleMenuShortcut,
    P2PHost, P2PJoin, P2PDisconnect, P2PTeleportToHost, P2PToggleWorldSync, P2PScanLan, P2PJoinDiscovered,
    P2PCopyInvite, P2PCycleInviteIp, P2PJoinClipboard, P2PToggleGhost,
    P2PSyncP1Outfit, P2PToggleGhostOutfitSync, P2PWardrobePrev, P2PWardrobeNext, P2PWardrobeEquip,
    P2PWardrobeRefresh, P2PWardrobeRemoveLast, P2PToggleControlP2
};
enum class SlotState { Empty, Creating, Waiting, Untracked, Active, Dead, Removing, Failed };

struct Command {
    Operation operation;
    std::size_t slot = 0;
    int device = -1;
    std::uint32_t hash = 0;
};

struct WeaponChoice {
    std::uint32_t hash;
    std::string name;
    bool operator==(const WeaponChoice& other) const {
        return hash == other.hash && name == other.name;
    }
};

struct CharacterChoice {
    std::uint32_t hash;
    std::string name;
    bool operator==(const CharacterChoice& other) const {
        return hash == other.hash && name == other.name;
    }
};

struct Device {
    int id;
    std::string name;
    bool available;
    bool operator==(const Device& other) const {
        return id == other.id && name == other.name && available == other.available;
    }
};

struct P2PPeerRow {
    std::string label;
    bool connected = false;
    bool isLocal = false;
    bool operator==(const P2PPeerRow& other) const {
        return label == other.label && connected == other.connected && isLocal == other.isLocal;
    }
};

struct P2PDiscoveredRow {
    std::string label;
    std::string tag;
    bool operator==(const P2PDiscoveredRow& other) const {
        return label == other.label && tag == other.tag;
    }
};

struct Slot {
    SlotState state = SlotState::Empty;
    bool removalFailed = false;
    bool retiringAppearance = false;
    bool isRemotePeer = false;
    std::string remotePeerLabel;
    std::string assignment = "Automatic";
    std::string weapon = "Unarmed";
    std::string character = "Jason";
    std::vector<Device> devices;
    std::vector<WeaponChoice> weapons;
    std::vector<CharacterChoice> characters;
    bool operator==(const Slot& other) const {
        return state == other.state && removalFailed == other.removalFailed &&
            retiringAppearance == other.retiringAppearance &&
            isRemotePeer == other.isRemotePeer && remotePeerLabel == other.remotePeerLabel &&
            assignment == other.assignment && weapon == other.weapon &&
            character == other.character && devices == other.devices &&
            weapons == other.weapons && characters == other.characters;
    }
};

struct View {
    std::string protagonist;
    std::vector<Device> protagonistDevices;
    std::array<Slot, 3> clones;
    bool hasClones = false;
    bool cameraAvailable = false;
    bool cameraSelected = false;
    coop_shortcuts::Menu menuShortcut = coop_shortcuts::Menu::LbLeft;
    coop_phone::Mode phoneCameraMode = coop_phone::Mode::Overlay;
    bool borrowingEnabled = true;
    bool aimAvailable = false;
    bool clonePickupsEnabled = true;
    bool sharePickupsEnabled = true;
    coop_health::Mode healthBars = coop_health::kDefaultMode;
    bool ammoDisplay = true;
    bool infiniteAmmo = false;
    bool friendlyFireEnabled = false;
    bool autoReviveClones = false;
    bool testingEnabled = false;
    bool testingAvailable = false;
    std::size_t testingTargetIndex = 0;
    std::string testingTarget;
    std::string p2pStatus = "Offline";
    bool p2pActive = false;
    bool p2pIsHost = false;
    bool p2pConnected = false;
    bool p2pSyncWorld = true;
    std::string p2pEndpoint = "127.0.0.1:7777";
    std::string p2pPlayerName = "Player";
    std::string p2pInviteCode;
    std::string p2pTraffic;
    bool p2pHasMultipleIps = false;
    std::string p2pLastError;
    std::vector<P2PPeerRow> p2pPeers;
    bool p2pLanScanning = false;
    bool p2pGhostActive = false;
    bool p2pControlP2 = false;
    bool p2pWardrobeReady = false;
    bool p2pGhostAutoSyncOutfit = true;
    std::string p2pOutfitStatus;
    int p2pWardrobeCount = 0;
    int p2pWardrobeIndex = 0;
    std::uint32_t p2pWardrobeSelectedHash = 0;
    std::vector<P2PDiscoveredRow> p2pDiscovered;
    bool operator==(const View& other) const {
        return protagonist == other.protagonist && protagonistDevices == other.protagonistDevices &&
            clones == other.clones && hasClones == other.hasClones &&
            cameraAvailable == other.cameraAvailable && cameraSelected == other.cameraSelected &&
            phoneCameraMode == other.phoneCameraMode && menuShortcut == other.menuShortcut &&
            borrowingEnabled == other.borrowingEnabled && aimAvailable == other.aimAvailable &&
            clonePickupsEnabled == other.clonePickupsEnabled &&
            sharePickupsEnabled == other.sharePickupsEnabled &&
            healthBars == other.healthBars && ammoDisplay == other.ammoDisplay &&
            infiniteAmmo == other.infiniteAmmo &&
            friendlyFireEnabled == other.friendlyFireEnabled &&
            autoReviveClones == other.autoReviveClones &&
            testingEnabled == other.testingEnabled && testingAvailable == other.testingAvailable &&
            testingTargetIndex == other.testingTargetIndex &&
            testingTarget == other.testingTarget &&
            p2pStatus == other.p2pStatus && p2pActive == other.p2pActive &&
            p2pIsHost == other.p2pIsHost && p2pConnected == other.p2pConnected &&
            p2pSyncWorld == other.p2pSyncWorld && p2pEndpoint == other.p2pEndpoint &&
            p2pPlayerName == other.p2pPlayerName && p2pInviteCode == other.p2pInviteCode &&
            p2pTraffic == other.p2pTraffic &&
            p2pHasMultipleIps == other.p2pHasMultipleIps && p2pLastError == other.p2pLastError &&
            p2pPeers == other.p2pPeers && p2pLanScanning == other.p2pLanScanning &&
            p2pGhostActive == other.p2pGhostActive &&
            p2pControlP2 == other.p2pControlP2 &&
            p2pWardrobeReady == other.p2pWardrobeReady &&
            p2pGhostAutoSyncOutfit == other.p2pGhostAutoSyncOutfit &&
            p2pOutfitStatus == other.p2pOutfitStatus &&
            p2pWardrobeCount == other.p2pWardrobeCount &&
            p2pWardrobeIndex == other.p2pWardrobeIndex &&
            p2pWardrobeSelectedHash == other.p2pWardrobeSelectedHash &&
            p2pDiscovered == other.p2pDiscovered;
    }
};

class Menu {
public:
    bool IsOpen() const { return menu_ && menu_->IsOpen(); }
    void SetOpen(bool open) { if (menu_) menu_->SetOpen(open); }
    bool IsOnTestingPage() const {
        if (!IsOpen() || testingRootIndex_ < 0) return false;
        const auto path = menu_->Path();
        return path.size() >= 2 && path[0] == testingRootIndex_;
    }

    void Update(const View& view) {
        if (view_ && *view_ == view) return;
        const bool open = IsOpen();
        const auto path = menu_ ? menu_->Path() : std::vector<int>{};
        view_ = view;
        menu_ = std::make_unique<shvi::ui::Menu>("MULTIPLAYER");
        auto& root = menu_->Root();

        auto& mp = menu_->AddPage("Multiplayer");
        root.Submenu("Multiplayer", mp)
            .Tag(view.p2pStatus, view.p2pConnected ? kTagOn : (view.p2pActive ? kTagCreating : kTagMuted))
            .Hint("Host or join a 2-4 player Tailscale P2P session");
        mp.Section("Player: " + view.p2pPlayerName + " | Target: " + view.p2pEndpoint);
        if (!view.p2pLastError.empty()) {
            mp.Section("Last error: " + view.p2pLastError);
        }
        if (!view.p2pTraffic.empty()) {
            mp.Section(view.p2pTraffic);
        }
        if (!view.p2pActive) {
            Button(mp, "Host Session (Tailscale P2P)", {Operation::P2PHost})
                .Hint("Host peer-to-peer on UDP 7777 and copy your Tailscale invite");
            Button(mp, "Test with Ghost Player", {Operation::P2PToggleGhost})
                .Tag("Solo Test", kTagCreating)
                .Hint("Host locally and connect a real UDP ghost P2 that mirrors your movement & animations");
            Button(mp, "Join from Clipboard Invite", {Operation::P2PJoinClipboard})
                .Hint("Copy your friend's Tailscale invite (or 100.x IP:Port) and click here");
            Button(mp, "Join Session", {Operation::P2PJoin})
                .Tag(view.p2pEndpoint, kStatus)
                .Hint("Connect to saved p2p_host:p2p_port");
            Button(mp, view.p2pLanScanning ? "Stop Host Scan" : "Scan for Hosts", {Operation::P2PScanLan})
                .Tag(view.p2pLanScanning ? (view.p2pDiscovered.empty() ? "Scanning..." : std::to_string(view.p2pDiscovered.size()) + " found") : "",
                     view.p2pLanScanning ? (view.p2pDiscovered.empty() ? kTagCreating : kTagOn) : kTagMuted)
                .Hint("Discover active Multiplayer hosts on Tailscale and LAN");
            for (std::size_t idx = 0; idx < view.p2pDiscovered.size(); ++idx) {
                Button(mp, "Join " + view.p2pDiscovered[idx].label, {Operation::P2PJoinDiscovered, idx})
                    .Tag(view.p2pDiscovered[idx].tag, kTagOn)
                    .Hint("One-click join this discovered host");
            }
        } else {
            if (view.p2pIsHost) {
                if (!view.p2pInviteCode.empty()) {
                    mp.Section("Invite: " + view.p2pInviteCode);
                }
                Button(mp, "Copy Invite", {Operation::P2PCopyInvite})
                    .Tag("Ctrl+V", kTagOn)
                    .Hint("Copy your Tailscale P2P invite to clipboard");
                if (view.p2pHasMultipleIps) {
                    Button(mp, "Switch Network IP", {Operation::P2PCycleInviteIp})
                        .Hint("Cycle between Tailscale and other network IPs");
                }
                Button(mp, "Summon all players to me", {Operation::Reunite})
                    .Hint("Teleport all connected players to your location");
                Button(mp, view.p2pGhostActive ? "Stop Ghost Player (Test)" : "Spawn Ghost Player (Test)", {Operation::P2PToggleGhost})
                    .Tag(view.p2pGhostActive ? "Active" : "Test", view.p2pGhostActive ? kTagOn : kTagMuted)
                    .Hint("Connect a real UDP loopback ghost P2 that mirrors your position & animations 2.2m away");
            } else if (view.p2pConnected) {
                Button(mp, "Teleport to Host", {Operation::P2PTeleportToHost})
                    .Hint("Warp your character to the host's current position");
            }
            if (view.p2pConnected && view.clones[0].state == SlotState::Active) {
                Button(mp, view.p2pControlP2 ? "Return Control to P1 (F9)" : "Control P2 / Ghost (Test Anim Sync)",
                       {Operation::P2PToggleControlP2})
                    .Tag(view.p2pControlP2 ? "Controlling P2" : "Off", view.p2pControlP2 ? kTagOn : kTagMuted)
                    .Hint("Drive P2 / Ghost directly with WASD/Shift/Space/Mouse (P1 stands still). Press F9 or click again to return to P1");
                auto& outfitPage = menu_->AddPage("P2 / Ghost Wardrobe & Outfit");
                mp.Submenu("P2 / Ghost Wardrobe & Outfit", outfitPage)
                    .Tag(view.p2pWardrobeReady ? (view.p2pOutfitStatus.empty() ? "Wardrobe" : view.p2pOutfitStatus)
                                               : view.clones[0].character, kStatus)
                    .Hint("Sync P1's exact hair/shirt/pants/shoes or equip wardrobe clothes directly on P2 / Ghost");
                if (view.p2pWardrobeReady) {
                    outfitPage.Section("Full Look Sync (" +
                                       (view.p2pOutfitStatus.empty() ? std::string("Ready") : view.p2pOutfitStatus) + ")");
                    Button(outfitPage, "Copy P1 Full Look (Hair, Piercings, Tattoos)", {Operation::P2PSyncP1Outfit})
                        .Tag("Clone", kTagOn)
                        .Hint("Clones P1's exact hair, hair color, piercings, tattoos, makeup & clothes onto P2 / Ghost");
                    if (view.p2pGhostActive) {
                        Button(outfitPage, "Auto-Sync P1 Full Look to Ghost", {Operation::P2PToggleGhostOutfitSync})
                            .Tag(view.p2pGhostAutoSyncOutfit ? "On" : "Off",
                                 view.p2pGhostAutoSyncOutfit ? kTagOn : kTagMuted)
                            .Hint("ON: Ghost automatically copies P1's hair/tattoos/clothes. OFF: Dress Ghost from Wardrobe");
                    }
                    outfitPage.Section("Change P2 / Ghost Clothes (Wardrobe)");
                    if (view.p2pWardrobeCount > 0) {
                        char itemLabel[96];
                        std::snprintf(itemLabel, sizeof(itemLabel), "Next Item & Equip on P2 (#%d / %d)",
                                      view.p2pWardrobeIndex + 1, view.p2pWardrobeCount);
                        char hashTag[24];
                        std::snprintf(hashTag, sizeof(hashTag), "0x%08X", view.p2pWardrobeSelectedHash);
                        Button(outfitPage, itemLabel, {Operation::P2PWardrobeNext})
                            .Tag(hashTag, kTagOn)
                            .Hint("Cycle forward and immediately equip the next owned clothing/hair item onto P2 / Ghost");
                        Button(outfitPage, "Previous Item & Equip on P2", {Operation::P2PWardrobePrev})
                            .Hint("Cycle backward and immediately equip the previous owned clothing/hair item onto P2 / Ghost");
                        Button(outfitPage, "Re-Equip Selected Item on P2", {Operation::P2PWardrobeEquip})
                            .Tag(view.p2pOutfitStatus.empty() ? "Equip" : view.p2pOutfitStatus, kTagMuted)
                            .Hint("Apply the currently selected wardrobe item again onto P2 / Ghost");
                    } else {
                        Button(outfitPage, "Load Owned Wardrobe Items", {Operation::P2PWardrobeRefresh})
                            .Tag("Scan", kTagCreating)
                            .Hint("Read all clothing & hair items from your GTA VI wardrobe for P2 / Ghost");
                    }
                    Button(outfitPage, "Remove Last Worn Piece from P2", {Operation::P2PWardrobeRemoveLast})
                        .Hint("Takes off the most recently worn clothing layer on P2 / Ghost");
                    if (view.p2pWardrobeCount > 0) {
                        Button(outfitPage, "Refresh Wardrobe List", {Operation::P2PWardrobeRefresh})
                            .Hint("Re-scan your inventory after buying new clothes at a store");
                    }
                }
                outfitPage.Section("Character Model: " + view.clones[0].character);
                Button(outfitPage, "Borrow Nearby NPC Outfit & Hair", {Operation::BorrowNearby, 0})
                    .Tag("Live", kTagOn)
                    .Hint("Copy a nearby pedestrian's full outfit & hairstyle onto P2 / Ghost");
                Button(outfitPage, "Reset to Default Character", {Operation::SetCloneCharacter, 0, -1, 0u})
                    .Hint("Restore P2 / Ghost to the default protagonist model");
                for (const auto& ch : view.clones[0].characters) {
                    const bool current = (ch.name == view.clones[0].character);
                    Button(outfitPage, ch.name, {Operation::SetCloneCharacter, 0, -1, ch.hash})
                        .Tag(current ? "Active" : "", current ? kTagOn : kTagMuted)
                        .Hint("Swap P2 / Ghost to " + ch.name + "'s outfit & hairstyle");
                }
            }
            Button(mp, view.p2pIsHost ? "Stop Host" : "Disconnect", {Operation::P2PDisconnect})
                .Hint("End the current multiplayer session");
        }
        Button(mp, "Sync Time & Weather", {Operation::P2PToggleWorldSync})
            .Tag(view.p2pSyncWorld ? "On" : "Off", view.p2pSyncWorld ? kTagOn : kTagMuted)
            .Hint("Synchronize GTA VI clock and weather from the host");
        if (!view.p2pPeers.empty()) {
            mp.Section("Session Roster:");
            for (const auto& peer : view.p2pPeers) {
                mp.Section(peer.label);
            }
        }

        testingRootIndex_ = -1;
        menu_->RestorePath(path);
        menu_->SetOpen(open);
    }

    std::optional<Command> Handle(shvi::ui::Action action) {
        command_.reset();
        if (menu_) menu_->Handle(action);
        return command_;
    }

    shvi::ui::DrawList Layout() const {
        using namespace shvi::ui;
        if (!IsOpen()) return {};

        constexpr Color panel{13, 14, 18, 178};
        constexpr Color frame{104, 96, 90, 185};
        constexpr Color divider{255, 255, 255, 26};
        constexpr Color rowDivider{255, 255, 255, 19};
        constexpr Color groupDivider{255, 255, 255, 76};
        constexpr Color amber{255, 152, 41, 255};
        constexpr Color amberText{255, 192, 104, 255};
        constexpr Color muted{182, 186, 198, 255};
        constexpr Color white{242, 243, 247, 255};

        Style style;
        style.x = 0.030f;
        style.y = 0.050f;
        style.width = 0.365f;
        style.padX = 0.016f;
        style.headerHeight = 0.074f;
        style.subHeight = 0.047f;
        style.itemHeight = 0.043f;
        style.footerHeight = 0.063f;
        style.titleScale = 0.60f;
        style.subScale = 0.27f;
        style.itemScale = 0.36f;
        style.tagScale = 0.29f;
        style.hintScale = 0.28f;

        const auto& page = menu_->Current();
        const bool isRoot = &page == &menu_->Root();
        if (isRoot) { style.maxVisible = 12; }
        const auto& items = page.Items();
        const int top = menu_->ScrollTop(style);
        const int shown = std::min(style.maxVisible, static_cast<int>(items.size()) - top);
        const float left = style.x + style.padX;
        const float right = style.x + style.width - style.padX;
        const float headBottom = style.y + style.headerHeight;
        const float listTop = headBottom + style.subHeight;
        // No decorative group headers needed for the clean Multiplayer root menu.
        struct Group { int first; const char* caption; };
        constexpr Group groups[] = {{-1, ""}};
        constexpr float groupHeight = 0.018f;
        constexpr float groupScale = 0.22f;
        constexpr Color groupText{muted.r, muted.g, muted.b, 195};
        const float listHeight = shown * style.itemHeight;
        if (isRoot && shown > 0) {
            for (const auto& group : groups) {
                if (group.first >= top && group.first < top + shown) style.itemHeight -= groupHeight / shown;
            }
        }
        const float footerTop = listTop + listHeight + 0.007f;
        const float panelHeight = footerTop + style.footerHeight - style.y;
        const float valueRight = right - 0.020f;

        DrawList draw;
        draw.reserve(320);
        auto rect = [&](float x, float y, float w, float h, Color color) {
            draw.push_back({DrawCmd::Rect, x, y, w, h, color, {}});
        };
        auto text = [&](std::string label, float x, float centerY, float scale,
                        int face, Color color, Align align = Align::Left) {
            draw.push_back({DrawCmd::Text, x, centerY - scale * style.textHeight * 0.5f,
                            0, 0, color, std::move(label), scale, face, align});
        };

        // The engine backend exposes rectangles and text. Use horizontal strips at the
        // corners, with the X radius adjusted for the SDK's layout aspect ratio.
        auto rounded = [&](float x, float y, float w, float h, float radius, Color color) {
            const int slices = std::max(4, static_cast<int>(radius * 600.0f));
            const float step = radius / slices;
            rect(x, y + radius, w, h - 2.0f * radius, color);
            for (int i = 0; i < slices; ++i) {
                const float distance = 1.0f - (i + 0.5f) / slices;
                const float inset = radius * (1.0f - std::sqrt(1.0f - distance * distance)) / style.aspect;
                rect(x + inset, y + i * step, w - 2.0f * inset, step, color);
                rect(x + inset, y + h - (i + 1) * step, w - 2.0f * inset, step, color);
            }
        };
        auto roundedBorder = [&](float x, float y, float w, float h, float radius, float bx, float by, Color color) {
            const int slices = std::max(4, static_cast<int>(radius * 600.0f));
            const float step = radius / slices;
            rect(x, y + radius, bx, h - 2.0f * radius, color);
            rect(x + w - bx, y + radius, bx, h - 2.0f * radius, color);
            for (int i = 0; i < slices; ++i) {
                const float d0 = 1.0f - (i + 0.5f) / slices;
                const float inset0 = radius * (1.0f - std::sqrt(1.0f - d0 * d0)) / style.aspect;
                const float yt = y + i * step;
                const float yb = y + h - (i + 1) * step;
                if (i == 0) {
                    rect(x + inset0, y, w - 2.0f * inset0, by, color);
                    rect(x + inset0, y + h - by, w - 2.0f * inset0, by, color);
                } else {
                    const float dPrev = 1.0f - (i - 0.5f) / slices;
                    const float insetPrev = radius * (1.0f - std::sqrt(1.0f - dPrev * dPrev)) / style.aspect;
                    const float segW = std::max(bx, (insetPrev - inset0) + bx);
                    rect(x + inset0, yt, segW, step, color);
                    rect(x + w - inset0 - segW, yt, segW, step, color);
                    rect(x + inset0, yb, segW, step, color);
                    rect(x + w - inset0 - segW, yb, segW, step, color);
                }
            }
        };
        constexpr float borderY = 0.0012f;
        const float borderX = borderY / style.aspect;
        rounded(style.x + borderX, style.y + borderY, style.width - 2.0f * borderX,
                panelHeight - 2.0f * borderY, 0.020f - borderY, panel);
        roundedBorder(style.x, style.y, style.width, panelHeight, 0.020f, borderX, borderY, frame);

        const float headerMid = style.y + style.headerHeight * 0.5f;
        constexpr int logoSlices = 24;
        const float logoStep = 0.029f / logoSlices;
        for (int slash = 0; slash < 2; ++slash) {
            for (int i = 0; i < logoSlices; ++i) {
                const float slant = 0.0054f * (1.0f - (i + 0.5f) / logoSlices);
                rect(left + slash * 0.0081f + slant, headerMid - 0.0145f + i * logoStep,
                     0.0046f, logoStep, amber);
            }
        }
        text(menu_->Root().Title(), left + 0.026f, headerMid, style.titleScale, font::Bold, white);
        rect(left, headBottom, right - left, borderY, divider);

        const float subMid = (headBottom + listTop) * 0.5f;
        const auto [position, total] = menu_->Position();
        const std::string count = std::to_string(position) + " / " + std::to_string(total);
        const std::string caption = isRoot ? "M A I N   M E N U" : menu_->Breadcrumb();
        const float countWidth = TextWidth(count, style.subScale, font::Regular, style);
        text(FitText(caption, right - left - countWidth - 0.014f, style.subScale, font::Bold, style),
             left, subMid, style.subScale, font::Bold, muted);
        text(count, right, subMid, style.subScale, font::Regular, muted, Align::Right);

        const int cursor = menu_->Cursor();
        const Item* active = cursor >= 0 && cursor < static_cast<int>(items.size()) ? &items[cursor] : nullptr;
        const bool hasSelection = active && active->Selectable();
        float headingsHeight = 0.0f;
        for (int row = 0; row < shown; ++row) {
            const int index = top + row;
            const Item& item = items[static_cast<std::size_t>(index)];
            const bool selected = hasSelection && index == cursor;
            const float labelX = left + (isRoot ? 0.028f : 0.0f);
            float rowY = listTop + row * style.itemHeight + headingsHeight;
            const char* heading = nullptr;
            if (isRoot) {
                for (const auto& group : groups) {
                    if (group.first == index) heading = group.caption;
                }
            }
            if (heading) {
                const float mid = rowY + groupHeight * 0.5f;
                const float lineY = mid - borderY * 0.75f;
                const float gap = 0.006f;
                const float after = labelX + TextWidth(heading, groupScale, font::Bold, style) + gap;
                rect(left, lineY, labelX - gap - left, borderY * 1.5f, groupDivider);
                text(heading, labelX, mid, groupScale, font::Bold, groupText);
                rect(after, lineY, right - after, borderY * 1.5f, groupDivider);
                headingsHeight += groupHeight;
                rowY += groupHeight;
            }
            const float centerY = rowY + style.itemHeight * 0.5f;
            if (selected) {
                const float x = left - 0.006f;
                const float y = rowY + 0.002f;
                const float w = right - x + 0.006f;
                const float h = style.itemHeight - 0.004f;
                constexpr Color base{34, 26, 20, 145};
                rounded(x - 0.0012f, y - 0.0015f, 0.0064f, h + 0.003f, 0.004f, {255, 139, 30, 42});
                rounded(x, y, 0.0036f, h, 0.0025f, amber);
                // Small color increments keep the warm fade smooth while staying translucent
                constexpr int bands = 64;
                constexpr float shadeStart = 0.0036f;
                const float shadeWidth = std::max(0.05f, w - shadeStart);
                const float step = shadeWidth / bands;
                for (int i = 0; i < bands; ++i) {
                    const float remaining = 1.0f - static_cast<float>(i) / (bands - 1);
                    const float weight = remaining * remaining;
                    const Color shade{static_cast<std::uint8_t>(base.r + 120 * weight),
                                      static_cast<std::uint8_t>(base.g + 58 * weight),
                                      static_cast<std::uint8_t>(base.b + 8 * weight),
                                      static_cast<std::uint8_t>(92 + 108 * weight)};
                    rect(x + shadeStart + i * step, y, step, h, shade);
                }
            }
            if (!heading && !selected && (row == 0 || !hasSelection || index - 1 != cursor)) {
                rect(left, rowY, right - left, borderY, isRoot && row > 0 ? rowDivider : divider);
            }

            if (isRoot) {
                DrawRootIcon(draw, index, left + 0.005f, centerY, selected ? amberText : muted, style.aspect);
            }

            float labelRight = right;
            if (item.kind == Item::Submenu) {
                text(">", right, centerY, style.itemScale, font::Regular,
                     selected ? white : muted, Align::Right);
            }
            if (!item.tag.empty()) {
                const bool warm = item.tagColor == kTagActive || item.tagColor == kTagOn;
                const bool danger = item.tagColor == kTagDowned;
                const Color ink = warm ? amberText : danger ? Color{255, 154, 154, 255} : white;
                const std::string tag = FitText(item.tag, style.width * 0.37f, style.tagScale, font::Regular, style);
                const float tagWidth = std::max(0.030f, TextWidth(tag, style.tagScale, font::Regular, style) + 0.014f);
                constexpr float tagHeight = 0.026f;
                const float tagX = valueRight - tagWidth;
                rounded(tagX, centerY - tagHeight * 0.5f, tagWidth, tagHeight, tagHeight * 0.5f, item.tagColor);
                text(tag, tagX + tagWidth * 0.5f, centerY, style.tagScale, font::Regular, ink, Align::Center);
                labelRight = tagX - 0.010f;
            } else if (item.kind == Item::Submenu) {
                labelRight = valueRight;
            }

            const bool section = item.kind == Item::Section;
            const float scale = section ? style.subScale : style.itemScale;
            const int face = selected || section ? font::Bold : font::Regular;
            text(FitText(item.label, labelRight - labelX, scale, face, style), labelX, centerY,
                 scale, face, section || (item.dim && !selected) ? muted : white);
        }

        if (static_cast<int>(items.size()) > shown) {
            const float track = listHeight;
            const float thumb = track * shown / items.size();
            const float thumbY = listTop + track * top / items.size();
            rect(right + 0.007f, listTop, 0.0015f, track, divider);
            rect(right + 0.007f, thumbY, 0.0015f, thumb, amber);
        }

        rect(left, footerTop, right - left, borderY, divider);
        const float footerMid = footerTop + style.footerHeight * 0.5f;
        if (active && !active->hint.empty()) {
            text(FitText(active->hint, right - left, style.hintScale, font::Regular, style),
                 left, footerMid, style.hintScale, font::Regular, muted);
        } else {
            auto keycap = [&](const char* key, float x, float w, Color edge, Color ink) {
                constexpr float h = 0.028f;
                const float y = footerMid - h * 0.5f;
                rounded(x + borderX, y + borderY, w - 2.0f * borderX, h - 2.0f * borderY,
                        0.007f - borderY, {18, 20, 26, 150});
                roundedBorder(x, y, w, h, 0.007f, borderX, borderY, edge);
                text(key, x + w * 0.5f, footerMid, style.hintScale, font::Regular, ink, Align::Center);
            };
            float backX = left;
            if (hasSelection) {
                keycap("Enter", left, 0.033f, amber, amberText);
                text(active->kind == Item::Submenu ? "Open" : "Run", left + 0.040f, footerMid,
                     style.hintScale, font::Regular, muted);
                rect(left + 0.071f, footerMid - 0.009f, borderX, 0.018f, frame);
                backX += 0.082f;
            }
            keycap("Backspace", backX, 0.053f, frame, white);
            text("Back", backX + 0.061f, footerMid, style.hintScale, font::Regular, muted);
        }
        return draw;
    }

    static shvi::ui::DrawList AppearancePrompt(std::size_t slot, const std::string& instruction) {
        using Cmd = shvi::ui::DrawCmd;
        return {
            {Cmd::Rect, 0.032f, 0.055f, 0.41f, 0.112f, {13, 14, 18, 185}, {}},
            {Cmd::Text, 0.046f, 0.070f, 0, 0, {250, 248, 242, 255}, std::string("Borrow appearance for ") + slot_tag(slot)},
            {Cmd::Text, 0.046f, 0.100f, 0, 0, {218, 178, 96, 255}, instruction},
            {Cmd::Text, 0.046f, 0.130f, 0, 0, {158, 154, 144, 255}, "Left/Right or LB/RB: switch NPC | Enter/A: confirm | Backspace/B: cancel"},
            {Cmd::Rect, 0.032f, 0.055f, 0.41f, 0.0024f, {218, 178, 96, 255}, {}}
        };
    }

    static void AppendReticle(shvi::ui::DrawList& out, float sx, float sy, shvi::ui::Color color, const char* label) {
        using Cmd = shvi::ui::DrawCmd;
        constexpr float kArm = 0.0085f;
        constexpr float kThickX = 0.0018f;
        constexpr float kThickY = 0.0032f;
        constexpr float kGap = 0.0040f;
        out.push_back({Cmd::Rect, sx - kGap - kArm, sy - kThickY * 0.5f, kArm, kThickY, color, {}});
        out.push_back({Cmd::Rect, sx + kGap, sy - kThickY * 0.5f, kArm, kThickY, color, {}});
        out.push_back({Cmd::Rect, sx - kThickX * 0.5f, sy - kGap - kArm * 1.6f, kThickX, kArm * 1.6f, color, {}});
        out.push_back({Cmd::Rect, sx - kThickX * 0.5f, sy + kGap, kThickX, kArm * 1.6f, color, {}});
        if (label && *label) {
            out.push_back({Cmd::Text, sx + kGap + kArm + 0.003f, sy - 0.011f, 0, 0, color, label});
        }
    }

private:
    static void DrawRootIcon(shvi::ui::DrawList& draw, int index, float x, float centerY,
                             shvi::ui::Color color, float aspect) {
        // Monochrome icons, drawn as horizontal runs to use the existing backend.
        static constexpr const char* icons[][10] = {
            { "..........", "..######..", ".#......#.", ".#.#..#.#.", "#.###....#", "#..#...#.#", "#........#", "##.####.##", ".##....##.", ".........." }, // Controller
            { "..##..##..", ".#..##..#.", ".#..##..#.", "..##..##..", "..........", ".####.###.", "#....#...#", "#....#...#", "#....#...#", ".........." }, // Clones
            { ".......##.", "......#..#", ".....#...#", "....#...#.", "...#.#.#..", "..#.#.#...", ".#...#....", "#...#.....", "#..#......", ".##......." }, // Link
            { "....##....", "..##..##..", "##......##", "#.##..##.#", "#...##...#", "#...##...#", "#...##...#", ".##.##.##.", "...####...", ".........." }, // Pickups
            { "..##..##..", ".#..##..#.", "#........#", "#.#....#.#", ".##....##.", "..#....#..", "..#....#..", "..#....#..", "..######..", ".........." }, // Shirt
            { "..........", "...####...", "###....###", "#........#", "#...##...#", "#..#..#..#", "#..#..#..#", "#...##...#", "##########", ".........." }, // Camera
            { "...####...", "....##....", "....##....", "....##....", "...#..#...", "..#....#..", ".#......#.", "#..####..#", "#........#", ".########." }, // Testing
            { "....##....", "..#....#..", ".#......#.", "..........", "#...##...#", "#...##...#", "..........", ".#......#.", "..#....#..", "....##...." }, // Friendly Fire
            { "..........", ".###..###.", "##########", "##########", ".########.", "..######..", "...####...", "....##....", "..........", ".........." }, // Health Bars
            { "..#...#...", ".###.###..", ".###.###..", ".###.###..", ".###.###..", ".###.###..", ".###.###..", "..........", ".###.###..", ".........." }, // Ammo
        };
        constexpr std::array iconForRow{0, 1, 1, 1, 2, 5, 8, 9, 3, 7, 9, 1, 4, 6, 0};
        if (static_cast<std::size_t>(index) >= iconForRow.size()) return;
        constexpr float pixelY = 0.0022f;
        const float pixelX = pixelY / aspect;
        const auto& icon = icons[iconForRow[index]];
        for (int row = 0; row < 10; ++row) {
            int column = 0;
            while (column < 10) {
                if (icon[row][column] != '#') {
                    ++column;
                    continue;
                }
                const int start = column;
                while (column < 10 && icon[row][column] == '#') ++column;
                draw.push_back({shvi::ui::DrawCmd::Rect, x + start * pixelX,
                                centerY + (row - 5) * pixelY, (column - start) * pixelX, pixelY, color, {}});
            }
        }
    }

    shvi::ui::Page& Button(shvi::ui::Page& page, const std::string& name, Command command) {
        return page.Button(name, [this, command] { command_ = command; });
    }

    static constexpr shvi::ui::Color kStatus{38, 40, 48, 240};
    static constexpr shvi::ui::Color kTagActive{84, 54, 18, 242};
    static constexpr shvi::ui::Color kTagDowned{84, 26, 30, 242};
    static constexpr shvi::ui::Color kTagCreating{84, 54, 18, 242};
    static constexpr shvi::ui::Color kTagFailed{84, 26, 30, 242};
    static constexpr shvi::ui::Color kTagOn{58, 40, 16, 240};
    static constexpr shvi::ui::Color kTagMuted{36, 38, 46, 238};
    int testingRootIndex_ = -1;
    std::optional<View> view_;
    std::unique_ptr<shvi::ui::Menu> menu_;
    std::optional<Command> command_;
};

} // namespace coop_menu
