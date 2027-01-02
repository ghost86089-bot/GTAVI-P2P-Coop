#include "coop_p2p.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <iphlpapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

namespace coop_p2p {
namespace {

constexpr std::size_t kHeaderSize = 12; // magic(4) + version(2) + type(1) + reserved(1) + sessionId(4)
constexpr float kTeleportSnapDistSq = 10.0f * 10.0f;
constexpr std::uint64_t kMaxExtrapMs = 180;
constexpr float kPiF = 3.14159265358979323846f;
constexpr float kTwoPiF = 6.28318530717958647692f;
constexpr float kMaxValidCoord = 50000.0f;
constexpr float kMaxValidVel = 250.0f;

struct Writer {
    std::vector<std::uint8_t> buf;

    void u8(std::uint8_t v) { buf.push_back(v); }
    void i8(std::int8_t v) { buf.push_back(static_cast<std::uint8_t>(v)); }
    void u16(std::uint16_t v) {
        buf.push_back(static_cast<std::uint8_t>(v & 0xFF));
        buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    void i16(std::int16_t v) { u16(static_cast<std::uint16_t>(v)); }
    void u32(std::uint32_t v) {
        buf.push_back(static_cast<std::uint8_t>(v & 0xFF));
        buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
        buf.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
        buf.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
    }
    void i32(std::int32_t v) { u32(static_cast<std::uint32_t>(v)); }
    void u64(std::uint64_t v) {
        u32(static_cast<std::uint32_t>(v & 0xFFFFFFFFull));
        u32(static_cast<std::uint32_t>((v >> 32) & 0xFFFFFFFFull));
    }
    void f32(float v) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        u32(bits);
    }
    void vec3(const Vec3f& v) { f32(v.x); f32(v.y); f32(v.z); }
    void str24(std::string_view s) {
        const std::size_t n = std::min(s.size(), kMaxNameLen);
        u8(static_cast<std::uint8_t>(n));
        for (std::size_t i = 0; i < n; ++i) u8(static_cast<std::uint8_t>(s[i]));
        for (std::size_t i = n; i < kMaxNameLen; ++i) u8(0);
    }
    void header(PacketType type, std::uint32_t sessionId) {
        u32(kProtocolMagic);
        u16(kProtocolVersion);
        u8(static_cast<std::uint8_t>(type));
        u8(0);
        u32(sessionId);
    }
};

struct Reader {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t pos = 0;

    bool ok(std::size_t n) const { return pos + n <= size; }
    bool u8(std::uint8_t& out) {
        if (!ok(1)) return false;
        out = data[pos++];
        return true;
    }
    bool i8(std::int8_t& out) {
        std::uint8_t v = 0;
        if (!u8(v)) return false;
        out = static_cast<std::int8_t>(v);
        return true;
    }
    bool u16(std::uint16_t& out) {
        if (!ok(2)) return false;
        out = static_cast<std::uint16_t>(data[pos]) |
              (static_cast<std::uint16_t>(data[pos + 1]) << 8);
        pos += 2;
        return true;
    }
    bool i16(std::int16_t& out) {
        std::uint16_t v = 0;
        if (!u16(v)) return false;
        out = static_cast<std::int16_t>(v);
        return true;
    }
    bool u32(std::uint32_t& out) {
        if (!ok(4)) return false;
        out = static_cast<std::uint32_t>(data[pos]) |
              (static_cast<std::uint32_t>(data[pos + 1]) << 8) |
              (static_cast<std::uint32_t>(data[pos + 2]) << 16) |
              (static_cast<std::uint32_t>(data[pos + 3]) << 24);
        pos += 4;
        return true;
    }
    bool i32(std::int32_t& out) {
        std::uint32_t v = 0;
        if (!u32(v)) return false;
        out = static_cast<std::int32_t>(v);
        return true;
    }
    bool u64(std::uint64_t& out) {
        std::uint32_t lo = 0, hi = 0;
        if (!u32(lo) || !u32(hi)) return false;
        out = static_cast<std::uint64_t>(lo) | (static_cast<std::uint64_t>(hi) << 32);
        return true;
    }
    bool f32(float& out) {
        std::uint32_t bits = 0;
        if (!u32(bits)) return false;
        std::memcpy(&out, &bits, sizeof(out));
        return std::isfinite(out);
    }
    bool vec3(Vec3f& out) { return f32(out.x) && f32(out.y) && f32(out.z); }
    bool str24(std::string& out) {
        std::uint8_t n = 0;
        if (!u8(n) || !ok(kMaxNameLen)) return false;
        const std::size_t len = std::min<std::size_t>(n, kMaxNameLen);
        out.assign(reinterpret_cast<const char*>(data + pos), len);
        pos += kMaxNameLen;
        return true;
    }
    bool header(PacketType& type, std::uint32_t& sessionId) {
        std::uint32_t magic = 0;
        std::uint16_t version = 0;
        std::uint8_t rawType = 0, reserved = 0;
        if (!u32(magic) || !u16(version) || !u8(rawType) || !u8(reserved) || !u32(sessionId)) {
            return false;
        }
        if (magic != kProtocolMagic || version != kProtocolVersion) return false;
        type = static_cast<PacketType>(rawType);
        return true;
    }
};

float lerp(float a, float b, float t) { return a + (b - a) * t; }

Vec3f lerp_vec3(const Vec3f& a, const Vec3f& b, float t) {
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t)};
}

float wrap_deg_delta(float delta) {
    while (delta > 180.0f) delta -= 360.0f;
    while (delta < -180.0f) delta += 360.0f;
    return delta;
}

float normalize_deg(float deg) {
    deg = std::fmod(deg, 360.0f);
    if (deg < 0.0f) deg += 360.0f;
    return deg;
}

float lerp_angle_deg(float a, float b, float t) {
    return normalize_deg(a + wrap_deg_delta(b - a) * t);
}

bool valid_vec3_bounds(const Vec3f& v, float limit) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) <= limit && std::fabs(v.y) <= limit && std::fabs(v.z) <= limit;
}

float dist_sq(const Vec3f& a, const Vec3f& b) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float dz = b.z - a.z;
    return dx * dx + dy * dy + dz * dz;
}

bool same_endpoint(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_family == b.sin_family &&
           a.sin_port == b.sin_port &&
           a.sin_addr.s_addr == b.sin_addr.s_addr;
}

std::string endpoint_to_string(const sockaddr_in& addr) {
    char ipBuf[INET_ADDRSTRLEN]{};
    if (!inet_ntop(AF_INET, &addr.sin_addr, ipBuf, sizeof(ipBuf))) return "unknown";
    return std::string(ipBuf) + ":" + std::to_string(ntohs(addr.sin_port));
}

// Disable Windows WSAECONNRESET (10054) ICMP Port Unreachable error on UDP sockets
// so a single unreachable peer never breaks recvfrom() for other peers.
void disable_udp_connreset(SOCKET s) {
    BOOL newBehavior = FALSE;
    DWORD bytesReturned = 0;
    WSAIoctl(s, SIO_UDP_CONNRESET, &newBehavior, sizeof(newBehavior),
             nullptr, 0, &bytesReturned, nullptr, nullptr);
}

std::string sanitize_name(std::string_view raw) {
    std::string out;
    out.reserve(kMaxNameLen);
    for (char c : raw) {
        if (out.size() >= kMaxNameLen) break;
        if (c >= 32 && c <= 126) out.push_back(c);
    }
    if (out.empty()) out = "Player";
    return out;
}

std::uint32_t generate_session_id() {
    std::random_device rd;
    std::uint32_t id = rd();
    return id ? id : 0x4C4F4341u;
}

} // namespace

// -----------------------------------------------------------------------------
// Radian Angle Math & PeerInterpolator
// -----------------------------------------------------------------------------

float NormalizeHeadingRad(float rad) {
    if (!std::isfinite(rad)) return 0.0f;
    rad = std::fmod(rad, kTwoPiF);
    if (rad < 0.0f) rad += kTwoPiF;
    return rad;
}

float WrapHeadingDeltaRad(float deltaRad) {
    if (!std::isfinite(deltaRad)) return 0.0f;
    while (deltaRad > kPiF) deltaRad -= kTwoPiF;
    while (deltaRad < -kPiF) deltaRad += kTwoPiF;
    return deltaRad;
}

float LerpHeadingRad(float a, float b, float t) {
    return NormalizeHeadingRad(a + WrapHeadingDeltaRad(b - a) * t);
}

void PeerInterpolator::Reset() {
    head_ = 0;
    count_ = 0;
}

void PeerInterpolator::SetInterpDelayMs(std::uint64_t delayMs) {
    interpDelayMs_ = std::clamp<std::uint64_t>(delayMs, 0, 250);
}

void PeerInterpolator::PushSnapshot(const PlayerState& state, std::uint64_t arrivalMs) {
    PlayerState clean = state;
    clean.heading = NormalizeHeadingRad(clean.heading);

    if (count_ > 0) {
        const Snapshot& latest = buffer_[(head_ + count_ - 1) % kMaxSnapshots];
        if (clean.sequence != 0 && latest.state.sequence != 0 &&
            static_cast<std::int32_t>(clean.sequence - latest.state.sequence) <= 0) {
            return; // Drop out-of-order / duplicate snapshot.
        }
        // Snap cleanly on large teleports or vehicle enter/exit transitions.
        const bool teleported = dist_sq(latest.state.pos, clean.pos) > kTeleportSnapDistSq;
        const bool vehChanged = ((latest.state.flags & PlayerFlags::kInVehicle) !=
                                 (clean.flags & PlayerFlags::kInVehicle));
        if (teleported || vehChanged) {
            head_ = 0;
            count_ = 1;
            buffer_[0] = {clean, arrivalMs};
            return;
        }
        // Ensure monotonic arrival timestamps inside the buffer.
        if (arrivalMs < latest.arrivalMs) {
            arrivalMs = latest.arrivalMs;
        }
    }

    if (count_ < kMaxSnapshots) {
        buffer_[(head_ + count_) % kMaxSnapshots] = {clean, arrivalMs};
        ++count_;
    } else {
        buffer_[head_] = {clean, arrivalMs};
        head_ = (head_ + 1) % kMaxSnapshots;
    }
}

