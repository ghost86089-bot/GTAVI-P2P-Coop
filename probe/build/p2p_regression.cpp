#include "../coop_p2p.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <thread>
#include <chrono>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

bool nearf(float a, float b, float eps = 0.05f) {
    return std::fabs(a - b) <= eps;
}

float dist3(const coop_p2p::Vec3f& a, const coop_p2p::Vec3f& b) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float dz = b.z - a.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

bool test_wire_encoding_and_validation() {
    coop_p2p::PlayerState in{};
    in.slot = 2;
    in.sequence = 42;
    in.timestampMs = 123456789ull;
    in.flags = coop_p2p::PlayerFlags::kInVehicle | coop_p2p::PlayerFlags::kIsDriver | coop_p2p::PlayerFlags::kIsAiming;
    in.animState = coop_p2p::AnimState::InVehicle;
    in.pos = {100.5f, -250.25f, 18.75f};
    in.vel = {12.0f, -4.5f, 0.25f};
    in.heading = 4.75f; // radians
    in.moveBlend = 2.25f;
    in.playbackRate = 1.15f;
    in.interactionHash = 0xAABBCCDDu;
    in.aimTarget = {140.0f, -200.0f, 19.5f};
    in.weaponHash = 0x1B06D571u;
    in.ammo = 64;
    in.health = 185;
    in.maxHealth = 200;
    in.modelHash = 0x3F959856u;
    in.charHash = 0xD058819Fu;
    in.outfitHash = 0x55667788u;
    in.vehNetId = 999;
    in.vehModel = 0xCAFEBABEu;
    in.vehSeat = -1;
    in.vehPos = {101.0f, -250.0f, 18.0f};
    in.vehRot = {1.5f, -2.5f, 275.5f};
    in.vehVel = {12.0f, -4.5f, 0.0f};

    const auto bytes = coop_p2p::EncodePlayerState(0x12345678u, in);
    std::uint32_t sid = 0;
    coop_p2p::PlayerState out{};
    if (!coop_p2p::DecodePlayerState(bytes.data(), bytes.size(), sid, out)) return false;
    if (sid != 0x12345678u || out.slot != 2 || out.sequence != 42 || out.timestampMs != in.timestampMs ||
        out.flags != in.flags || out.animState != coop_p2p::AnimState::InVehicle) return false;
    if (!nearf(out.pos.x, in.pos.x) || !nearf(out.heading, in.heading, 0.001f) || !nearf(out.moveBlend, in.moveBlend) ||
        !nearf(out.playbackRate, in.playbackRate, 0.01f) || out.interactionHash != in.interactionHash ||
        out.charHash != in.charHash || out.outfitHash != in.outfitHash ||
        out.vehSeat != -1 || out.vehModel != in.vehModel) return false;

    // AnimTransitionEvent round-trip encoding & validation.
    coop_p2p::AnimTransitionEvent aev{};
    aev.slot = 1;
    aev.eventSeq = 7;
    aev.timestampMs = 999888ull;
    aev.fromState = coop_p2p::AnimState::Walk;
    aev.toState = coop_p2p::AnimState::Interact;
    aev.animFlags = coop_p2p::PlayerFlags::kIsInteracting;
    aev.interactionHash = 0xCAFE1234u;
    aev.weaponHash = 0x1B06D571u;
    aev.heading = 2.25f;
    aev.moveBlend = 1.0f;
    aev.playbackRate = 1.05f;
    aev.pos = {10.0f, 20.0f, 30.0f};
    const auto abytes = coop_p2p::EncodeAnimTransitionEvent(0x12345678u, aev);
    coop_p2p::AnimTransitionEvent aout{};
    if (!coop_p2p::DecodeAnimTransitionEvent(abytes.data(), abytes.size(), sid, aout)) return false;
    if (aout.slot != 1 || aout.eventSeq != 7 || aout.fromState != coop_p2p::AnimState::Walk ||
        aout.toState != coop_p2p::AnimState::Interact || aout.interactionHash != 0xCAFE1234u) return false;

    // Truncated packet must fail cleanly.
    if (coop_p2p::DecodePlayerState(bytes.data(), bytes.size() - 5, sid, out)) return false;

    // Out-of-bounds position must be rejected by packet validator.
    coop_p2p::PlayerState bad = in;
    bad.pos = {999999.0f, 0.0f, 0.0f};
    const auto badBytes = coop_p2p::EncodePlayerState(0x12345678u, bad);
    if (coop_p2p::DecodePlayerState(badBytes.data(), badBytes.size(), sid, out)) return false;

    coop_p2p::WorldState ws{14, 35, 22, 3, 0xABCD1234u};
    const auto wbytes = coop_p2p::EncodeWorldState(0x12345678u, ws);
    coop_p2p::WorldState wsOut{};
    if (!coop_p2p::DecodeWorldState(wbytes.data(), wbytes.size(), sid, wsOut)) return false;
    if (wsOut.hour != 14 || wsOut.minute != 35 || wsOut.second != 22 || wsOut.flags != 3 || wsOut.weatherHash != ws.weatherHash) return false;

    return true;
}

