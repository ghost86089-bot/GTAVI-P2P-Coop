#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace coop_p2p {

inline constexpr std::uint32_t kProtocolMagic = 0x50325034u; // "4P2P"
inline constexpr std::uint16_t kProtocolVersion = 3;
inline constexpr std::uint16_t kDefaultPort = 7777;
inline constexpr int kMaxPlayers = 4; // Slot 0 = Host (P1), Slots 1..3 = Peers (P2..P4)
inline constexpr int kMaxRemoteSlots = 3;
inline constexpr std::uint64_t kPeerTimeoutMs = 20000;
inline constexpr std::uint64_t kHeartbeatIntervalMs = 1000;
inline constexpr std::uint64_t kWorldSyncIntervalMs = 2000;
inline constexpr std::uint64_t kJoinRetryIntervalMs = 1000;
inline constexpr int kDefaultTickHz = 60;
inline constexpr std::size_t kMaxNameLen = 23;

enum class Mode : std::uint8_t {
    Off = 0,
    Host = 1,
    Client = 2
};

enum class ConnectionState : std::uint8_t {
    Disconnected = 0,
    Hosting = 1,
    Connecting = 2,
    Connected = 3
};

struct Vec3f {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

namespace PlayerFlags {
inline constexpr std::uint32_t kInVehicle   = 1u << 0;
inline constexpr std::uint32_t kIsDriver    = 1u << 1;
inline constexpr std::uint32_t kIsAiming    = 1u << 2;
inline constexpr std::uint32_t kIsFiring    = 1u << 3;
inline constexpr std::uint32_t kIsDead      = 1u << 4;
inline constexpr std::uint32_t kIsSprinting = 1u << 5;
inline constexpr std::uint32_t kIsWalking   = 1u << 6;
inline constexpr std::uint32_t kIsJumping   = 1u << 7;
inline constexpr std::uint32_t kIsRagdoll   = 1u << 8;
inline constexpr std::uint32_t kIsCrouching = 1u << 9;
inline constexpr std::uint32_t kIsRunning     = 1u << 10;
inline constexpr std::uint32_t kIsFalling     = 1u << 11;
inline constexpr std::uint32_t kIsMelee       = 1u << 12;
inline constexpr std::uint32_t kIsClimbing    = 1u << 13;
inline constexpr std::uint32_t kIsInteracting = 1u << 14;
inline constexpr std::uint32_t kIsReloading   = 1u << 15;
inline constexpr std::uint32_t kIsSwimming    = 1u << 16;
inline constexpr std::uint32_t kIsInCover     = 1u << 17;
inline constexpr std::uint32_t kIsParachuting = 1u << 18;
inline constexpr std::uint32_t kIsUsingPhone  = 1u << 19;
} // namespace PlayerFlags

enum class AnimState : std::uint8_t {
    Idle      = 0,
    Walk      = 1,
    Run       = 2,
    Sprint    = 3,
    Jump      = 4,
    Fall      = 5,
    Land      = 6,
    Crouch    = 7,
    Aim       = 8,
    Combat    = 9,
    Ragdoll   = 10,
    Dead      = 11,
    InVehicle = 12,
    Interact  = 13,
    Climb     = 14,
    Cover     = 15,
    Swim      = 16,
    Parachute = 17,
    Reload    = 18,
    Phone     = 19
};

const char* AnimStateName(AnimState state);

struct PlayerState {
    std::uint8_t slot = 0; // 0..3
    std::uint32_t sequence = 0;
    std::uint64_t timestampMs = 0; // Sender monotonic timestamp (ms)
    std::uint32_t flags = 0;
    AnimState animState = AnimState::Idle;
    Vec3f pos{};
    Vec3f vel{};
    float heading = 0.0f; // RADIANS [0, 2*pi), matching GTA VI build 1794606036 GET_ENTITY_HEADING
    float moveBlend = 0.0f;
    float playbackRate = 1.0f; // Animation playback speed multiplier (0.5..2.0)
    std::uint32_t interactionHash = 0; // Active GTA VI item/NPC interaction hash if any
    Vec3f aimTarget{};
    std::uint32_t weaponHash = 0;
    std::int32_t ammo = 0;
    std::int16_t health = 200;
    std::int16_t maxHealth = 200;
    std::uint32_t modelHash = 0;
    std::uint32_t charHash = 0;
    std::uint32_t outfitHash = 0;
    // Vehicle info (valid when flags & kInVehicle)
    std::uint32_t vehNetId = 0;
    std::uint32_t vehModel = 0;
    std::int8_t vehSeat = -2;
    Vec3f vehPos{};
    Vec3f vehRot{};
    Vec3f vehVel{};
};

// Reliable animation & interaction transition event (sent with redundant UDP retransmission
// and deduplicated per-slot by eventSeq so transitions never get lost or stuck).
struct AnimTransitionEvent {
    std::uint8_t slot = 0;
    std::uint32_t eventSeq = 0;
    std::uint64_t timestampMs = 0;
    AnimState fromState = AnimState::Idle;
    AnimState toState = AnimState::Idle;
    std::uint32_t animFlags = 0;
    std::uint32_t interactionHash = 0;
    std::uint32_t weaponHash = 0;
    float heading = 0.0f;
    float moveBlend = 0.0f;
    float playbackRate = 1.0f;
    Vec3f pos{};
};

struct AnimSyncDiagnostics {
    std::uint8_t slot = 0;
    AnimState lastReceivedState = AnimState::Idle;
    std::uint32_t lastReceivedStateSeq = 0;
    std::uint32_t lastReceivedAnimSeq = 0;
    std::uint64_t lastAnimTimestampMs = 0;
    std::uint32_t transitionCount = 0;
    std::uint32_t outOfOrderDrops = 0;
    std::uint32_t latencyMs = 0;
};

struct WorldState {
    std::uint8_t hour = 12;
    std::uint8_t minute = 0;
    std::uint8_t second = 0;
    std::uint8_t flags = 0; // bit 0: friendlyFire, bit 1: infiniteAmmo
    std::uint32_t weatherHash = 0;
};

struct ShotEvent {
    std::uint8_t shooterSlot = 0;
    std::uint32_t eventSeq = 0;
    std::uint32_t weaponHash = 0;
    Vec3f origin{};
    Vec3f target{};
};

struct TeleportEvent {
    std::uint8_t initiatorSlot = 0;
    std::uint32_t eventSeq = 0;
    Vec3f targetPos{};
    float heading = 0.0f;
};

struct DamageEvent {
    std::uint8_t attackerSlot = 0;
    std::uint8_t victimSlot = 0;
    std::uint32_t eventSeq = 0;
    std::int16_t amount = 0;
    std::uint32_t weaponHash = 0;
};

struct PeerInfo {
    bool connected = false;
    std::uint8_t slot = 0; // 0..3
    std::string name;
    std::uint32_t pingMs = 0;
    std::uint64_t lastSeenMs = 0;
    bool hasState = false;
    PlayerState latestState{};
};

struct Config {
    Mode mode = Mode::Off;
    std::string hostAddress = "127.0.0.1";
    std::uint16_t port = kDefaultPort;
    std::string playerName = "Player";
    bool syncWorld = true;
    int tickHz = kDefaultTickHz;
};

enum class PacketType : std::uint8_t {
    JoinRequest  = 1,
    JoinAccept   = 2,
    JoinReject   = 3,
    Disconnect   = 4,
    PlayerState  = 5,
    WorldSync    = 6,
    ShotEvent    = 7,
    Teleport     = 8,
    Damage       = 9,
    Ping         = 10,
    Pong         = 11,
    RosterUpdate = 12,
    DiscoverReq  = 13,
    DiscoverResp = 14,
    ServerShutdown = 15,
    AnimEvent    = 16,
    OutfitSync   = 17
};

inline constexpr std::size_t kMaxOutfitPieces = 64;

struct OutfitPieceWire {
    std::uint32_t item = 0;
    std::uint32_t category = 0;
    std::array<std::uint8_t, 12> key{};
};

struct OutfitSyncState {
    std::uint8_t slot = 0;
    std::uint32_t outfitSeq = 0;
    std::uint32_t modelHash = 0;
    std::vector<OutfitPieceWire> pieces;
};

struct DiscoveredHost {
    std::string address;
    std::uint16_t port = kDefaultPort;
    std::string hostName;
    std::uint8_t playerCount = 1;
    std::uint8_t maxPlayers = kMaxPlayers;
    std::uint64_t lastSeenMs = 0;
};

// Timestamped snapshot ring buffer that smoothly interpolates and extrapolates
// remote peer transforms (position, velocity, radian heading, moveBlend) between updates.
class PeerInterpolator {
public:
    static constexpr std::size_t kMaxSnapshots = 16;
    static constexpr std::uint64_t kDefaultInterpDelayMs = 16;