bool PeerInterpolator::Sample(std::uint64_t nowMs, PlayerState& out) const {
    if (count_ == 0) return false;

    const auto at = [&](std::size_t idx) -> const Snapshot& {
        return buffer_[(head_ + idx) % kMaxSnapshots];
    };

    const Snapshot& newest = at(count_ - 1);
    const std::uint64_t renderMs = nowMs > interpDelayMs_ ? (nowMs - interpDelayMs_) : 0;

    // Case 1: Only one snapshot or render time is before the oldest buffered snapshot.
    if (count_ == 1) {
        out = newest.state;
        if (nowMs > newest.arrivalMs) {
            const std::uint64_t extrapMs = std::min<std::uint64_t>(nowMs - newest.arrivalMs, kMaxExtrapMs);
            const float dt = static_cast<float>(extrapMs) * 0.001f;
            const float damp = extrapMs > 90 ? std::max(0.25f, 1.0f - static_cast<float>(extrapMs - 90) / 120.0f) : 1.0f;
            out.pos = {newest.state.pos.x + newest.state.vel.x * dt * damp,
                       newest.state.pos.y + newest.state.vel.y * dt * damp,
                       newest.state.pos.z + newest.state.vel.z * dt * damp};
            if (newest.state.flags & PlayerFlags::kInVehicle) {
                out.vehPos = {newest.state.vehPos.x + newest.state.vehVel.x * dt * damp,
                              newest.state.vehPos.y + newest.state.vehVel.y * dt * damp,
                              newest.state.vehPos.z + newest.state.vehVel.z * dt * damp};
            }
        }
        return true;
    }

    if (renderMs <= at(0).arrivalMs) {
        out = at(0).state;
        return true;
    }

    // Case 2: renderMs falls within buffered snapshots -> interpolate between bracketing pair [a, b].
    if (renderMs <= newest.arrivalMs) {
        for (std::size_t i = count_ - 1; i > 0; --i) {
            const Snapshot& a = at(i - 1);
            const Snapshot& b = at(i);
            if (renderMs >= a.arrivalMs && renderMs <= b.arrivalMs) {
                out = b.state;
                const std::uint64_t span = b.arrivalMs - a.arrivalMs;
                const float t = span > 0 ? std::clamp(static_cast<float>(renderMs - a.arrivalMs) / static_cast<float>(span), 0.0f, 1.0f) : 1.0f;
                out.pos = lerp_vec3(a.state.pos, b.state.pos, t);
                out.vel = lerp_vec3(a.state.vel, b.state.vel, t);
                out.heading = LerpHeadingRad(a.state.heading, b.state.heading, t);
                out.moveBlend = lerp(a.state.moveBlend, b.state.moveBlend, t);
                out.aimTarget = lerp_vec3(a.state.aimTarget, b.state.aimTarget, t);
                if (b.state.flags & PlayerFlags::kInVehicle) {
                    out.vehPos = lerp_vec3(a.state.vehPos, b.state.vehPos, t);
                    out.vehVel = lerp_vec3(a.state.vehVel, b.state.vehVel, t);
                    out.vehRot = {
                        lerp_angle_deg(a.state.vehRot.x, b.state.vehRot.x, t),
                        lerp_angle_deg(a.state.vehRot.y, b.state.vehRot.y, t),
                        lerp_angle_deg(a.state.vehRot.z, b.state.vehRot.z, t)
                    };
                }
                return true;
            }
        }
    }

    // Case 3: renderMs is ahead of newest snapshot (packet loss or latency spike) -> damped dead-reckoning.
    out = newest.state;
    const std::uint64_t extrapMs = std::min<std::uint64_t>(renderMs - newest.arrivalMs, kMaxExtrapMs);
    const float dt = static_cast<float>(extrapMs) * 0.001f;
    const float damp = extrapMs > 90 ? std::max(0.25f, 1.0f - static_cast<float>(extrapMs - 90) / 120.0f) : 1.0f;
    out.pos = {newest.state.pos.x + newest.state.vel.x * dt * damp,
               newest.state.pos.y + newest.state.vel.y * dt * damp,
               newest.state.pos.z + newest.state.vel.z * dt * damp};
    if (newest.state.flags & PlayerFlags::kInVehicle) {
        out.vehPos = {newest.state.vehPos.x + newest.state.vehVel.x * dt * damp,
                      newest.state.vehPos.y + newest.state.vehVel.y * dt * damp,
                      newest.state.vehPos.z + newest.state.vehVel.z * dt * damp};
    }
    return true;
}

const char* AnimStateName(AnimState state) {
    switch (state) {
        case AnimState::Idle:      return "Idle";
        case AnimState::Walk:      return "Walk";
        case AnimState::Run:       return "Run";
        case AnimState::Sprint:    return "Sprint";
        case AnimState::Jump:      return "Jump";
        case AnimState::Fall:      return "Fall";
        case AnimState::Land:      return "Land";
        case AnimState::Crouch:    return "Crouch";
        case AnimState::Aim:       return "Aim";
        case AnimState::Combat:    return "Combat";
        case AnimState::Ragdoll:   return "Ragdoll";
        case AnimState::Dead:      return "Dead";
        case AnimState::InVehicle: return "InVehicle";
        case AnimState::Interact:  return "Interact";
        case AnimState::Climb:     return "Climb";
        case AnimState::Cover:     return "Cover";
        case AnimState::Swim:      return "Swim";
        case AnimState::Parachute: return "Parachute";
        case AnimState::Reload:    return "Reload";
        case AnimState::Phone:     return "Phone";
    }
    return "Unknown";
}

// -----------------------------------------------------------------------------
// Wire Encoding / Decoding
// -----------------------------------------------------------------------------

std::vector<std::uint8_t> EncodePlayerState(std::uint32_t sessionId, const PlayerState& s) {
    Writer w;
    w.buf.reserve(144);
    w.header(PacketType::PlayerState, sessionId);
    w.u8(s.slot);
    w.u32(s.sequence);
    w.u64(s.timestampMs);
    w.u32(s.flags);
    w.u8(static_cast<std::uint8_t>(s.animState));
    w.vec3(s.pos);
    w.vec3(s.vel);
    w.f32(NormalizeHeadingRad(s.heading));
    w.f32(s.moveBlend);
    w.f32(std::clamp(s.playbackRate, 0.25f, 3.0f));
    w.u32(s.interactionHash);
    w.vec3(s.aimTarget);
    w.u32(s.weaponHash);
    w.i32(s.ammo);
    w.i16(s.health);
    w.i16(s.maxHealth);
    w.u32(s.modelHash);
    w.u32(s.charHash);
    w.u32(s.outfitHash);
    if (s.flags & PlayerFlags::kInVehicle) {
        w.u32(s.vehNetId);
        w.u32(s.vehModel);
        w.i8(s.vehSeat);
        w.vec3(s.vehPos);
        w.vec3(s.vehRot);
        w.vec3(s.vehVel);
    }
    return w.buf;
}

bool DecodePlayerState(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, PlayerState& out) {
    Reader r{data, size, 0};
    PacketType type{};
    if (!r.header(type, sessionId) || type != PacketType::PlayerState) return false;
    PlayerState s{};
    std::uint8_t rawAnim = 0;
    if (!r.u8(s.slot) || s.slot >= kMaxPlayers) return false;
    if (!r.u32(s.sequence) || !r.u64(s.timestampMs) || !r.u32(s.flags) || !r.u8(rawAnim) ||
        !r.vec3(s.pos) || !r.vec3(s.vel) ||
        !r.f32(s.heading) || !r.f32(s.moveBlend) || !r.f32(s.playbackRate) || !r.u32(s.interactionHash) ||
        !r.vec3(s.aimTarget) || !r.u32(s.weaponHash) || !r.i32(s.ammo) ||
        !r.i16(s.health) || !r.i16(s.maxHealth) || !r.u32(s.modelHash) || !r.u32(s.charHash) || !r.u32(s.outfitHash)) {
        return false;
    }
    if (rawAnim > static_cast<std::uint8_t>(AnimState::Phone)) return false;
    if (!valid_vec3_bounds(s.pos, kMaxValidCoord) || !valid_vec3_bounds(s.vel, kMaxValidVel)) return false;
    s.animState = static_cast<AnimState>(rawAnim);
    s.heading = NormalizeHeadingRad(s.heading);
    s.moveBlend = std::clamp(s.moveBlend, 0.0f, 3.0f);
    s.playbackRate = std::clamp(s.playbackRate, 0.25f, 3.0f);
    if (s.flags & PlayerFlags::kInVehicle) {
        if (!r.u32(s.vehNetId) || !r.u32(s.vehModel) || !r.i8(s.vehSeat) ||
            !r.vec3(s.vehPos) || !r.vec3(s.vehRot) || !r.vec3(s.vehVel)) {
            return false;
        }
        if (!valid_vec3_bounds(s.vehPos, kMaxValidCoord) || !valid_vec3_bounds(s.vehVel, kMaxValidVel)) return false;
    }
    out = s;
    return true;
}

std::vector<std::uint8_t> EncodeWorldState(std::uint32_t sessionId, const WorldState& world) {
    Writer w;
    w.header(PacketType::WorldSync, sessionId);
    w.u8(world.hour);
    w.u8(world.minute);
    w.u8(world.second);
    w.u8(world.flags);
    w.u32(world.weatherHash);
    return w.buf;
}

bool DecodeWorldState(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, WorldState& out) {
    Reader r{data, size, 0};
    PacketType type{};
    if (!r.header(type, sessionId) || type != PacketType::WorldSync) return false;
    WorldState w{};
    if (!r.u8(w.hour) || !r.u8(w.minute) || !r.u8(w.second) || !r.u8(w.flags) || !r.u32(w.weatherHash)) {
        return false;
    }
    if (w.hour > 23 || w.minute > 59 || w.second > 59) return false;
    out = w;
    return true;
}

std::vector<std::uint8_t> EncodeShotEvent(std::uint32_t sessionId, const ShotEvent& ev) {
    Writer w;
    w.header(PacketType::ShotEvent, sessionId);
    w.u8(ev.shooterSlot);
    w.u32(ev.eventSeq);
    w.u32(ev.weaponHash);
    w.vec3(ev.origin);
    w.vec3(ev.target);
    return w.buf;
}

bool DecodeShotEvent(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, ShotEvent& out) {
    Reader r{data, size, 0};
    PacketType type{};
    if (!r.header(type, sessionId) || type != PacketType::ShotEvent) return false;
    ShotEvent ev{};
    if (!r.u8(ev.shooterSlot) || ev.shooterSlot >= kMaxPlayers ||
        !r.u32(ev.eventSeq) || !r.u32(ev.weaponHash) || !r.vec3(ev.origin) || !r.vec3(ev.target)) {
        return false;
    }
    out = ev;
    return true;
}