// Scenario 7: Player rotation in radians (including 0 <-> 2*pi wrap-around) + teleport snap.
bool test_rotation_and_interpolator() {
    coop_p2p::PeerInterpolator interp;
    interp.SetInterpDelayMs(50);

    coop_p2p::PlayerState s1{};
    s1.sequence = 1;
    s1.timestampMs = 1000;
    s1.pos = {0.0f, 0.0f, 0.0f};
    s1.vel = {5.0f, 0.0f, 0.0f};
    s1.heading = kTwoPi - 0.18f; // ~6.103 rad (~350 deg)

    coop_p2p::PlayerState s2{};
    s2.sequence = 2;
    s2.timestampMs = 1100;
    s2.pos = {0.5f, 0.0f, 0.0f};
    s2.vel = {5.0f, 0.0f, 0.0f};
    s2.heading = 0.18f; // ~10 deg

    interp.PushSnapshot(s1, 1000);
    interp.PushSnapshot(s2, 1100);

    // At nowMs=1100, renderMs = 1100 - 50 = 1050 (exact midpoint of [1000, 1100]).
    coop_p2p::PlayerState mid{};
    if (!interp.Sample(1100, mid)) return false;
    if (!nearf(mid.pos.x, 0.25f, 0.02f)) return false;
    // Shortest-path radian midpoint between (2*pi - 0.18) and 0.18 is 0.0 (or 2*pi).
    const float hdgErr = std::fabs(coop_p2p::WrapHeadingDeltaRad(mid.heading - 0.0f));
    if (hdgErr > 0.02f) {
        std::fprintf(stderr, "Radian wrap interpolation failed: heading=%.4f err=%.4f\n", mid.heading, hdgErr);
        return false;
    }

    // Out-of-order sequence must be dropped.
    coop_p2p::PlayerState stale = s1;
    stale.pos = {-99.0f, 0.0f, 0.0f};
    interp.PushSnapshot(stale, 1120);
    if (interp.BufferedCount() != 2) return false;

    // Teleport (>10m) should snap immediately.
    coop_p2p::PlayerState s3{};
    s3.sequence = 3;
    s3.timestampMs = 1200;
    s3.pos = {500.0f, 500.0f, 10.0f};
    s3.heading = 1.5708f;
    interp.PushSnapshot(s3, 1200);
    coop_p2p::PlayerState snapped{};
    if (!interp.Sample(1200, snapped)) return false;
    if (!nearf(snapped.pos.x, 500.0f) || !nearf(snapped.pos.y, 500.0f) || !nearf(snapped.heading, 1.5708f, 0.02f)) return false;

    std::printf("  [PASS] Scenario 7: Radian rotation wrap & teleport snap (hdgErr=%.4f rad)\n", hdgErr);
    return true;
}