    void Reset();
    void SetInterpDelayMs(std::uint64_t delayMs);
    std::uint64_t InterpDelayMs() const { return interpDelayMs_; }
    std::size_t BufferedCount() const { return count_; }
    void PushSnapshot(const PlayerState& state, std::uint64_t arrivalMs);
    bool Sample(std::uint64_t nowMs, PlayerState& out) const;

private:
    struct Snapshot {
        PlayerState state{};
        std::uint64_t arrivalMs = 0;
    };

    std::array<Snapshot, kMaxSnapshots> buffer_{};
    std::size_t head_ = 0; // Index of oldest snapshot
    std::size_t count_ = 0;
    std::uint64_t interpDelayMs_ = kDefaultInterpDelayMs;
};

float NormalizeHeadingRad(float rad);
float WrapHeadingDeltaRad(float deltaRad);
float LerpHeadingRad(float a, float b, float t);

// Serialization helpers (exposed for unit tests).
std::vector<std::uint8_t> EncodePlayerState(std::uint32_t sessionId, const PlayerState& state);
bool DecodePlayerState(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, PlayerState& out);

std::vector<std::uint8_t> EncodeWorldState(std::uint32_t sessionId, const WorldState& world);
bool DecodeWorldState(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, WorldState& out);

std::vector<std::uint8_t> EncodeShotEvent(std::uint32_t sessionId, const ShotEvent& ev);
bool DecodeShotEvent(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, ShotEvent& out);

std::vector<std::uint8_t> EncodeTeleportEvent(std::uint32_t sessionId, const TeleportEvent& ev);
bool DecodeTeleportEvent(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, TeleportEvent& out);

std::vector<std::uint8_t> EncodeAnimTransitionEvent(std::uint32_t sessionId, const AnimTransitionEvent& ev);
bool DecodeAnimTransitionEvent(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, AnimTransitionEvent& out);

std::vector<std::uint8_t> EncodeOutfitSync(std::uint32_t sessionId, const OutfitSyncState& outfit);
bool DecodeOutfitSync(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, OutfitSyncState& out);

Mode ParseMode(std::string_view value);
const char* ModeKey(Mode mode);

// Host Invite & Tailscale P2P helpers (IPv4 detection, Tailscale peer discovery, invite codes, clipboard).
bool IsTailscaleIpv4(std::string_view ip);
std::vector<std::string> ParseTailscaleStatusPeers(std::string_view statusOutput, std::string_view selfIp = {});
std::vector<std::string> GetTailscalePeerIpv4s(std::string_view selfIp = {});
std::vector<std::string> GetLocalIpv4Addresses();
std::string FormatInvite(std::string_view hostIp, std::uint16_t port, std::uint32_t sessionId = 0);
bool ParseInvite(std::string_view raw, std::string& outHost, std::uint16_t& outPort);
bool CopyTextToClipboard(std::string_view text);
std::string ReadTextFromClipboard();

// Manages a dedicated background p2p_server.exe process spawned when hosting.
class ServerProcess {
public:
    ServerProcess() = default;
    ~ServerProcess();