std::vector<std::uint8_t> EncodeTeleportEvent(std::uint32_t sessionId, const TeleportEvent& ev) {
    Writer w;
    w.header(PacketType::Teleport, sessionId);
    w.u8(ev.initiatorSlot);
    w.u32(ev.eventSeq);
    w.vec3(ev.targetPos);
    w.f32(ev.heading);
    return w.buf;
}

bool DecodeTeleportEvent(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, TeleportEvent& out) {
    Reader r{data, size, 0};
    PacketType type{};
    if (!r.header(type, sessionId) || type != PacketType::Teleport) return false;
    TeleportEvent ev{};
    if (!r.u8(ev.initiatorSlot) || ev.initiatorSlot >= kMaxPlayers ||
        !r.u32(ev.eventSeq) || !r.vec3(ev.targetPos) || !r.f32(ev.heading)) {
        return false;
    }
    out = ev;
    return true;
}

std::vector<std::uint8_t> EncodeAnimTransitionEvent(std::uint32_t sessionId, const AnimTransitionEvent& ev) {
    Writer w;
    w.buf.reserve(72);
    w.header(PacketType::AnimEvent, sessionId);
    w.u8(ev.slot);
    w.u32(ev.eventSeq);
    w.u64(ev.timestampMs);
    w.u8(static_cast<std::uint8_t>(ev.fromState));
    w.u8(static_cast<std::uint8_t>(ev.toState));
    w.u32(ev.animFlags);
    w.u32(ev.interactionHash);
    w.u32(ev.weaponHash);
    w.f32(NormalizeHeadingRad(ev.heading));
    w.f32(std::clamp(ev.moveBlend, 0.0f, 3.0f));
    w.f32(std::clamp(ev.playbackRate, 0.25f, 3.0f));
    w.vec3(ev.pos);
    return w.buf;
}

bool DecodeAnimTransitionEvent(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, AnimTransitionEvent& out) {
    Reader r{data, size, 0};
    PacketType type{};
    if (!r.header(type, sessionId) || type != PacketType::AnimEvent) return false;
    AnimTransitionEvent ev{};
    std::uint8_t rawFrom = 0, rawTo = 0;
    if (!r.u8(ev.slot) || ev.slot >= kMaxPlayers ||
        !r.u32(ev.eventSeq) || !r.u64(ev.timestampMs) ||
        !r.u8(rawFrom) || !r.u8(rawTo) ||
        !r.u32(ev.animFlags) || !r.u32(ev.interactionHash) || !r.u32(ev.weaponHash) ||
        !r.f32(ev.heading) || !r.f32(ev.moveBlend) || !r.f32(ev.playbackRate) ||
        !r.vec3(ev.pos)) {
        return false;
    }
    if (rawFrom > static_cast<std::uint8_t>(AnimState::Phone) ||
        rawTo > static_cast<std::uint8_t>(AnimState::Phone)) {
        return false;
    }
    if (!valid_vec3_bounds(ev.pos, kMaxValidCoord)) return false;
    ev.fromState = static_cast<AnimState>(rawFrom);
    ev.toState = static_cast<AnimState>(rawTo);
    ev.heading = NormalizeHeadingRad(ev.heading);
    ev.moveBlend = std::clamp(ev.moveBlend, 0.0f, 3.0f);
    ev.playbackRate = std::clamp(ev.playbackRate, 0.25f, 3.0f);
    out = ev;
    return true;
}

std::vector<std::uint8_t> EncodeOutfitSync(std::uint32_t sessionId, const OutfitSyncState& outfit) {
    const std::size_t count = std::min(outfit.pieces.size(), kMaxOutfitPieces);
    Writer w;
    w.buf.reserve(24 + count * 20);
    w.header(PacketType::OutfitSync, sessionId);
    w.u8(outfit.slot);
    w.u32(outfit.outfitSeq);
    w.u32(outfit.modelHash);
    w.u8(static_cast<std::uint8_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        const auto& p = outfit.pieces[i];
        w.u32(p.item);
        w.u32(p.category);
        for (std::uint8_t b : p.key) w.u8(b);
    }
    return w.buf;
}

bool DecodeOutfitSync(const std::uint8_t* data, std::size_t size, std::uint32_t& sessionId, OutfitSyncState& out) {
    Reader r{data, size, 0};
    PacketType type{};
    if (!r.header(type, sessionId) || type != PacketType::OutfitSync) return false;
    OutfitSyncState st{};
    std::uint8_t count = 0;
    if (!r.u8(st.slot) || st.slot >= kMaxPlayers ||
        !r.u32(st.outfitSeq) || !r.u32(st.modelHash) || !r.u8(count)) {
        return false;
    }
    if (count > kMaxOutfitPieces) return false;
    st.pieces.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        OutfitPieceWire pw{};
        if (!r.u32(pw.item) || !r.u32(pw.category)) return false;
        for (std::uint8_t& b : pw.key) {
            if (!r.u8(b)) return false;
        }
        if (pw.item != 0 && pw.key[11] == 0xFF) {
            st.pieces.push_back(pw);
        }
    }
    out = std::move(st);
    return true;
}

Mode ParseMode(std::string_view value) {
    if (value == "host" || value == "HOST" || value == "Host") return Mode::Host;
    if (value == "join" || value == "JOIN" || value == "Join" ||
        value == "client" || value == "CLIENT" || value == "Client") return Mode::Client;
    return Mode::Off;
}

const char* ModeKey(Mode mode) {
    switch (mode) {
        case Mode::Host:   return "host";
        case Mode::Client: return "join";
        default:           return "off";
    }
}

bool IsTailscaleIpv4(std::string_view ip) {
    unsigned a = 0, b = 0, c = 0, d = 0;
    char extra = 0;
    const std::string s(ip);
    if (std::sscanf(s.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) != 4) return false;
    if (a > 255 || b > 255 || c > 255 || d > 255) return false;
    // Tailscale uses CGNAT 100.64.0.0/10 (100.64.0.0 - 100.127.255.255).
    return a == 100 && b >= 64 && b <= 127;
}

namespace {

std::string run_tailscale_cli(std::string_view args, DWORD timeoutMs = 400) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE readPipe = nullptr, writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) return {};
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    const std::vector<std::string> candidates = {
        "C:\\Program Files\\Tailscale\\tailscale.exe",
        "C:\\Program Files (x86)\\Tailscale\\tailscale.exe",
        "tailscale.exe"
    };

    PROCESS_INFORMATION pi{};
    bool launched = false;
    for (const auto& exe : candidates) {
        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.hStdOutput = writePipe;
        si.hStdError = writePipe;
        si.wShowWindow = SW_HIDE;
        std::string cmd = "\"" + exe + "\" " + std::string(args);
        if (CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                           CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) {
            launched = true;
            break;
        }
    }
    CloseHandle(writePipe);
    if (!launched) {
        CloseHandle(readPipe);
        return {};
    }

    WaitForSingleObject(pi.hProcess, timeoutMs);
    std::string output;
    DWORD avail = 0;
    while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
        char buf[1024];
        DWORD read = 0;
        const DWORD toRead = std::min<DWORD>(avail, sizeof(buf));
        if (!ReadFile(readPipe, buf, toRead, &read, nullptr) || read == 0) break;
        output.append(buf, read);
        if (output.size() >= 32768) break;
    }
    CloseHandle(readPipe);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return output;
}

} // namespace

std::vector<std::string> ParseTailscaleStatusPeers(std::string_view statusOutput, std::string_view selfIp) {
    std::vector<std::string> peers;
    std::size_t start = 0;
    while (start < statusOutput.size()) {
        std::size_t end = statusOutput.find('\n', start);
        if (end == std::string_view::npos) end = statusOutput.size();
        std::string_view line = statusOutput.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t' || line.front() == '\r')) line.remove_prefix(1);
        if (line.empty() || line.front() == '#') continue;
        // Skip explicitly offline peers in `tailscale status` output.
        if (line.find("offline") != std::string_view::npos) continue;
        // First whitespace-delimited token on each peer line is its Tailscale IPv4.
        const std::size_t ws = line.find_first_of(" \t\r");
        const std::string_view firstToken = (ws == std::string_view::npos) ? line : line.substr(0, ws);
        if (!IsTailscaleIpv4(firstToken)) continue;
        if (!selfIp.empty() && firstToken == selfIp) continue;
        const std::string ip(firstToken);
        if (std::find(peers.begin(), peers.end(), ip) == peers.end()) {
            peers.push_back(ip);
        }
    }
    return peers;
}

std::vector<std::string> GetTailscalePeerIpv4s(std::string_view selfIp) {
    const std::string output = run_tailscale_cli("status", 400);
    if (output.empty()) return {};
    return ParseTailscaleStatusPeers(output, selfIp);
}

std::vector<std::string> GetLocalIpv4Addresses() {
    std::vector<std::string> out;
    auto addIp = [&](const std::string& ip) {
        if (ip.empty() || ip == "127.0.0.1" || ip == "0.0.0.0" || ip.rfind("169.254.", 0) == 0) return;
        if (std::find(out.begin(), out.end(), ip) == out.end()) out.push_back(ip);
    };

    // 1. Check `tailscale ip -4` directly (catches WireGuard TUN interface even if gethostname omits it).
    {
        std::string tsOut = run_tailscale_cli("ip -4", 300);
        const std::size_t nl = tsOut.find_first_of("\r\n \t");
        if (nl != std::string::npos) tsOut.resize(nl);
        if (IsTailscaleIpv4(tsOut)) addIp(tsOut);
    }

    WSADATA wsa{};
    const bool started = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);

    // 2. Enumerate active IPv4 interfaces via SIO_GET_INTERFACE_LIST (captures WireGuard/Tailscale & LAN NICs).
    {
        SOCKET tmp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (tmp != INVALID_SOCKET) {
            DWORD ifBytes = 0;
            INTERFACE_INFO ifList[32]{};
            if (WSAIoctl(tmp, SIO_GET_INTERFACE_LIST, nullptr, 0,
                         ifList, sizeof(ifList), &ifBytes, nullptr, nullptr) == 0) {
                const DWORD count = ifBytes / sizeof(INTERFACE_INFO);
                for (DWORD i = 0; i < count; ++i) {
                    const ULONG flags = ifList[i].iiFlags;
                    if (!(flags & IFF_UP) || (flags & IFF_LOOPBACK)) continue;
                    char ipBuf[INET_ADDRSTRLEN]{};
                    if (inet_ntop(AF_INET, &ifList[i].iiAddress.AddressIn.sin_addr, ipBuf, sizeof(ipBuf))) {
                        addIp(ipBuf);
                    }
                }
            }
            closesocket(tmp);
        }
    }

    // 3. Also query gethostname/getaddrinfo.
    char hostName[256]{};
    if (gethostname(hostName, sizeof(hostName)) == 0) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        addrinfo* res = nullptr;
        if (getaddrinfo(hostName, nullptr, &hints, &res) == 0 && res) {
            for (addrinfo* p = res; p; p = p->ai_next) {
                const auto* sin = reinterpret_cast<const sockaddr_in*>(p->ai_addr);
                char ipBuf[INET_ADDRSTRLEN]{};
                if (!inet_ntop(AF_INET, &sin->sin_addr, ipBuf, sizeof(ipBuf))) continue;
                addIp(ipBuf);
            }
            freeaddrinfo(res);
        }
    }
    if (started) WSACleanup();

    // Sort: Tailscale P2P (100.64.0.0/10) FIRST, then LAN (192.168.x, 10.x), then others, then virtual switches (172.x).
    auto priority = [](const std::string& ip) -> int {
        if (IsTailscaleIpv4(ip)) return 0;
        if (ip.rfind("192.168.", 0) == 0 || ip.rfind("10.", 0) == 0) return 1;
        if (ip.rfind("172.", 0) == 0) return 3;
        return 2;
    };
    std::stable_sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) {
        return priority(a) < priority(b);
    });
    if (out.empty()) out.push_back("127.0.0.1");
    return out;
}