// Scenarios 1, 2, 3, 4, 5, 6, 8: Full two-player lifecycle (join, distinct spawns, host moving,
// guest moving, walk/run/sprint, jump/fall/land, disconnect & reconnect).
bool test_two_player_positioning_and_animations() {
    coop_p2p::Session host, guest;
    std::uint64_t now = 10000;

    if (!host.StartHost(0, "HostP1", now)) return false;
    const std::uint16_t port = host.BoundPort();
    if (port == 0) return false;
    if (!guest.StartClient("127.0.0.1", port, "GuestP2", now)) return false;

    // Scenario 1 & 2: Distinct spawn locations.
    coop_p2p::PlayerState stHost{}, stGuest{};
    stHost.pos = {-2755.25f, -2917.17f, 12.30f};
    stHost.heading = 1.25f;
    stGuest.pos = {-2690.50f, -2840.80f, 14.10f};
    stGuest.heading = 4.50f;

    for (int i = 0; i < 20; ++i) {
        now += 33;
        host.Poll(now, stHost, 30);
        guest.Poll(now, stGuest, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    if (!guest.IsConnected() || host.ConnectedPlayerCount() != 2) return false;

    coop_p2p::PlayerState obsHost{}, obsGuest{};
    if (!guest.SampleRemotePeer(0, now, obsHost) || !host.SampleRemotePeer(1, now, obsGuest)) return false;
    const float spawnErrHost = dist3(obsHost.pos, stHost.pos);
    const float spawnErrGuest = dist3(obsGuest.pos, stGuest.pos);
    if (spawnErrHost > 0.05f || spawnErrGuest > 0.05f) {
        std::fprintf(stderr, "Spawn position error too high: host=%.3fm guest=%.3fm\n", spawnErrHost, spawnErrGuest);
        return false;
    }
    std::printf("  [PASS] Scenarios 1 & 2: Two players join & distinct spawns (err host=%.3fm guest=%.3fm)\n",
                spawnErrHost, spawnErrGuest);

    // Scenario 3 & 5: Host moves (Walk -> Run -> Sprint) while Guest observes.
    float maxHostMoveErr = 0.0f;
    bool sawWalk = false, sawRun = false, sawSprint = false;
    for (int step = 1; step <= 30; ++step) {
        now += 33;
        const float dt = 0.033f;
        float speed = 1.6f;
        if (step <= 10) {
            speed = 1.6f;
            stHost.animState = coop_p2p::AnimState::Walk;
            stHost.flags = coop_p2p::PlayerFlags::kIsWalking;
            stHost.moveBlend = 1.0f;
        } else if (step <= 20) {
            speed = 3.5f;
            stHost.animState = coop_p2p::AnimState::Run;
            stHost.flags = coop_p2p::PlayerFlags::kIsRunning;
            stHost.moveBlend = 2.1f;
        } else {
            speed = 6.0f;
            stHost.animState = coop_p2p::AnimState::Sprint;
            stHost.flags = coop_p2p::PlayerFlags::kIsSprinting;
            stHost.moveBlend = 3.0f;
        }
        stHost.vel = {speed, 0.0f, 0.0f};
        stHost.pos.x += speed * dt;
        stHost.heading = 4.7124f; // East (+X) in GTA VI radians

        host.Poll(now, stHost, 30);
        guest.Poll(now, stGuest, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));

        // Sample with render time matching interpolation buffer (~45ms behind).
        if (step >= 4 && guest.SampleRemotePeer(0, now, obsHost)) {
            if (obsHost.animState == coop_p2p::AnimState::Walk) sawWalk = true;
            if (obsHost.animState == coop_p2p::AnimState::Run) sawRun = true;
            if (obsHost.animState == coop_p2p::AnimState::Sprint) sawSprint = true;
            // Expected position ~16ms ago along velocity.
            const coop_p2p::Vec3f expected{stHost.pos.x - speed * 0.016f, stHost.pos.y, stHost.pos.z};
            maxHostMoveErr = std::max(maxHostMoveErr, dist3(obsHost.pos, expected));
        }
    }
    if (!sawWalk || !sawRun || !sawSprint || maxHostMoveErr > 0.35f) {
        std::fprintf(stderr, "Host movement/anim sync failed: walk=%d run=%d sprint=%d maxErr=%.3fm\n",
                     sawWalk, sawRun, sawSprint, maxHostMoveErr);
        return false;
    }
    std::printf("  [PASS] Scenarios 3 & 5: Host Walk/Run/Sprint observed by Guest (maxErr=%.3fm)\n", maxHostMoveErr);

    // Scenario 4 & 6: Guest moves + Jump -> Fall -> Land while Host observes.
    float maxGuestMoveErr = 0.0f;
    bool sawJump = false, sawFall = false, sawLand = false;
    for (int step = 1; step <= 24; ++step) {
        now += 33;
        const float dt = 0.033f;
        stGuest.vel = {0.0f, 3.0f, 0.0f};
        if (step <= 6) {
            stGuest.animState = coop_p2p::AnimState::Jump;
            stGuest.flags = coop_p2p::PlayerFlags::kIsJumping;
            stGuest.vel.z = 3.5f;
        } else if (step <= 14) {
            stGuest.animState = coop_p2p::AnimState::Fall;
            stGuest.flags = coop_p2p::PlayerFlags::kIsFalling;
            stGuest.vel.z = -3.0f;
        } else if (step <= 19) {
            stGuest.animState = coop_p2p::AnimState::Land;
            stGuest.flags = 0;
            stGuest.vel.z = 0.0f;
        } else {
            stGuest.animState = coop_p2p::AnimState::Idle;
            stGuest.flags = 0;
            stGuest.vel = {0.0f, 0.0f, 0.0f};
        }
        stGuest.pos.x += stGuest.vel.x * dt;
        stGuest.pos.y += stGuest.vel.y * dt;
        stGuest.pos.z += stGuest.vel.z * dt;

        host.Poll(now, stHost, 30);
        guest.Poll(now, stGuest, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));

        if (step >= 4 && host.SampleRemotePeer(1, now, obsGuest)) {
            if (obsGuest.animState == coop_p2p::AnimState::Jump) sawJump = true;
            if (obsGuest.animState == coop_p2p::AnimState::Fall) sawFall = true;
            if (obsGuest.animState == coop_p2p::AnimState::Land) sawLand = true;
            const coop_p2p::Vec3f expected{
                stGuest.pos.x - stGuest.vel.x * 0.016f,
                stGuest.pos.y - stGuest.vel.y * 0.016f,
                stGuest.pos.z - stGuest.vel.z * 0.016f
            };
            maxGuestMoveErr = std::max(maxGuestMoveErr, dist3(obsGuest.pos, expected));
        }
    }
    if (!sawJump || !sawFall || !sawLand || maxGuestMoveErr > 0.45f) {
        std::fprintf(stderr, "Guest move/jump/land sync failed: jump=%d fall=%d land=%d maxErr=%.3fm\n",
                     sawJump, sawFall, sawLand, maxGuestMoveErr);
        return false;
    }
    std::printf("  [PASS] Scenarios 4 & 6: Guest move + Jump/Fall/Land observed by Host (maxErr=%.3fm)\n", maxGuestMoveErr);

    // Scenario 8: Disconnect & Reconnect.
    guest.Stop();
    for (int i = 0; i < 6; ++i) {
        now += 33;
        host.Poll(now, stHost, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    if (host.ConnectedPlayerCount() != 1) return false;

    stGuest.pos = {-2500.0f, -2500.0f, 15.0f};
    if (!guest.StartClient("127.0.0.1", port, "GuestP2_Rejoined", now)) return false;
    for (int i = 0; i < 20; ++i) {
        now += 33;
        host.Poll(now, stHost, 30);
        guest.Poll(now, stGuest, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    if (!guest.IsConnected() || host.ConnectedPlayerCount() != 2) return false;
    if (!host.SampleRemotePeer(1, now, obsGuest) || dist3(obsGuest.pos, stGuest.pos) > 0.1f) return false;
    std::printf("  [PASS] Scenario 8: Disconnect and clean reconnect verified\n");

    guest.Stop();
    host.Stop();
    return true;
}

// Scenario 10: Network latency (jitter 35-65ms) and 20% packet loss with measured position error.
bool test_latency_and_packet_loss() {
    coop_p2p::PeerInterpolator interp;
    interp.SetInterpDelayMs(55);

    const float vx = 4.0f; // 4 m/s run speed
    const float vy = 2.0f;
    float sumErr = 0.0f;
    float maxErr = 0.0f;
    int samples = 0;

    for (int tick = 0; tick < 60; ++tick) {
        const std::uint64_t sendMs = 5000 + static_cast<std::uint64_t>(tick) * 33;
        const float tSec = static_cast<float>(tick) * 0.033f;

        // Drop every 5th packet (20% packet loss).
        if (tick % 5 != 2) {
            coop_p2p::PlayerState s{};
            s.sequence = static_cast<std::uint32_t>(tick + 1);
            s.timestampMs = sendMs;
            s.pos = {vx * tSec, vy * tSec, 10.0f};
            s.vel = {vx, vy, 0.0f};
            s.heading = coop_p2p::NormalizeHeadingRad(std::atan2(-vx, vy));
            s.animState = coop_p2p::AnimState::Run;
            // Simulated jitter: 40ms +/- 12ms.
            const std::uint64_t latencyMs = 40 + static_cast<std::uint64_t>((tick * 17) % 25);
            interp.PushSnapshot(s, sendMs + latencyMs);
        }

        if (tick >= 5) {
            const std::uint64_t evalMs = sendMs + 55;
            coop_p2p::PlayerState est{};
            if (!interp.Sample(evalMs, est)) return false;
            // Ground truth at (evalMs - interpDelay - avgLatency) ~= sendMs - 40ms.
            const float truthSec = std::max(0.0f, static_cast<float>(evalMs - 55 - 52 - 5000) * 0.001f);
            const coop_p2p::Vec3f truth{vx * truthSec, vy * truthSec, 10.0f};
            const float err = dist3(est.pos, truth);
            sumErr += err;
            maxErr = std::max(maxErr, err);
            ++samples;
        }
    }

    const float meanErr = samples > 0 ? (sumErr / static_cast<float>(samples)) : 999.0f;
    if (meanErr > 0.20f || maxErr > 0.35f) {
        std::fprintf(stderr, "Latency/loss test error too high: mean=%.3fm max=%.3fm\n", meanErr, maxErr);
        return false;
    }
    std::printf("  [PASS] Scenario 10: Jitter + 20%% packet loss (meanErr=%.3fm, maxErr=%.3fm)\n", meanErr, maxErr);
    return true;
}

// Scenario 9: Four-player simultaneous synchronization (loopback Host + 3 Clients + 5th rejection).
bool test_four_player_loopback_session() {
    coop_p2p::Session host, c1, c2, c3, c4;
    std::uint64_t now = 10000;

    if (!host.StartHost(0, "HostP1", now)) return false;
    const std::uint16_t port = host.BoundPort();
    if (port == 0) return false;

    if (!c1.StartClient("127.0.0.1", port, "PeerP2", now)) return false;
    if (!c2.StartClient("127.0.0.1", port, "PeerP3", now)) return false;
    if (!c3.StartClient("127.0.0.1", port, "PeerP4", now)) return false;

    coop_p2p::PlayerState stHost{}, st1{}, st2{}, st3{};
    stHost.pos = {10.0f, 20.0f, 30.0f};
    st1.pos = {15.0f, 25.0f, 30.0f};
    st2.pos = {20.0f, 30.0f, 30.0f};
    st3.pos = {25.0f, 35.0f, 30.0f};

    for (int step = 0; step < 25; ++step) {
        now += 40;
        stHost.pos.x += 0.1f;
        st1.pos.y += 0.1f;
        st2.pos.x -= 0.1f;
        st3.pos.y -= 0.1f;
        host.Poll(now, stHost, 30);
        c1.Poll(now, st1, 30);
        c2.Poll(now, st2, 30);
        c3.Poll(now, st3, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    if (!c1.IsConnected() || !c2.IsConnected() || !c3.IsConnected()) return false;
    if (host.ConnectedPlayerCount() != 4) return false;

    // 5th player must be rejected cleanly when 4/4 full.
    if (!c4.StartClient("127.0.0.1", port, "ExtraP5", now)) return false;
    for (int step = 0; step < 10; ++step) {
        now += 40;
        host.Poll(now, stHost, 30);
        c4.Poll(now, st1, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (c4.IsConnected() || c4.IsActive()) return false;

    // Verify every peer observes all other peers with accurate coordinates.
    coop_p2p::PlayerState sampledHost{}, sampled2{}, sampled3{};
    if (!c1.SampleRemotePeer(0, now, sampledHost)) return false;
    if (!c1.SampleRemotePeer(2, now, sampled2)) return false;
    if (!c1.SampleRemotePeer(3, now, sampled3)) return false;
    if (dist3(sampledHost.pos, stHost.pos) > 0.5f ||
        dist3(sampled2.pos, st2.pos) > 0.5f ||
        dist3(sampled3.pos, st3.pos) > 0.5f) return false;

    // Verify ShotEvent & WorldSync & Teleport propagation.
    host.BroadcastWorldState(now, {18, 45, 10, 1, 0x11223344u}, true);
    c1.SendShot({15.0f, 25.0f, 31.0f}, {50.0f, 60.0f, 31.0f}, 0x1B06D571u);
    host.SendTeleport({100.0f, 200.0f, 30.0f}, 1.57f);

    for (int step = 0; step < 10; ++step) {
        now += 40;
        host.Poll(now, stHost, 30);
        c1.Poll(now, st1, 30);
        c2.Poll(now, st2, 30);
        c3.Poll(now, st3, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    const auto ws = c2.ConsumeWorldState();
    if (!ws || ws->hour != 18 || ws->minute != 45 || ws->weatherHash != 0x11223344u) return false;
    const auto shots = c2.ConsumeShots();
    if (shots.empty() || shots[0].weaponHash != 0x1B06D571u) return false;
    const auto tp = c3.ConsumeTeleport();
    if (!tp || !nearf(tp->targetPos.x, 100.0f)) return false;

    // Disconnect Client 2 and verify slot frees up.
    c2.Stop();
    for (int step = 0; step < 5; ++step) {
        now += 40;
        host.Poll(now, stHost, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (host.ConnectedPlayerCount() != 3) return false;

    host.Stop();
    c1.Stop();
    c3.Stop();
    std::printf("  [PASS] Scenario 9: 4-player simultaneous sync, events & 5th-player rejection\n");
    return true;
}

bool test_lan_discovery() {
    coop_p2p::Session host, scanner;
    std::uint64_t now = 20000;
    if (!host.StartHost(0, "LanHostP1", now)) return false;
    const std::uint16_t port = host.BoundPort();
    if (port == 0) return false;

    scanner.StartLanScan(port, now);
    coop_p2p::PlayerState dummy{};
    for (int step = 0; step < 12; ++step) {
        now += 50;
        host.Poll(now, dummy, 30);
        scanner.PollLanScan(now);
        if (!scanner.DiscoveredHosts().empty()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    const auto hosts = scanner.DiscoveredHosts();
    scanner.StopLanScan();
    host.Stop();
    if (hosts.empty()) return false;
    return hosts[0].port == port && hosts[0].hostName == "LanHostP1" && hosts[0].playerCount == 1;
}

bool test_tailscale_ip_and_peer_discovery() {
    if (!coop_p2p::IsTailscaleIpv4("100.64.0.1")) return false;
    if (!coop_p2p::IsTailscaleIpv4("100.101.202.33")) return false;
    if (!coop_p2p::IsTailscaleIpv4("100.127.255.254")) return false;
    if (coop_p2p::IsTailscaleIpv4("100.63.255.254")) return false;
    if (coop_p2p::IsTailscaleIpv4("100.128.0.1")) return false;
    if (coop_p2p::IsTailscaleIpv4("192.168.1.10")) return false;
    if (coop_p2p::IsTailscaleIpv4("26.148.103.76")) return false;

    const char* sampleStatus =
        "100.100.10.1    my-pc           user@  windows -\n"
        "100.100.10.2    brothers-pc     user@  windows active; direct 1.2.3.4:41641\n"
        "100.100.10.3    friend-laptop   user@  windows idle; relay \"ord\"\n"
        "100.100.10.4    old-desktop     user@  windows offline\n";
    const auto peers = coop_p2p::ParseTailscaleStatusPeers(sampleStatus, "100.100.10.1");
    if (peers.size() != 2 || peers[0] != "100.100.10.2" || peers[1] != "100.100.10.3") {
        std::fprintf(stderr, "ParseTailscaleStatusPeers mismatch (got %zu peers)\n", peers.size());
        return false;
    }

    const std::string tsInvite = coop_p2p::FormatInvite("100.100.10.2", 7777, 0);
    std::string h;
    std::uint16_t p = 0;
    if (!coop_p2p::ParseInvite(tsInvite, h, p) || h != "100.100.10.2" || p != 7777) return false;
    std::printf("  [PASS] Tailscale 100.64.0.0/10 IP detection, peer parser & invite\n");
    return true;
}

bool test_ghost_player_mirror_loopback() {
    coop_p2p::Session host, ghost;
    std::uint64_t now = 70000;
    if (!host.StartHost(0, "HostP1", now)) return false;
    const std::uint16_t port = host.BoundPort();
    if (!ghost.StartClient("127.0.0.1", port, "GhostTest", now)) return false;

    coop_p2p::PlayerState p1{};
    p1.pos = {100.0f, 200.0f, 15.0f};
    p1.vel = {3.0f, 0.0f, 0.0f};
    p1.heading = 4.7124f;
    p1.moveBlend = 2.0f;
    p1.animState = coop_p2p::AnimState::Run;
    p1.flags = coop_p2p::PlayerFlags::kIsRunning;

    coop_p2p::AnimState prevGhostAnim = coop_p2p::AnimState::Idle;
    bool sawGhostRunTransition = false;

    for (int i = 0; i < 25; ++i) {
        now += 33;
        p1.pos.x += 3.0f * 0.033f;
        host.Poll(now, p1, 30);

        coop_p2p::PlayerState p1Net{};
        const bool hasNet = ghost.SampleRemotePeer(0, now, p1Net);
        coop_p2p::PlayerState gs = hasNet ? p1Net : p1;
        gs.pos.x += 2.2f;
        if (ghost.IsConnected() && gs.animState != prevGhostAnim) {
            coop_p2p::AnimTransitionEvent gev{};
            gev.fromState = prevGhostAnim;
            gev.toState = gs.animState;
            gev.animFlags = gs.flags;
            gev.heading = gs.heading;
            gev.moveBlend = gs.moveBlend;
            gev.pos = gs.pos;
            ghost.SendAnimTransition(now, gev);
            prevGhostAnim = gs.animState;
        }
        ghost.Poll(now, gs, 30);
        for (const auto& rx : host.ConsumeAnimTransitions()) {
            if (rx.slot == 1 && rx.toState == coop_p2p::AnimState::Run) sawGhostRunTransition = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }

    coop_p2p::PlayerState obsGhost{};
    if (!host.SampleRemotePeer(1, now, obsGhost)) return false;
    const float expectedX = p1.pos.x + 2.2f - 3.0f * 0.09f; // ~2x 45ms pipeline
    const float err = std::fabs(obsGhost.pos.x - expectedX);
    if (!sawGhostRunTransition || err > 0.6f) {
        std::fprintf(stderr, "Ghost mirror test failed: transition=%d err=%.3fm\n", sawGhostRunTransition ? 1 : 0, err);
        return false;
    }
    ghost.Stop();
    host.Stop();
    std::printf("  [PASS] Ghost Player real-UDP mirror positioning & animation sync (err=%.3fm)\n", err);
    return true;
}

bool test_host_invite_parse() {
    const std::string inv = coop_p2p::FormatInvite("192.168.1.42", 7788, 0x1234ABCDu);
    if (inv != "GTAVI-P2P://192.168.1.42:7788/ABCD") return false;

    std::string host;
    std::uint16_t port = 0;
    if (!coop_p2p::ParseInvite("Join me! " + inv + " \r\n", host, port)) return false;
    if (host != "192.168.1.42" || port != 7788) return false;

    if (!coop_p2p::ParseInvite("100.64.0.5:7777", host, port)) return false;
    if (host != "100.64.0.5" || port != 7777) return false;

    if (!coop_p2p::ParseInvite("10.0.0.12", host, port)) return false;
    if (host != "10.0.0.12" || port != coop_p2p::kDefaultPort) return false;

    if (coop_p2p::ParseInvite("not an invite @@@", host, port)) return false;
    return true;
}

bool test_dedicated_server_four_players() {
    constexpr std::uint16_t kTestPort = 17779;
    coop_p2p::ServerProcess server;
    std::string err;
    if (!server.Start(kTestPort, "DedHostP1", "Release", err)) {
        if (!server.Start(kTestPort, "DedHostP1", ".", err)) {
            std::fprintf(stderr, "ServerProcess::Start failed: %s\n", err.c_str());
            return false;
        }
    }

    std::uint64_t now = 50000;
    coop_p2p::Session host, c1, c2, c3, c4;
    if (!host.StartClient("127.0.0.1", kTestPort, "DedHostP1", now, /*asServerHost=*/true)) {
        server.Stop();
        return false;
    }
    if (!c1.StartClient("127.0.0.1", kTestPort, "PeerP2", now)) { server.Stop(); return false; }
    if (!c2.StartClient("127.0.0.1", kTestPort, "PeerP3", now)) { server.Stop(); return false; }
    if (!c3.StartClient("127.0.0.1", kTestPort, "PeerP4", now)) { server.Stop(); return false; }

    coop_p2p::PlayerState stHost{}, st1{}, st2{}, st3{};
    stHost.pos = {50.0f, 60.0f, 70.0f};
    stHost.heading = 2.5f;
    stHost.moveBlend = 2.5f;
    stHost.animState = coop_p2p::AnimState::Run;
    stHost.charHash = 0xD058819Fu;
    stHost.outfitHash = 0x33334444u;
    st1.pos = {55.0f, 65.0f, 70.0f};
    st1.heading = 0.5f;
    st1.moveBlend = 1.5f;
    st1.animState = coop_p2p::AnimState::Walk;
    st2.pos = {60.0f, 70.0f, 70.0f};
    st3.pos = {65.0f, 75.0f, 70.0f};

    for (int step = 0; step < 30; ++step) {
        now += 40;
        host.Poll(now, stHost, 30);
        c1.Poll(now, st1, 30);
        c2.Poll(now, st2, 30);
        c3.Poll(now, st3, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    const bool okConnect = host.IsHost() && host.IsConnected() && host.LocalSlot() == 0 &&
                           c1.IsConnected() && c2.IsConnected() && c3.IsConnected() &&
                           host.ConnectedPlayerCount() == 4;
    if (!okConnect) {
        std::fprintf(stderr, "Server connect mismatch: host=%d(slot=%u,n=%d) c1=%d c2=%d c3=%d\n",
                     host.IsConnected() ? 1 : 0, host.LocalSlot(), host.ConnectedPlayerCount(),
                     c1.IsConnected() ? 1 : 0, c2.IsConnected() ? 1 : 0, c3.IsConnected() ? 1 : 0);
        host.Stop(); server.Stop();
        return false;
    }

    // 5th client must be rejected cleanly.
    c4.StartClient("127.0.0.1", kTestPort, "ExtraP5", now);
    for (int step = 0; step < 10; ++step) {
        now += 40;
        host.Poll(now, stHost, 30);
        c4.Poll(now, st1, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (c4.IsConnected() || c4.IsActive()) {
        std::fprintf(stderr, "5th player was not rejected\n");
        host.Stop(); server.Stop();
        return false;
    }

    // Host WorldSync, Shot, AnimEvent, and Teleport must relay through p2p_server.exe.
    host.BroadcastWorldState(now, {20, 15, 30, 3, 0x55667788u}, true);
    c1.SendShot({55.0f, 65.0f, 71.0f}, {90.0f, 95.0f, 71.0f}, 0x1B06D571u);
    host.SendTeleport({200.0f, 300.0f, 40.0f}, 3.14f);
    coop_p2p::AnimTransitionEvent interactEv{};
    interactEv.fromState = coop_p2p::AnimState::Walk;
    interactEv.toState = coop_p2p::AnimState::Interact;
    interactEv.animFlags = coop_p2p::PlayerFlags::kIsInteracting;
    interactEv.interactionHash = 0x1234ABCDu;
    interactEv.pos = st1.pos;
    c1.SendAnimTransition(now, interactEv);

    for (int step = 0; step < 12; ++step) {
        now += 40;
        host.Poll(now, stHost, 30);
        c1.Poll(now, st1, 30);
        c2.Poll(now, st2, 30);
        c3.Poll(now, st3, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    const auto ws = c2.ConsumeWorldState();
    const auto shots = c3.ConsumeShots();
    const auto tp = c1.ConsumeTeleport();
    const auto animsHost = host.ConsumeAnimTransitions();
    const auto animsC2 = c2.ConsumeAnimTransitions();
    const bool okRelay = ws && ws->hour == 20 && ws->weatherHash == 0x55667788u &&
                         !shots.empty() && shots[0].weaponHash == 0x1B06D571u &&
                         tp && nearf(tp->targetPos.x, 200.0f) &&
                         animsHost.size() == 1 && animsHost[0].slot == 1 &&
                         animsHost[0].toState == coop_p2p::AnimState::Interact &&
                         animsHost[0].interactionHash == 0x1234ABCDu &&
                         animsC2.size() == 1 && animsC2[0].slot == 1;

    host.Stop(); // Sends ServerShutdown to p2p_server.exe
    c1.Stop();
    c2.Stop();
    c3.Stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    server.Stop();
    return okRelay;
}

// Scenarios 1, 3, 6, 8, 9, 10: Idle, simultaneous walking, start/stop, combat, NPC/story interactions,
// and deduplicated reliable AnimTransitionEvent delivery.
bool test_anim_transitions_and_interactions() {
    coop_p2p::Session host, guest;
    std::uint64_t now = 60000;
    if (!host.StartHost(0, "AnimHost", now)) return false;
    const std::uint16_t port = host.BoundPort();
    if (!guest.StartClient("127.0.0.1", port, "AnimGuest", now)) return false;

    coop_p2p::PlayerState stH{}, stG{};
    stH.animState = coop_p2p::AnimState::Idle;
    stG.animState = coop_p2p::AnimState::Idle;
    stH.pos = {10.0f, 10.0f, 10.0f};
    stG.pos = {14.0f, 10.0f, 10.0f};

    for (int i = 0; i < 15; ++i) {
        now += 33;
        host.Poll(now, stH, 30);
        guest.Poll(now, stG, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    if (!guest.IsConnected()) return false;

    // Both walking simultaneously + transition sequence: Idle -> Walk -> Crouch -> Combat -> Interact -> Idle.
    const std::vector<coop_p2p::AnimState> seq = {
        coop_p2p::AnimState::Walk,
        coop_p2p::AnimState::Crouch,
        coop_p2p::AnimState::Combat,
        coop_p2p::AnimState::Interact,
        coop_p2p::AnimState::Idle
    };
    std::vector<coop_p2p::AnimState> observedByHost;
    coop_p2p::AnimState prev = coop_p2p::AnimState::Idle;
    for (const auto target : seq) {
        coop_p2p::AnimTransitionEvent ev{};
        ev.fromState = prev;
        ev.toState = target;
        ev.interactionHash = (target == coop_p2p::AnimState::Interact) ? 0xBEEF0001u : 0u;
        ev.pos = stG.pos;
        guest.SendAnimTransition(now, ev);
        prev = target;
        stG.animState = target;
        stH.animState = coop_p2p::AnimState::Walk;
        stH.pos.x += 0.2f;
        stG.pos.y += 0.2f;

        for (int i = 0; i < 5; ++i) {
            now += 35;
            host.Poll(now, stH, 30);
            guest.Poll(now, stG, 30);
            for (const auto& rx : host.ConsumeAnimTransitions()) {
                observedByHost.push_back(rx.toState);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    }

    // Verify all 5 transitions arrived exactly once (redundant retransmits deduplicated!).
    if (observedByHost != seq) {
        std::fprintf(stderr, "AnimTransitionEvent sequence mismatch: got %zu events (expected %zu)\n",
                     observedByHost.size(), seq.size());
        return false;
    }
    if (host.AnimDiagnostics()[1].transitionCount != seq.size()) return false;

    guest.Stop();
    host.Stop();
    std::printf("  [PASS] Scenarios 1,3,6,8,9,10: Reliable AnimTransitions & Interactions (%zu/5 deduplicated)\n",
                observedByHost.size());
    return true;
}

bool test_outfit_sync_wire_and_session() {
    // 1. Wire roundtrip of 12-byte piece keys (simulating 38 worn clothing/hair pieces)
    coop_p2p::OutfitSyncState tx{};
    tx.slot = 0;
    tx.outfitSeq = 7;
    tx.modelHash = 0x12345678u;
    for (int i = 0; i < 38; ++i) {
        coop_p2p::OutfitPieceWire pw{};
        pw.item = 0xA0000001u + static_cast<std::uint32_t>(i);
        pw.category = 0xC0000001u + static_cast<std::uint32_t>(i % 12);
        std::memcpy(pw.key.data(), &pw.item, 4);
        pw.key[8] = 0x11;
        pw.key[9] = 0x00;
        pw.key[10] = 0x0F;
        pw.key[11] = 0xFF;
        tx.pieces.push_back(pw);
    }
    const auto wire = coop_p2p::EncodeOutfitSync(0xCAFEBABEu, tx);
    coop_p2p::OutfitSyncState rx{};
    std::uint32_t sid = 0;
    if (!coop_p2p::DecodeOutfitSync(wire.data(), wire.size(), sid, rx)) return false;
    if (sid != 0xCAFEBABEu || rx.slot != 0 || rx.outfitSeq != 7 || rx.modelHash != tx.modelHash) return false;
    if (rx.pieces.size() != 38 || rx.pieces[0].item != tx.pieces[0].item || rx.pieces[37].key != tx.pieces[37].key) {
        return false;
    }

    // 2. Live 2-player session relay + deduplication
    coop_p2p::Session host, guest;
    std::uint64_t now = 60000;
    if (!host.StartHost(0, "HostOutfit", now)) return false;
    const std::uint16_t port = host.BoundPort();
    if (!guest.StartClient("127.0.0.1", port, "GuestOutfit", now)) return false;

    coop_p2p::PlayerState stH{}, stG{};
    for (int i = 0; i < 60 && !guest.IsConnected(); ++i) {
        now += 25;
        host.Poll(now, stH, 30);
        guest.Poll(now, stG, 30);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    if (!guest.IsConnected()) return false;

    host.SendOutfitSync(now, tx);
    int receivedCount = 0;
    std::size_t receivedPieces = 0;
    for (int i = 0; i < 20; ++i) {
        now += 35;
        host.Poll(now, stH, 30);
        guest.Poll(now, stG, 30);
        for (const auto& os : guest.ConsumeOutfitSyncs()) {
            ++receivedCount;
            receivedPieces = os.pieces.size();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    guest.Stop();
    host.Stop();

    if (receivedCount != 1 || receivedPieces != 38) {
        std::fprintf(stderr, "OutfitSync delivery mismatch: count=%d pieces=%zu\n", receivedCount, receivedPieces);
        return false;
    }
    std::printf("  [PASS] OutfitSync wire roundtrip & 2-player reliable relay (38 pieces, deduplicated)\n");
    return true;
}

} // namespace

int main() {
    if (!test_wire_encoding_and_validation()) {
        std::fprintf(stderr, "FAIL: test_wire_encoding_and_validation\n");
        return 1;
    }
    if (!test_rotation_and_interpolator()) {
        std::fprintf(stderr, "FAIL: test_rotation_and_interpolator\n");
        return 1;
    }
    if (!test_two_player_positioning_and_animations()) {
        std::fprintf(stderr, "FAIL: test_two_player_positioning_and_animations\n");
        return 1;
    }
    if (!test_anim_transitions_and_interactions()) {
        std::fprintf(stderr, "FAIL: test_anim_transitions_and_interactions\n");
        return 1;
    }
    if (!test_latency_and_packet_loss()) {
        std::fprintf(stderr, "FAIL: test_latency_and_packet_loss\n");
        return 1;
    }
    if (!test_four_player_loopback_session()) {
        std::fprintf(stderr, "FAIL: test_four_player_loopback_session\n");
        return 1;
    }
    if (!test_lan_discovery()) {
        std::fprintf(stderr, "FAIL: test_lan_discovery\n");
        return 1;
    }
    if (!test_tailscale_ip_and_peer_discovery()) {
        std::fprintf(stderr, "FAIL: test_tailscale_ip_and_peer_discovery\n");
        return 1;
    }
    if (!test_ghost_player_mirror_loopback()) {
        std::fprintf(stderr, "FAIL: test_ghost_player_mirror_loopback\n");
        return 1;
    }
    if (!test_host_invite_parse()) {
        std::fprintf(stderr, "FAIL: test_host_invite_parse\n");
        return 1;
    }
    if (!test_dedicated_server_four_players()) {
        std::fprintf(stderr, "FAIL: test_dedicated_server_four_players\n");
        return 1;
    }
    if (!test_outfit_sync_wire_and_session()) {
        std::fprintf(stderr, "FAIL: test_outfit_sync_wire_and_session\n");
        return 1;
    }
    std::printf("p2p_regression: ALL TESTS PASSED\n");
    return 0;
}