    ServerProcess(const ServerProcess&) = delete;
    ServerProcess& operator=(const ServerProcess&) = delete;

    // Launches p2p_server.exe on `port`. Searches common folders around `searchDir`.
    bool Start(std::uint16_t port, std::string_view hostName, const std::string& searchDir, std::string& outError);
    void Stop();
    bool IsRunning() const;
    std::uint16_t Port() const { return port_; }
    std::string ExecutablePath() const { return exePath_; }

private:
    void* processHandle_ = nullptr;
    std::uint16_t port_ = 0;
    std::string exePath_;
};

// Non-blocking UDP peer-to-peer session supporting 2 to 4 players.
// Slot 0 is always the Host (P1); Slots 1..3 are remote clients (P2..P4).
// On every machine, the local player has `LocalSlot()` in 0..3, and the remaining
// connected players map deterministically to clone slots 0..2 via `RemoteCloneSlot()`.
class Session {
public:
    Session();
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool StartHost(std::uint16_t port, std::string_view playerName, std::uint64_t nowMs);
    bool StartClient(std::string_view hostIp, std::uint16_t port, std::string_view playerName, std::uint64_t nowMs, bool asServerHost = false);
    void Stop();

    bool IsActive() const { return state_ != ConnectionState::Disconnected; }
    bool IsHost() const { return state_ == ConnectionState::Hosting || (asServerHost_ && localSlot_ == 0 && state_ == ConnectionState::Connected); }
    bool IsClient() const { return !asServerHost_ && (state_ == ConnectionState::Connecting || state_ == ConnectionState::Connected); }
    bool IsServerHostMode() const { return asServerHost_; }
    bool IsConnected() const { return state_ == ConnectionState::Hosting || state_ == ConnectionState::Connected; }
    ConnectionState State() const { return state_; }
    std::uint8_t LocalSlot() const { return localSlot_; }
    std::uint16_t BoundPort() const { return boundPort_; }
    std::uint32_t SessionId() const { return sessionId_; }
    const std::string& LastError() const { return lastError_; }
    std::uint64_t PacketsSent() const { return packetsSent_; }
    std::uint64_t PacketsReceived() const { return packetsReceived_; }
    int LastSocketError() const { return lastSocketError_; }
    void SetLogCallback(std::function<void(const std::string&)> cb) { logCallback_ = std::move(cb); }
    int ConnectedPlayerCount() const;