std::string FormatInvite(std::string_view hostIp, std::uint16_t port, std::uint32_t sessionId) {
    std::string out = "GTAVI-P2P://";
    out += hostIp.empty() ? std::string("127.0.0.1") : std::string(hostIp);
    out += ":";
    out += std::to_string(port ? port : kDefaultPort);
    if (sessionId != 0) {
        char hex[12]{};
        std::snprintf(hex, sizeof(hex), "/%04X", static_cast<unsigned>(sessionId & 0xFFFFu));
        out += hex;
    }
    return out;
}

bool ParseInvite(std::string_view raw, std::string& outHost, std::uint16_t& outPort) {
    // Trim surrounding whitespace, quotes, and newlines (e.g. copied from Discord/chat).
    while (!raw.empty() && (raw.front() == ' ' || raw.front() == '\t' || raw.front() == '\r' ||
                            raw.front() == '\n' || raw.front() == '"' || raw.front() == '\'' || raw.front() == '`')) {
        raw.remove_prefix(1);
    }
    while (!raw.empty() && (raw.back() == ' ' || raw.back() == '\t' || raw.back() == '\r' ||
                            raw.back() == '\n' || raw.back() == '"' || raw.back() == '\'' || raw.back() == '`')) {
        raw.remove_suffix(1);
    }
    if (raw.empty()) return false;

    // Extract GTAVI-P2P:// substring if embedded in a chat message.
    constexpr std::string_view kPrefix = "GTAVI-P2P://";
    const auto pos = raw.find(kPrefix);
    if (pos != std::string_view::npos) {
        raw.remove_prefix(pos + kPrefix.size());
        const auto endWs = raw.find_first_of(" \t\r\n\"'`");
        if (endWs != std::string_view::npos) raw = raw.substr(0, endWs);
    }

    // Strip optional /ROOM suffix.
    const auto slash = raw.find('/');
    if (slash != std::string_view::npos) raw = raw.substr(0, slash);
    if (raw.empty()) return false;

    std::uint16_t port = kDefaultPort;
    std::string_view host = raw;
    const auto colon = raw.rfind(':');
    if (colon != std::string_view::npos) {
        host = raw.substr(0, colon);
        const std::string portStr(raw.substr(colon + 1));
        if (portStr.empty()) return false;
        char* endPtr = nullptr;
        const long parsed = std::strtol(portStr.c_str(), &endPtr, 10);
        if (!endPtr || *endPtr != '\0' || parsed < 1 || parsed > 65535) return false;
        port = static_cast<std::uint16_t>(parsed);
    }
    if (host.empty() || host.size() > 128) return false;
    for (char c : host) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '.' || c == '-';
        if (!ok) return false;
    }
    outHost = std::string(host);
    outPort = port;
    return true;
}

bool CopyTextToClipboard(std::string_view text) {
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    if (!mem) {
        CloseClipboard();
        return false;
    }
    if (void* ptr = GlobalLock(mem)) {
        std::memcpy(ptr, text.data(), text.size());
        static_cast<char*>(ptr)[text.size()] = '\0';
        GlobalUnlock(mem);
        SetClipboardData(CF_TEXT, mem);
        CloseClipboard();
        return true;
    }
    GlobalFree(mem);
    CloseClipboard();
    return false;
}