    // Maps a remote peer slot (0..3, != localSlot_) to a local clone slot index (0..2).
    int PeerSlotToCloneSlot(std::uint8_t peerSlot) const;
    // Inverse mapping: given a clone slot index (0..2), returns the remote peer slot (0..3) or -1.
    int CloneSlotToPeerSlot(std::size_t cloneSlot) const;

    // Call once per game tick. Polls incoming UDP packets, handles handshakes, heartbeats,
    // timeouts, and broadcasts local state at `tickHz`.
    void Poll(std::uint64_t nowMs, const PlayerState& localState, int tickHz = kDefaultTickHz);

    // Host-only: broadcast world clock, weather, and session rules.
    void BroadcastWorldState(std::uint64_t nowMs, const WorldState& world, bool force = false);

    // Broadcast a gunshot event to all peers.
    void SendShot(const Vec3f& origin, const Vec3f& target, std::uint32_t weaponHash);

    // Host: summon all peers to pos. Client: request/broadcast teleport.
    void SendTeleport(const Vec3f& pos, float heading);

    // Send a friendly-fire damage event to a specific victim slot.
    void SendDamage(std::uint8_t victimSlot, std::int16_t amount, std::uint32_t weaponHash);

    // Send a reliable animation / interaction transition event (transmitted immediately +
    // redundantly retransmitted twice to survive UDP packet loss without duplicates).
    void SendAnimTransition(std::uint64_t nowMs, const AnimTransitionEvent& ev);

    // Broadcast a full worn-piece outfit snapshot (12-byte piece keys) reliably to all peers.
    void SendOutfitSync(std::uint64_t nowMs, const OutfitSyncState& outfit);