std::string ReadTextFromClipboard() {
    if (!OpenClipboard(nullptr)) return {};
    std::string result;
    if (HANDLE h = GetClipboardData(CF_TEXT)) {
        if (const char* ptr = static_cast<const char*>(GlobalLock(h))) {
            result.assign(ptr, std::min<std::size_t>(std::strlen(ptr), 512));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return result;
}

// -----------------------------------------------------------------------------
// Dedicated Local Server Process (p2p_server.exe)
// -----------------------------------------------------------------------------

namespace {

bool file_exists_a(const std::string& path) {
    const DWORD attrs = GetFileAttributesA(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::string find_server_exe(const std::string& searchDir) {
    std::vector<std::string> candidates;
    if (!searchDir.empty()) {
        candidates.push_back(searchDir + "\\p2p_server.exe");
        candidates.push_back(searchDir + "\\plugins\\p2p_server.exe");
        candidates.push_back(searchDir + "\\..\\p2p_server.exe");
        candidates.push_back(searchDir + "\\..\\..\\p2p_server.exe");
    }
    candidates.push_back("p2p_server.exe");
    candidates.push_back("shvi\\p2p_server.exe");
    candidates.push_back("shvi\\plugins\\p2p_server.exe");
    for (const auto& c : candidates) {
        if (file_exists_a(c)) return c;
    }
    return {};
}

} // namespace

ServerProcess::~ServerProcess() {
    Stop();
}

bool ServerProcess::IsRunning() const {
    if (!processHandle_) return false;
    return WaitForSingleObject(static_cast<HANDLE>(processHandle_), 0) == WAIT_TIMEOUT;
}

bool ServerProcess::Start(std::uint16_t port, std::string_view hostName, const std::string& searchDir, std::string& outError) {
    Stop();
    // Gracefully shut down any orphaned p2p_server.exe still holding `port` from an earlier game session.
    {
        WSADATA wsa{};
        const bool started = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
        SOCKET tmp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (tmp != INVALID_SOCKET) {
            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            dst.sin_port = htons(port ? port : kDefaultPort);
            Writer shut;
            shut.header(PacketType::ServerShutdown, 0);
            sendto(tmp, reinterpret_cast<const char*>(shut.buf.data()),
                   static_cast<int>(shut.buf.size()), 0,
                   reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
            closesocket(tmp);
            Sleep(120);
        }
        if (started) WSACleanup();
    }
    const std::string exe = find_server_exe(searchDir);
    if (exe.empty()) {
        outError = "p2p_server.exe not found";
        return false;
    }

    std::string logPath = searchDir.empty() ? std::string("p2p_server.log") : (searchDir + "\\p2p_server.log");
    const std::string safeName = sanitize_name(hostName);
    std::string cmd = "\"" + exe + "\" --port " + std::to_string(port) +
                      " --name \"" + safeName + "\" --log \"" + logPath + "\"";

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};

    std::vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');

    if (!CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        outError = "Failed to launch p2p_server.exe (Win32 " + std::to_string(GetLastError()) + ")";
        return false;
    }
    CloseHandle(pi.hThread);
    // Give the server a brief moment to bind its UDP socket and verify it didn't exit immediately.
    if (WaitForSingleObject(pi.hProcess, 150) == WAIT_OBJECT_0) {
        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        outError = "p2p_server.exe exited immediately (code " + std::to_string(exitCode) + ", port " + std::to_string(port) + " may already be in use)";
        return false;
    }
    processHandle_ = pi.hProcess;
    port_ = port;
    exePath_ = exe;
    outError.clear();
    return true;
}

void ServerProcess::Stop() {
    if (!processHandle_) return;
    HANDLE h = static_cast<HANDLE>(processHandle_);
    // Wait briefly for graceful ServerShutdown exit before terminating.
    if (WaitForSingleObject(h, 250) == WAIT_TIMEOUT) {
        TerminateProcess(h, 0);
        WaitForSingleObject(h, 500);
    }
    CloseHandle(h);
    processHandle_ = nullptr;
    port_ = 0;
    exePath_.clear();
}

// -----------------------------------------------------------------------------
// Session (Winsock2 UDP)
// -----------------------------------------------------------------------------

struct Session::Impl {
    bool wsaStarted = false;
    SOCKET sock = INVALID_SOCKET;
    SOCKET scanSock = INVALID_SOCKET;
    sockaddr_in hostAddr{};
    std::array<sockaddr_in, kMaxPlayers> peerAddrs{};
    std::array<bool, kMaxPlayers> hasPeerAddr{};

    bool EnsureWsa() {
        if (wsaStarted) return true;
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
        wsaStarted = true;
        return true;
    }

    void CloseSocket() {
        if (sock != INVALID_SOCKET) {
            closesocket(sock);
            sock = INVALID_SOCKET;
        }
        hasPeerAddr.fill(false);
    }

    void CloseScanSocket() {
        if (scanSock != INVALID_SOCKET) {
            closesocket(scanSock);
            scanSock = INVALID_SOCKET;
        }
    }

    ~Impl() {
        CloseSocket();
        CloseScanSocket();
        if (wsaStarted) {
            WSACleanup();
            wsaStarted = false;
        }
    }
};

Session::Session() : impl_(new Impl()) {
    ResetState();
}

Session::~Session() {
    Stop();
    delete impl_;
    impl_ = nullptr;
}

void Session::ResetState() {
    state_ = ConnectionState::Disconnected;
    asServerHost_ = false;
    localSlot_ = 0;
    boundPort_ = 0;
    sessionId_ = 0;
    txStateSeq_ = 0;
    txEventSeq_ = 0;
    txAnimSeq_ = 0;
    lastStateSendMs_ = 0;
    lastHeartbeatMs_ = 0;
    lastWorldSendMs_ = 0;
    lastJoinSendMs_ = 0;
    packetsSent_ = 0;
    packetsReceived_ = 0;
    lastSocketError_ = 0;
    lastJoinLogMs_ = 0;
    for (int i = 0; i < kMaxPlayers; ++i) {
        peers_[i] = {};
        peers_[i].slot = static_cast<std::uint8_t>(i);
        interps_[i].Reset();
        lastEventSeq_[i] = 0;
        lastAnimEventSeq_[i] = 0;
        lastOutfitSeq_[i] = 0;
        animDiag_[i] = {};
        animDiag_[i].slot = static_cast<std::uint8_t>(i);
    }
    animResends_.clear();
    pendingShots_.clear();
    pendingTeleport_.reset();
    pendingDamage_.clear();
    pendingWorld_.reset();
    pendingAnimEvents_.clear();
    pendingOutfitSyncs_.clear();
    txOutfitSeq_ = 0;
}

void Session::Log(const std::string& msg) const {
    if (logCallback_) logCallback_(msg);
}

bool Session::StartHost(std::uint16_t port, std::string_view playerName, std::uint64_t nowMs) {
    Stop();
    if (!impl_->EnsureWsa()) {
        lastError_ = "WSAStartup failed";
        return false;
    }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        lastSocketError_ = WSAGetLastError();
        lastError_ = "Failed to create UDP socket (WSA " + std::to_string(lastSocketError_) + ")";
        return false;
    }
    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    disable_udp_connreset(s);
    int exclusive = 1;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    if (bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        lastSocketError_ = WSAGetLastError();
        lastError_ = "Failed to bind UDP port " + std::to_string(port) + " (WSA " + std::to_string(lastSocketError_) + ")";
        Log("p2p: ERROR " + lastError_);
        closesocket(s);
        return false;
    }
    sockaddr_in actual{};
    int actualLen = sizeof(actual);
    if (getsockname(s, reinterpret_cast<sockaddr*>(&actual), &actualLen) == 0) {
        boundPort_ = ntohs(actual.sin_port);
    } else {
        boundPort_ = port;
    }

    impl_->sock = s;
    state_ = ConnectionState::Hosting;
    localSlot_ = 0;
    sessionId_ = generate_session_id();
    localName_ = sanitize_name(playerName);
    lastError_.clear();

    peers_[0].connected = true;
    peers_[0].slot = 0;
    peers_[0].name = localName_;
    peers_[0].pingMs = 0;
    peers_[0].lastSeenMs = nowMs;
    Log("p2p: HOST bound UDP 0.0.0.0:" + std::to_string(boundPort_) + " session=" + std::to_string(sessionId_));
    return true;
}

bool Session::StartClient(std::string_view hostIp, std::uint16_t port, std::string_view playerName, std::uint64_t nowMs, bool asServerHost) {
    Stop();
    if (!impl_->EnsureWsa()) {
        lastError_ = "WSAStartup failed";
        return false;
    }

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;

    addrinfo* result = nullptr;
    const std::string hostStr(hostIp);
    const std::string portStr = std::to_string(port);
    if (getaddrinfo(hostStr.c_str(), portStr.c_str(), &hints, &result) != 0 || !result) {
        lastError_ = "Could not resolve host: " + hostStr;
        return false;
    }
    sockaddr_in target{};
    std::memcpy(&target, result->ai_addr, sizeof(target));
    freeaddrinfo(result);

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        lastSocketError_ = WSAGetLastError();
        lastError_ = "Failed to create UDP socket (WSA " + std::to_string(lastSocketError_) + ")";
        return false;
    }
    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    disable_udp_connreset(s);

    sockaddr_in bindAddr{};
    bindAddr.sin_family = AF_INET;
    bindAddr.sin_addr.s_addr = INADDR_ANY;
    bindAddr.sin_port = 0;
    if (bind(s, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == SOCKET_ERROR) {
        lastSocketError_ = WSAGetLastError();
        lastError_ = "Failed to bind client UDP socket (WSA " + std::to_string(lastSocketError_) + ")";
        closesocket(s);
        return false;
    }
    sockaddr_in actual{};
    int actualLen = sizeof(actual);
    if (getsockname(s, reinterpret_cast<sockaddr*>(&actual), &actualLen) == 0) {
        boundPort_ = ntohs(actual.sin_port);
    }

    impl_->sock = s;
    impl_->hostAddr = target;
    state_ = ConnectionState::Connecting;
    asServerHost_ = asServerHost;
    localSlot_ = 0;
    sessionId_ = 0;
    localName_ = sanitize_name(playerName);
    lastJoinSendMs_ = 0; // Send immediately on first Poll.
    lastError_.clear();

    // Send initial JoinRequest immediately.
    Writer w;
    w.header(PacketType::JoinRequest, 0);
    w.str24(localName_);
    if (asServerHost_) w.u8(1);
    SendToHost(w.buf.data(), w.buf.size());
    lastJoinSendMs_ = nowMs;
    Log(std::string(asServerHost_ ? "p2p: HOST-CLIENT connecting to local server " : "p2p: CLIENT connecting to ") +
        endpoint_to_string(impl_->hostAddr) + " from local port " + std::to_string(boundPort_));
    return true;
}

void Session::Stop() {
    if (impl_ && impl_->sock != INVALID_SOCKET && state_ != ConnectionState::Disconnected) {
        if (asServerHost_) {
            Writer sd;
            sd.header(PacketType::ServerShutdown, sessionId_);
            SendToHost(sd.buf.data(), sd.buf.size());
        }
        Writer w;
        w.header(PacketType::Disconnect, sessionId_);
        w.u8(localSlot_);
        if (state_ == ConnectionState::Hosting) {
            for (int i = 1; i < kMaxPlayers; ++i) {
                if (peers_[i].connected) SendToPeer(i, w.buf.data(), w.buf.size());
            }
        } else {
            SendToHost(w.buf.data(), w.buf.size());
        }
    }
    if (impl_) impl_->CloseSocket();
    ResetState();
}

int Session::ConnectedPlayerCount() const {
    int count = 0;
    for (const auto& p : peers_) {
        if (p.connected) ++count;
    }
    return count;
}

int Session::PeerSlotToCloneSlot(std::uint8_t peerSlot) const {
    if (peerSlot >= kMaxPlayers || peerSlot == localSlot_) return -1;
    return peerSlot < localSlot_ ? static_cast<int>(peerSlot) : static_cast<int>(peerSlot) - 1;
}

int Session::CloneSlotToPeerSlot(std::size_t cloneSlot) const {
    if (cloneSlot >= kMaxRemoteSlots) return -1;
    const int idx = static_cast<int>(cloneSlot);
    return idx < static_cast<int>(localSlot_) ? idx : idx + 1;
}

void Session::SendToHost(const std::uint8_t* data, std::size_t len) {
    if (!impl_ || impl_->sock == INVALID_SOCKET) return;
    const int sent = sendto(impl_->sock, reinterpret_cast<const char*>(data), static_cast<int>(len), 0,
                            reinterpret_cast<const sockaddr*>(&impl_->hostAddr), sizeof(impl_->hostAddr));
    if (sent > 0) {
        ++packetsSent_;
    } else {
        lastSocketError_ = WSAGetLastError();
    }
}

void Session::SendToPeer(int slot, const std::uint8_t* data, std::size_t len) {
    if (!impl_ || impl_->sock == INVALID_SOCKET) return;
    if (slot < 0 || slot >= kMaxPlayers || !impl_->hasPeerAddr[slot]) return;
    const int sent = sendto(impl_->sock, reinterpret_cast<const char*>(data), static_cast<int>(len), 0,
                            reinterpret_cast<const sockaddr*>(&impl_->peerAddrs[slot]), sizeof(impl_->peerAddrs[slot]));
    if (sent > 0) {
        ++packetsSent_;
    } else {
        lastSocketError_ = WSAGetLastError();
    }
}

void Session::RelayToOthers(const std::uint8_t* data, std::size_t len, int excludeSlot) {
    for (int i = 1; i < kMaxPlayers; ++i) {
        if (i == excludeSlot || !peers_[i].connected) continue;
        SendToPeer(i, data, len);
    }
}

void Session::SendRosterToAll() {
    if (state_ != ConnectionState::Hosting) return;
    Writer w;
    w.header(PacketType::RosterUpdate, sessionId_);
    for (int i = 0; i < kMaxPlayers; ++i) {
        w.u8(peers_[i].connected ? 1 : 0);
        w.u16(static_cast<std::uint16_t>(std::min<std::uint32_t>(peers_[i].pingMs, 65535)));
        w.str24(peers_[i].name);
    }
    RelayToOthers(w.buf.data(), w.buf.size(), -1);
}

void Session::HandlePacket(const std::uint8_t* data, std::size_t len, const void* senderAddr,
                           int senderAddrLen, std::uint64_t nowMs) {
    if (len < kHeaderSize || senderAddrLen < static_cast<int>(sizeof(sockaddr_in))) return;
    const auto& from = *static_cast<const sockaddr_in*>(senderAddr);

    Reader r{data, len, 0};
    PacketType type{};
    std::uint32_t pktSession = 0;
    if (!r.header(type, pktSession)) return;

    if (state_ == ConnectionState::Hosting) {
        if (type == PacketType::DiscoverReq) {
            Writer resp;
            resp.header(PacketType::DiscoverResp, sessionId_);
            resp.u16(boundPort_);
            resp.u8(static_cast<std::uint8_t>(ConnectedPlayerCount()));
            resp.u8(static_cast<std::uint8_t>(kMaxPlayers));
            resp.str24(localName_);
            sendto(impl_->sock, reinterpret_cast<const char*>(resp.buf.data()),
                   static_cast<int>(resp.buf.size()), 0,
                   reinterpret_cast<const sockaddr*>(&from), sizeof(from));
            return;
        }
        if (type == PacketType::JoinRequest) {
            std::string name;
            if (!r.str24(name)) return;
            name = sanitize_name(name);

            // Check if this endpoint is already assigned (re-transmitted JoinRequest).
            int assignedSlot = -1;
            for (int i = 1; i < kMaxPlayers; ++i) {
                if (peers_[i].connected && impl_->hasPeerAddr[i] && same_endpoint(impl_->peerAddrs[i], from)) {
                    assignedSlot = i;
                    break;
                }
            }
            if (assignedSlot < 0) {
                for (int i = 1; i < kMaxPlayers; ++i) {
                    if (!peers_[i].connected) {
                        assignedSlot = i;
                        break;
                    }
                }
            }
            if (assignedSlot < 0) {
                Writer rej;
                rej.header(PacketType::JoinReject, sessionId_);
                rej.u8(1); // Session full (4/4)
                sendto(impl_->sock, reinterpret_cast<const char*>(rej.buf.data()),
                       static_cast<int>(rej.buf.size()), 0,
                       reinterpret_cast<const sockaddr*>(&from), sizeof(from));
                return;
            }

            peers_[assignedSlot].connected = true;
            peers_[assignedSlot].slot = static_cast<std::uint8_t>(assignedSlot);
            peers_[assignedSlot].name = name;
            peers_[assignedSlot].lastSeenMs = nowMs;
            peers_[assignedSlot].pingMs = 0;
            impl_->peerAddrs[assignedSlot] = from;
            impl_->hasPeerAddr[assignedSlot] = true;

            Writer acc;
            acc.header(PacketType::JoinAccept, sessionId_);
            acc.u8(static_cast<std::uint8_t>(assignedSlot));
            SendToPeer(assignedSlot, acc.buf.data(), acc.buf.size());
            SendRosterToAll();
            Log("p2p: HOST accepted '" + name + "' as P" + std::to_string(assignedSlot + 1) +
                " from " + endpoint_to_string(from));
            return;
        }

        if (pktSession != sessionId_) return;

        // Identify sender slot.
        int senderSlot = -1;
        for (int i = 1; i < kMaxPlayers; ++i) {
            if (peers_[i].connected && impl_->hasPeerAddr[i] && same_endpoint(impl_->peerAddrs[i], from)) {
                senderSlot = i;
                break;
            }
        }
        if (senderSlot < 0) return;
        peers_[senderSlot].lastSeenMs = nowMs;

        switch (type) {
            case PacketType::Disconnect: {
                peers_[senderSlot] = {};
                peers_[senderSlot].slot = static_cast<std::uint8_t>(senderSlot);
                interps_[senderSlot].Reset();
                impl_->hasPeerAddr[senderSlot] = false;
                SendRosterToAll();
                break;
            }
            case PacketType::PlayerState: {
                PlayerState ps{};
                std::uint32_t sid = 0;
                if (!DecodePlayerState(data, len, sid, ps) || ps.slot != senderSlot) return;
                if (peers_[senderSlot].hasState && ps.sequence <= peers_[senderSlot].latestState.sequence) {
                    ++animDiag_[senderSlot].outOfOrderDrops;
                    return;
                }
                peers_[senderSlot].hasState = true;
                peers_[senderSlot].latestState = ps;
                animDiag_[senderSlot].lastReceivedState = ps.animState;
                animDiag_[senderSlot].lastReceivedStateSeq = ps.sequence;
                animDiag_[senderSlot].latencyMs = peers_[senderSlot].pingMs;
                interps_[senderSlot].PushSnapshot(ps, nowMs);
                RelayToOthers(data, len, senderSlot);
                break;
            }
            case PacketType::AnimEvent: {
                AnimTransitionEvent ev{};
                std::uint32_t sid = 0;
                if (!DecodeAnimTransitionEvent(data, len, sid, ev) || ev.slot != senderSlot) return;
                if (ev.eventSeq > lastAnimEventSeq_[senderSlot]) {
                    lastAnimEventSeq_[senderSlot] = ev.eventSeq;
                    animDiag_[senderSlot].lastReceivedAnimSeq = ev.eventSeq;
                    animDiag_[senderSlot].lastAnimTimestampMs = ev.timestampMs;
                    animDiag_[senderSlot].lastReceivedState = ev.toState;
                    ++animDiag_[senderSlot].transitionCount;
                    animDiag_[senderSlot].latencyMs = peers_[senderSlot].pingMs;
                    pendingAnimEvents_.push_back(ev);
                    RelayToOthers(data, len, senderSlot);
                }
                break;
            }
            case PacketType::OutfitSync: {
                OutfitSyncState st{};
                std::uint32_t sid = 0;
                if (!DecodeOutfitSync(data, len, sid, st) || st.slot != senderSlot) return;
                if (st.outfitSeq > lastOutfitSeq_[senderSlot]) {
                    lastOutfitSeq_[senderSlot] = st.outfitSeq;
                    pendingOutfitSyncs_.push_back(std::move(st));
                    RelayToOthers(data, len, senderSlot);
                }
                break;
            }
            case PacketType::ShotEvent: {
                ShotEvent ev{};
                std::uint32_t sid = 0;
                if (!DecodeShotEvent(data, len, sid, ev) || ev.shooterSlot != senderSlot) return;
                if (ev.eventSeq > lastEventSeq_[senderSlot]) {
                    lastEventSeq_[senderSlot] = ev.eventSeq;
                    pendingShots_.push_back(ev);
                    RelayToOthers(data, len, senderSlot);
                }
                break;
            }
            case PacketType::Teleport: {
                TeleportEvent ev{};
                std::uint32_t sid = 0;
                if (!DecodeTeleportEvent(data, len, sid, ev) || ev.initiatorSlot != senderSlot) return;
                if (ev.eventSeq > lastEventSeq_[senderSlot]) {
                    lastEventSeq_[senderSlot] = ev.eventSeq;
                    pendingTeleport_ = ev;
                    RelayToOthers(data, len, senderSlot);
                }
                break;
            }
            case PacketType::Damage: {
                DamageEvent ev{};
                if (!r.u8(ev.attackerSlot) || !r.u8(ev.victimSlot) || !r.u32(ev.eventSeq) ||
                    !r.i16(ev.amount) || !r.u32(ev.weaponHash)) return;
                if (ev.attackerSlot != senderSlot || ev.victimSlot >= kMaxPlayers) return;
                if (ev.victimSlot == 0) {
                    pendingDamage_.push_back(ev);
                } else if (peers_[ev.victimSlot].connected) {
                    SendToPeer(ev.victimSlot, data, len);
                }
                break;
            }
            case PacketType::Ping: {
                std::uint64_t sentMs = 0;
                if (!r.u64(sentMs)) return;
                Writer pong;
                pong.header(PacketType::Pong, sessionId_);
                pong.u64(sentMs);
                SendToPeer(senderSlot, pong.buf.data(), pong.buf.size());
                break;
            }
            case PacketType::Pong: {
                std::uint64_t sentMs = 0;
                if (!r.u64(sentMs) || nowMs < sentMs) return;
                peers_[senderSlot].pingMs = static_cast<std::uint32_t>(nowMs - sentMs);
                break;
            }
            default:
                break;
        }
        return;
    }

    // Client mode: while connecting, accept handshake reply from the host port even if Windows
    // replied via another local interface (e.g. multi-homed LAN + Radmin VPN), then lock endpoint.
    if (state_ == ConnectionState::Connecting) {
        if (from.sin_port != impl_->hostAddr.sin_port) return;
        if (type == PacketType::JoinAccept) {
            std::uint8_t slot = 0;
            if (!r.u8(slot) || slot >= kMaxPlayers) return;
            if (slot == 0 && !asServerHost_) return;
            impl_->hostAddr = from;
            sessionId_ = pktSession;
            localSlot_ = slot;
            state_ = ConnectionState::Connected;
            peers_[0].connected = true;
            peers_[0].slot = 0;
            peers_[0].lastSeenMs = nowMs;
            peers_[localSlot_].connected = true;
            peers_[localSlot_].slot = localSlot_;
            peers_[localSlot_].name = localName_;
            peers_[localSlot_].lastSeenMs = nowMs;
            lastError_.clear();
            Log("p2p: CLIENT connected as P" + std::to_string(localSlot_ + 1) +
                " to " + endpoint_to_string(from));
            return;
        }
        if (type == PacketType::JoinReject) {
            lastError_ = "Host rejected join (session full)";
            Stop();
            return;
        }
        return;
    }

    if (!same_endpoint(from, impl_->hostAddr)) return;

    if (state_ != ConnectionState::Connected || pktSession != sessionId_) return;
    peers_[0].lastSeenMs = nowMs;

    switch (type) {
        case PacketType::Disconnect: {
            std::uint8_t slot = 0;
            if (!r.u8(slot)) return;
            if (slot == 0) {
                lastError_ = "Host closed the session";
                Stop();
            }
            break;
        }
        case PacketType::RosterUpdate: {
            for (int i = 0; i < kMaxPlayers; ++i) {
                std::uint8_t conn = 0;
                std::uint16_t ping = 0;
                std::string name;
                if (!r.u8(conn) || !r.u16(ping) || !r.str24(name)) return;
                const bool wasConnected = peers_[i].connected;
                peers_[i].connected = (conn != 0);
                peers_[i].slot = static_cast<std::uint8_t>(i);
                peers_[i].name = name;
                if (i != localSlot_) peers_[i].pingMs = ping;
                if (wasConnected && !peers_[i].connected) {
                    peers_[i].hasState = false;
                    interps_[i].Reset();
                }
            }
            break;
        }
        case PacketType::PlayerState: {
            PlayerState ps{};
            std::uint32_t sid = 0;
            if (!DecodePlayerState(data, len, sid, ps) || ps.slot == localSlot_) return;
            if (peers_[ps.slot].hasState && ps.sequence <= peers_[ps.slot].latestState.sequence) {
                ++animDiag_[ps.slot].outOfOrderDrops;
                return;
            }
            peers_[ps.slot].connected = true;
            peers_[ps.slot].lastSeenMs = nowMs;
            peers_[ps.slot].hasState = true;
            peers_[ps.slot].latestState = ps;
            animDiag_[ps.slot].lastReceivedState = ps.animState;
            animDiag_[ps.slot].lastReceivedStateSeq = ps.sequence;
            animDiag_[ps.slot].latencyMs = peers_[ps.slot].pingMs;
            interps_[ps.slot].PushSnapshot(ps, nowMs);
            break;
        }
        case PacketType::AnimEvent: {
            AnimTransitionEvent ev{};
            std::uint32_t sid = 0;
            if (!DecodeAnimTransitionEvent(data, len, sid, ev) || ev.slot == localSlot_) return;
            if (ev.eventSeq > lastAnimEventSeq_[ev.slot]) {
                lastAnimEventSeq_[ev.slot] = ev.eventSeq;
                animDiag_[ev.slot].lastReceivedAnimSeq = ev.eventSeq;
                animDiag_[ev.slot].lastAnimTimestampMs = ev.timestampMs;
                animDiag_[ev.slot].lastReceivedState = ev.toState;
                ++animDiag_[ev.slot].transitionCount;
                animDiag_[ev.slot].latencyMs = peers_[ev.slot].pingMs;
                pendingAnimEvents_.push_back(ev);
            }
            break;
        }
        case PacketType::OutfitSync: {
            OutfitSyncState st{};
            std::uint32_t sid = 0;
            if (!DecodeOutfitSync(data, len, sid, st) || st.slot == localSlot_) return;
            if (st.outfitSeq > lastOutfitSeq_[st.slot]) {
                lastOutfitSeq_[st.slot] = st.outfitSeq;
                pendingOutfitSyncs_.push_back(std::move(st));
            }
            break;
        }
        case PacketType::WorldSync: {
            WorldState ws{};
            std::uint32_t sid = 0;
            if (!DecodeWorldState(data, len, sid, ws)) return;
            pendingWorld_ = ws;
            break;
        }
        case PacketType::ShotEvent: {
            ShotEvent ev{};
            std::uint32_t sid = 0;
            if (!DecodeShotEvent(data, len, sid, ev) || ev.shooterSlot == localSlot_) return;
            if (ev.eventSeq > lastEventSeq_[ev.shooterSlot]) {
                lastEventSeq_[ev.shooterSlot] = ev.eventSeq;
                pendingShots_.push_back(ev);
            }
            break;
        }
        case PacketType::Teleport: {
            TeleportEvent ev{};
            std::uint32_t sid = 0;
            if (!DecodeTeleportEvent(data, len, sid, ev) || ev.initiatorSlot == localSlot_) return;
            pendingTeleport_ = ev;
            break;
        }
        case PacketType::Damage: {
            DamageEvent ev{};
            if (!r.u8(ev.attackerSlot) || !r.u8(ev.victimSlot) || !r.u32(ev.eventSeq) ||
                !r.i16(ev.amount) || !r.u32(ev.weaponHash)) return;
            if (ev.victimSlot == localSlot_) {
                pendingDamage_.push_back(ev);
            }
            break;
        }
        case PacketType::Ping: {
            std::uint64_t sentMs = 0;
            if (!r.u64(sentMs)) return;
            Writer pong;
            pong.header(PacketType::Pong, sessionId_);
            pong.u64(sentMs);
            SendToHost(pong.buf.data(), pong.buf.size());
            break;
        }
        case PacketType::Pong: {
            std::uint64_t sentMs = 0;
            if (!r.u64(sentMs) || nowMs < sentMs) return;
            peers_[0].pingMs = static_cast<std::uint32_t>(nowMs - sentMs);
            peers_[localSlot_].pingMs = peers_[0].pingMs;
            break;
        }
        default:
            break;
    }
}

void Session::Poll(std::uint64_t nowMs, const PlayerState& localState, int tickHz) {
    if (!impl_ || impl_->sock == INVALID_SOCKET || state_ == ConnectionState::Disconnected) return;

    // 1. Drain all available UDP datagrams.
    std::uint8_t buf[2048];
    for (int i = 0; i < 64; ++i) {
        sockaddr_in from{};
        int fromLen = sizeof(from);
        const int n = recvfrom(impl_->sock, reinterpret_cast<char*>(buf), sizeof(buf), 0,
                               reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n <= 0) {
            if (n == SOCKET_ERROR) {
                const int err = WSAGetLastError();
                if (err != WSAEWOULDBLOCK) lastSocketError_ = err;
            }
            break;
        }
        ++packetsReceived_;
        HandlePacket(buf, static_cast<std::size_t>(n), &from, fromLen, nowMs);
        if (state_ == ConnectionState::Disconnected) return;
    }

    // 2. Retry JoinRequest while connecting.
    if (state_ == ConnectionState::Connecting) {
        if (nowMs - lastJoinSendMs_ >= kJoinRetryIntervalMs) {
            Writer w;
            w.header(PacketType::JoinRequest, 0);
            w.str24(localName_);
            if (asServerHost_) w.u8(1);
            SendToHost(w.buf.data(), w.buf.size());
            lastJoinSendMs_ = nowMs;
            if (nowMs - lastJoinLogMs_ >= 5000) {
                lastJoinLogMs_ = nowMs;
                Log("p2p: CLIENT waiting for JoinAccept from " + endpoint_to_string(impl_->hostAddr) +
                    " (tx=" + std::to_string(packetsSent_) + " rx=" + std::to_string(packetsReceived_) +
                    " wsa=" + std::to_string(lastSocketError_) + ")");
            }
        }
        return;
    }

    // 3. Check peer timeouts and send periodic heartbeats / pings.
    if (state_ == ConnectionState::Hosting) {
        bool rosterChanged = false;
        for (int i = 1; i < kMaxPlayers; ++i) {
            if (peers_[i].connected && nowMs > peers_[i].lastSeenMs &&
                nowMs - peers_[i].lastSeenMs >= kPeerTimeoutMs) {
                peers_[i] = {};
                peers_[i].slot = static_cast<std::uint8_t>(i);
                interps_[i].Reset();
                impl_->hasPeerAddr[i] = false;
                rosterChanged = true;
            }
        }
        if (rosterChanged) SendRosterToAll();

        if (nowMs - lastHeartbeatMs_ >= kHeartbeatIntervalMs) {
            lastHeartbeatMs_ = nowMs;
            Writer ping;
            ping.header(PacketType::Ping, sessionId_);
            ping.u64(nowMs);
            RelayToOthers(ping.buf.data(), ping.buf.size(), -1);
            SendRosterToAll();
        }
    } else if (state_ == ConnectionState::Connected) {
        if (nowMs > peers_[0].lastSeenMs && nowMs - peers_[0].lastSeenMs >= kPeerTimeoutMs) {
            lastError_ = "Connection to host timed out";
            Stop();
            return;
        }
        if (nowMs - lastHeartbeatMs_ >= kHeartbeatIntervalMs) {
            lastHeartbeatMs_ = nowMs;
            Writer ping;
            ping.header(PacketType::Ping, sessionId_);
            ping.u64(nowMs);
            SendToHost(ping.buf.data(), ping.buf.size());
        }
    }

    // 3b. Process redundant reliable retransmits for recent AnimTransitionEvents.
    for (auto it = animResends_.begin(); it != animResends_.end();) {
        if (nowMs >= it->nextSendMs) {
            if (state_ == ConnectionState::Hosting) {
                RelayToOthers(it->packet.data(), it->packet.size(), -1);
            } else {
                SendToHost(it->packet.data(), it->packet.size());
            }
            --it->remaining;
            if (it->remaining <= 0) {
                it = animResends_.erase(it);
                continue;
            }
            it->nextSendMs = nowMs + 35;
        }
        ++it;
    }

    // 4. Broadcast local player state at tickHz (clamped 10..60 Hz).
    const int hz = std::clamp(tickHz, 10, 60);
    const std::uint64_t intervalMs = static_cast<std::uint64_t>(1000 / hz);
    if (nowMs - lastStateSendMs_ >= intervalMs) {
        lastStateSendMs_ = nowMs;
        PlayerState outgoing = localState;
        outgoing.slot = localSlot_;
        outgoing.sequence = ++txStateSeq_;
        outgoing.timestampMs = nowMs;
        outgoing.heading = NormalizeHeadingRad(outgoing.heading);
        peers_[localSlot_].hasState = true;
        peers_[localSlot_].latestState = outgoing;
        peers_[localSlot_].lastSeenMs = nowMs;

        const auto pkt = EncodePlayerState(sessionId_, outgoing);
        if (state_ == ConnectionState::Hosting) {
            RelayToOthers(pkt.data(), pkt.size(), -1);
        } else {
            SendToHost(pkt.data(), pkt.size());
        }
    }
}

void Session::BroadcastWorldState(std::uint64_t nowMs, const WorldState& world, bool force) {
    if (!IsHost()) return;
    if (!force && nowMs - lastWorldSendMs_ < kWorldSyncIntervalMs) return;
    lastWorldSendMs_ = nowMs;
    const auto pkt = EncodeWorldState(sessionId_, world);
    if (state_ == ConnectionState::Hosting) {
        RelayToOthers(pkt.data(), pkt.size(), -1);
    } else {
        SendToHost(pkt.data(), pkt.size());
    }
}

void Session::SendShot(const Vec3f& origin, const Vec3f& target, std::uint32_t weaponHash) {
    if (!IsConnected()) return;
    ShotEvent ev{};
    ev.shooterSlot = localSlot_;
    ev.eventSeq = ++txEventSeq_;
    ev.weaponHash = weaponHash;
    ev.origin = origin;
    ev.target = target;
    const auto pkt = EncodeShotEvent(sessionId_, ev);
    if (state_ == ConnectionState::Hosting) RelayToOthers(pkt.data(), pkt.size(), -1);
    else SendToHost(pkt.data(), pkt.size());
}

void Session::SendTeleport(const Vec3f& pos, float heading) {
    if (!IsConnected()) return;
    TeleportEvent ev{};
    ev.initiatorSlot = localSlot_;
    ev.eventSeq = ++txEventSeq_;
    ev.targetPos = pos;
    ev.heading = heading;
    const auto pkt = EncodeTeleportEvent(sessionId_, ev);
    if (state_ == ConnectionState::Hosting) RelayToOthers(pkt.data(), pkt.size(), -1);
    else SendToHost(pkt.data(), pkt.size());
}

void Session::SendDamage(std::uint8_t victimSlot, std::int16_t amount, std::uint32_t weaponHash) {
    if (!IsConnected() || victimSlot >= kMaxPlayers || victimSlot == localSlot_) return;
    Writer w;
    w.header(PacketType::Damage, sessionId_);
    w.u8(localSlot_);
    w.u8(victimSlot);
    w.u32(++txEventSeq_);
    w.i16(amount);
    w.u32(weaponHash);
    if (state_ == ConnectionState::Hosting) SendToPeer(victimSlot, w.buf.data(), w.buf.size());
    else SendToHost(w.buf.data(), w.buf.size());
}

bool Session::SampleRemotePeer(std::uint8_t peerSlot, std::uint64_t nowMs, PlayerState& out) const {
    if (peerSlot >= kMaxPlayers || peerSlot == localSlot_ || !peers_[peerSlot].connected) return false;
    return interps_[peerSlot].Sample(nowMs, out);
}

void Session::SendAnimTransition(std::uint64_t nowMs, const AnimTransitionEvent& inputEv) {
    if (!IsConnected()) return;
    AnimTransitionEvent ev = inputEv;
    ev.slot = localSlot_;
    ev.eventSeq = ++txAnimSeq_;
    ev.timestampMs = nowMs;
    ev.heading = NormalizeHeadingRad(ev.heading);

    const auto pkt = EncodeAnimTransitionEvent(sessionId_, ev);
    if (state_ == ConnectionState::Hosting) {
        RelayToOthers(pkt.data(), pkt.size(), -1);
    } else {
        SendToHost(pkt.data(), pkt.size());
    }
    // Queue 2 redundant retransmits (35ms apart) so discrete transitions survive UDP packet loss.
    if (animResends_.size() < 16) {
        animResends_.push_back({pkt, nowMs + 35, 2});
    }
}

std::vector<AnimTransitionEvent> Session::ConsumeAnimTransitions() {
    std::vector<AnimTransitionEvent> out;
    out.swap(pendingAnimEvents_);
    return out;
}

void Session::SendOutfitSync(std::uint64_t nowMs, const OutfitSyncState& inputOutfit) {
    if (!IsConnected() || inputOutfit.pieces.empty()) return;
    OutfitSyncState st = inputOutfit;
    st.slot = localSlot_;
    st.outfitSeq = ++txOutfitSeq_;
    const auto pkt = EncodeOutfitSync(sessionId_, st);
    if (state_ == ConnectionState::Hosting) {
        RelayToOthers(pkt.data(), pkt.size(), -1);
    } else {
        SendToHost(pkt.data(), pkt.size());
    }
    // Redundantly retransmit twice (75ms apart) so outfit packets survive UDP loss.
    if (animResends_.size() < 24) {
        animResends_.push_back({pkt, nowMs + 75, 2});
    }
}

std::vector<OutfitSyncState> Session::ConsumeOutfitSyncs() {
    std::vector<OutfitSyncState> out;
    out.swap(pendingOutfitSyncs_);
    return out;
}

std::vector<ShotEvent> Session::ConsumeShots() {
    auto out = std::move(pendingShots_);
    pendingShots_.clear();
    return out;
}

std::optional<TeleportEvent> Session::ConsumeTeleport() {
    auto out = pendingTeleport_;
    pendingTeleport_.reset();
    return out;
}

std::vector<DamageEvent> Session::ConsumeDamageEvents() {
    auto out = std::move(pendingDamage_);
    pendingDamage_.clear();
    return out;
}

std::optional<WorldState> Session::ConsumeWorldState() {
    auto out = pendingWorld_;
    pendingWorld_.reset();
    return out;
}

void Session::StartLanScan(std::uint16_t port, std::uint64_t nowMs) {
    StopLanScan();
    if (!impl_ || !impl_->EnsureWsa()) return;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return;
    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    int broadcast = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&broadcast), sizeof(broadcast));
    disable_udp_connreset(s);

    sockaddr_in bindAddr{};
    bindAddr.sin_family = AF_INET;
    bindAddr.sin_addr.s_addr = INADDR_ANY;
    bindAddr.sin_port = 0;
    if (bind(s, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == SOCKET_ERROR) {
        closesocket(s);
        return;
    }
    impl_->scanSock = s;
    scanPort_ = port ? port : kDefaultPort;
    lastScanBroadcastMs_ = 0;
    lastTailscaleRefreshMs_ = 0;
    cachedTailscalePeers_.clear();
    discoveredHosts_.clear();
    PollLanScan(nowMs);
}

void Session::PollLanScan(std::uint64_t nowMs) {
    if (!impl_ || impl_->scanSock == INVALID_SOCKET) return;

    // Broadcast discovery probe on EVERY active network adapter + direct unicast to all online Tailscale P2P peers!
    if (lastScanBroadcastMs_ == 0 || nowMs - lastScanBroadcastMs_ >= 1500) {
        lastScanBroadcastMs_ = nowMs;
        Writer req;
        req.header(PacketType::DiscoverReq, 0);

        std::vector<std::uint32_t> targets;
        auto addTarget = [&](std::uint32_t netAddr) {
            if (netAddr == 0) return;
            if (std::find(targets.begin(), targets.end(), netAddr) == targets.end()) {
                targets.push_back(netAddr);
            }
        };

        // 1. Always probe global broadcast and local loopback.
        addTarget(INADDR_BROADCAST);
        addTarget(htonl(INADDR_LOOPBACK));

        // 2. Refresh online Tailscale peers via `tailscale status` (cached for 10s so scans stay non-blocking).
        if (lastTailscaleRefreshMs_ == 0 || nowMs - lastTailscaleRefreshMs_ >= 10000) {
            lastTailscaleRefreshMs_ = nowMs;
            const auto localIps = GetLocalIpv4Addresses();
            const std::string selfTs = (!localIps.empty() && IsTailscaleIpv4(localIps[0])) ? localIps[0] : std::string{};
            cachedTailscalePeers_ = GetTailscalePeerIpv4s(selfTs);
        }
        for (const auto& tsPeer : cachedTailscalePeers_) {
            in_addr addr{};
            if (inet_pton(AF_INET, tsPeer.c_str(), &addr) == 1) {
                addTarget(addr.s_addr);
            }
        }

        // 3. Directed subnet broadcast on every active IPv4 interface (LAN / Wi-Fi).
        DWORD ifBytes = 0;
        INTERFACE_INFO ifList[32]{};
        if (WSAIoctl(impl_->scanSock, SIO_GET_INTERFACE_LIST, nullptr, 0,
                     ifList, sizeof(ifList), &ifBytes, nullptr, nullptr) == 0) {
            const DWORD count = ifBytes / sizeof(INTERFACE_INFO);
            for (DWORD i = 0; i < count; ++i) {
                const ULONG flags = ifList[i].iiFlags;
                if (!(flags & IFF_UP) || (flags & IFF_LOOPBACK)) continue;
                const auto ip = ifList[i].iiAddress.AddressIn.sin_addr.s_addr;
                const auto mask = ifList[i].iiNetmask.AddressIn.sin_addr.s_addr;
                if (ip != 0 && mask != 0) {
                    const std::uint32_t bcast = ip | ~mask;
                    addTarget(bcast);
                }
            }
        }

        // 4. Direct unicast probe to known IPv4 LAN/Tailscale neighbors.
        ULONG tableSize = 0;
        if (GetIpNetTable(nullptr, &tableSize, FALSE) == ERROR_INSUFFICIENT_BUFFER && tableSize > 0 && tableSize <= 65536) {
            std::vector<std::uint8_t> tableBuf(tableSize);
            auto* table = reinterpret_cast<MIB_IPNETTABLE*>(tableBuf.data());
            if (GetIpNetTable(table, &tableSize, FALSE) == NO_ERROR) {
                for (DWORD i = 0; i < table->dwNumEntries && targets.size() < 96; ++i) {
                    const auto& row = table->table[i];
                    if (row.dwType == MIB_IPNET_TYPE_INVALID) continue;
                    const std::uint32_t hostOrder = ntohl(row.dwAddr);
                    const std::uint8_t firstOctet = static_cast<std::uint8_t>((hostOrder >> 24) & 0xFF);
                    // Probe LAN and Tailscale subnets (10.x, 100.x Tailscale, 172.16-31.x, 192.168.x).
                    if (firstOctet == 10 || firstOctet == 100 ||
                        firstOctet == 172 || firstOctet == 192) {
                        addTarget(row.dwAddr);
                    }
                }
            }
        }

        for (std::uint32_t addr : targets) {
            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_addr.s_addr = addr;
            dst.sin_port = htons(scanPort_);
            sendto(impl_->scanSock, reinterpret_cast<const char*>(req.buf.data()),
                   static_cast<int>(req.buf.size()), 0,
                   reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
        }

        if (nowMs - lastJoinLogMs_ >= 4500) {
            lastJoinLogMs_ = nowMs;
            Log("p2p: SCAN probed " + std::to_string(targets.size()) +
                " targets (" + std::to_string(cachedTailscalePeers_.size()) +
                " Tailscale peers) on UDP " + std::to_string(scanPort_) +
                " (found=" + std::to_string(discoveredHosts_.size()) + ")");
        }
    }

    // Drain incoming DiscoverResp packets.
    std::uint8_t buf[256];
    for (int i = 0; i < 32; ++i) {
        sockaddr_in from{};
        int fromLen = sizeof(from);
        const int n = recvfrom(impl_->scanSock, reinterpret_cast<char*>(buf), sizeof(buf), 0,
                               reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n <= 0) break;
        Reader r{buf, static_cast<std::size_t>(n), 0};
        PacketType type{};
        std::uint32_t sid = 0;
        std::uint16_t hostPort = 0;
        std::uint8_t playerCount = 0, maxPlayers = 0;
        std::string hostName;
        if (!r.header(type, sid) || type != PacketType::DiscoverResp) continue;
        if (!r.u16(hostPort) || !r.u8(playerCount) || !r.u8(maxPlayers) || !r.str24(hostName)) continue;

        char ipBuf[INET_ADDRSTRLEN]{};
        if (!inet_ntop(AF_INET, &from.sin_addr, ipBuf, sizeof(ipBuf))) continue;
        const std::string addrStr(ipBuf);
        const std::uint16_t resolvedPort = hostPort ? hostPort : ntohs(from.sin_port);

        auto it = std::find_if(discoveredHosts_.begin(), discoveredHosts_.end(), [&](const DiscoveredHost& h) {
            return h.address == addrStr && h.port == resolvedPort;
        });
        if (it != discoveredHosts_.end()) {
            it->hostName = sanitize_name(hostName);
            it->playerCount = playerCount;
            it->maxPlayers = maxPlayers;
            it->lastSeenMs = nowMs;
        } else if (discoveredHosts_.size() < 8) {
            const DiscoveredHost found{addrStr, resolvedPort, sanitize_name(hostName), playerCount, maxPlayers, nowMs};
            discoveredHosts_.push_back(found);
            Log("p2p: SCAN found host '" + found.hostName + "' at " + addrStr + ":" +
                std::to_string(resolvedPort) + " (" + std::to_string(playerCount) + "/" +
                std::to_string(maxPlayers) + ")");
        }
    }

    // Expire stale LAN hosts after 5 seconds.
    discoveredHosts_.erase(
        std::remove_if(discoveredHosts_.begin(), discoveredHosts_.end(), [&](const DiscoveredHost& h) {
            return nowMs > h.lastSeenMs && nowMs - h.lastSeenMs > 5000;
        }),
        discoveredHosts_.end());
}

void Session::StopLanScan() {
    if (impl_) impl_->CloseScanSocket();
    discoveredHosts_.clear();
    lastScanBroadcastMs_ = 0;
}

} // namespace coop_p2p