    // Inspect peer roster, diagnostics, and interpolated state.
    const std::array<PeerInfo, kMaxPlayers>& Peers() const { return peers_; }
    const std::array<AnimSyncDiagnostics, kMaxPlayers>& AnimDiagnostics() const { return animDiag_; }
    bool SampleRemotePeer(std::uint8_t peerSlot, std::uint64_t nowMs, PlayerState& out) const;

    // Consume queued incoming events since last tick.
    std::vector<ShotEvent> ConsumeShots();
    std::optional<TeleportEvent> ConsumeTeleport();
    std::vector<DamageEvent> ConsumeDamageEvents();
    std::optional<WorldState> ConsumeWorldState();
    std::vector<AnimTransitionEvent> ConsumeAnimTransitions();
    std::vector<OutfitSyncState> ConsumeOutfitSyncs();

    // LAN auto-discovery: broadcast a discovery probe on UDP `port` and poll responses.
    void StartLanScan(std::uint16_t port, std::uint64_t nowMs);
    void PollLanScan(std::uint64_t nowMs);
    void StopLanScan();
    const std::vector<DiscoveredHost>& DiscoveredHosts() const { return discoveredHosts_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;

    ConnectionState state_ = ConnectionState::Disconnected;
    bool asServerHost_ = false;
    std::uint8_t localSlot_ = 0;
    std::uint16_t boundPort_ = 0;
    std::uint32_t sessionId_ = 0;
    std::string localName_ = "Player";
    std::string lastError_;

    std::uint32_t txStateSeq_ = 0;
    std::uint32_t txEventSeq_ = 0;
    std::uint32_t txAnimSeq_ = 0;
    std::uint32_t txOutfitSeq_ = 0;
    std::uint64_t lastStateSendMs_ = 0;
    std::uint64_t lastHeartbeatMs_ = 0;
    std::uint64_t lastWorldSendMs_ = 0;
    std::uint64_t lastJoinSendMs_ = 0;
    std::uint64_t packetsSent_ = 0;
    std::uint64_t packetsReceived_ = 0;
    int lastSocketError_ = 0;
    std::function<void(const std::string&)> logCallback_;
    std::string lastLogThrottle_;
    std::uint64_t lastJoinLogMs_ = 0;

    std::array<PeerInfo, kMaxPlayers> peers_{};
    std::array<PeerInterpolator, kMaxPlayers> interps_{};
    std::array<std::uint32_t, kMaxPlayers> lastEventSeq_{};
    std::array<std::uint32_t, kMaxPlayers> lastAnimEventSeq_{};
    std::array<std::uint32_t, kMaxPlayers> lastOutfitSeq_{};
    std::array<AnimSyncDiagnostics, kMaxPlayers> animDiag_{};

    struct PendingAnimResend {
        std::vector<std::uint8_t> packet;
        std::uint64_t nextSendMs = 0;
        int remaining = 0;
    };
    std::vector<PendingAnimResend> animResends_;

    std::vector<ShotEvent> pendingShots_;
    std::optional<TeleportEvent> pendingTeleport_;
    std::vector<DamageEvent> pendingDamage_;
    std::optional<WorldState> pendingWorld_;
    std::vector<AnimTransitionEvent> pendingAnimEvents_;
    std::vector<OutfitSyncState> pendingOutfitSyncs_;
    std::vector<DiscoveredHost> discoveredHosts_;
    std::vector<std::string> cachedTailscalePeers_;
    std::uint64_t lastTailscaleRefreshMs_ = 0;
    std::uint16_t scanPort_ = kDefaultPort;
    std::uint64_t lastScanBroadcastMs_ = 0;

    void ResetState();
    void Log(const std::string& msg) const;
    void HandlePacket(const std::uint8_t* data, std::size_t len, const void* senderAddr, int senderAddrLen, std::uint64_t nowMs);
    void SendRosterToAll();
    void RelayToOthers(const std::uint8_t* data, std::size_t len, int excludeSlot);
    void SendToHost(const std::uint8_t* data, std::size_t len);
    void SendToPeer(int slot, const std::uint8_t* data, std::size_t len);
};

} // namespace coop_p2p
