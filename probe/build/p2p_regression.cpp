#include "../coop_p2p.h"

#include <cmath>
#include <cstdio>
#include <thread>
#include <chrono>

namespace {

bool nearf(float a, float b, float eps = 0.05f) {
    return std::fabs(a - b) <= eps;
}

bool test_wire_encoding() {
    coop_p2p::PlayerState in{};
    in.slot = 2;
    in.sequence = 42;
    in.flags = coop_p2p::PlayerFlags::kInVehicle | coop_p2p::PlayerFlags::kIsDriver | coop_p2p::PlayerFlags::kIsAiming;
    in.pos = {100.5f, -250.25f, 18.75f};
    in.vel = {12.0f, -4.5f, 0.25f};
    in.heading = 275.5f;
    in.moveBlend = 2.25f;
    in.aimTarget = {140.0f, -200.0f, 19.5f};
    in.weaponHash = 0x1B06D571u;
    in.ammo = 64;
    in.health = 185;
    in.maxHealth = 200;
    in.modelHash = 0xDEADBEEFu;
    in.charHash = 0x11223344u;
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
    if (sid != 0x12345678u || out.slot != 2 || out.sequence != 42 || out.flags != in.flags) return false;
    if (!nearf(out.pos.x, in.pos.x) || !nearf(out.heading, in.heading) || !nearf(out.moveBlend, in.moveBlend) ||
        out.charHash != in.charHash || out.outfitHash != in.outfitHash ||
        out.vehSeat != -1 || out.vehModel != in.vehModel) return false;

    // Truncated packet must fail cleanly.
    if (coop_p2p::DecodePlayerState(bytes.data(), bytes.size() - 5, sid, out)) return false;

    coop_p2p::WorldState ws{14, 35, 22, 3, 0xABCD1234u};
    const auto wbytes = coop_p2p::EncodeWorldState(0x12345678u, ws);
    coop_p2p::WorldState wsOut{};
    if (!coop_p2p::DecodeWorldState(wbytes.data(), wbytes.size(), sid, wsOut)) return false;
    if (wsOut.hour != 14 || wsOut.minute != 35 || wsOut.second != 22 || wsOut.flags != 3 || wsOut.weatherHash != ws.weatherHash) return false;

    return true;
}

bool test_interpolator() {
    coop_p2p::PeerInterpolator interp;
    coop_p2p::PlayerState s1{};
    s1.sequence = 1;
    s1.pos = {0.0f, 0.0f, 0.0f};
    s1.vel = {10.0f, 0.0f, 0.0f};
    s1.heading = 350.0f;

    coop_p2p::PlayerState s2{};
    s2.sequence = 2;
    s2.pos = {10.0f, 0.0f, 0.0f};
    s2.vel = {10.0f, 0.0f, 0.0f};
    s2.heading = 10.0f;

    interp.PushSnapshot(s1, 1000);
    interp.PushSnapshot(s2, 1100);

    coop_p2p::PlayerState mid{};
    if (!interp.Sample(1150, mid)) return false; // 50% of 100ms span
    if (!nearf(mid.pos.x, 5.0f)) return false;
    // Shortest-path angle between 350 and 10 is 0 (or 360).
    if (!(nearf(mid.heading, 0.0f, 1.0f) || nearf(mid.heading, 360.0f, 1.0f))) return false;

    // Teleport (>15m) should snap immediately.
    coop_p2p::PlayerState s3{};
    s3.sequence = 3;
    s3.pos = {500.0f, 500.0f, 10.0f};
    s3.heading = 90.0f;
    interp.PushSnapshot(s3, 1200);
    coop_p2p::PlayerState snapped{};
    if (!interp.Sample(1200, snapped)) return false;
    if (!nearf(snapped.pos.x, 500.0f) || !nearf(snapped.pos.y, 500.0f)) return false;
    return true;
}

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

    // Verify P2P state relay: Client 1 receives Host (slot 0) and Client 2 & 3 states.
    coop_p2p::PlayerState sampledHost{};
    if (!c1.SampleRemotePeer(0, now, sampledHost)) return false;
    if (!nearf(sampledHost.pos.x, 10.0f, 1.0f)) return false;

    // Verify ShotEvent & WorldSync & Teleport propagation.
    host.BroadcastWorldState(now, {18, 45, 10, 1, 0x11223344u}, true);
    c1.SendShot({15.0f, 25.0f, 31.0f}, {50.0f, 60.0f, 31.0f}, 0x1B06D571u);
    host.SendTeleport({100.0f, 200.0f, 30.0f}, 90.0f);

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
    stHost.moveBlend = 2.5f;
    stHost.charHash = 0x11112222u;
    stHost.outfitHash = 0x33334444u;
    st1.pos = {55.0f, 65.0f, 70.0f};
    st1.moveBlend = 1.5f;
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

    // Host WorldSync, Shot, and Teleport must relay through p2p_server.exe.
    host.BroadcastWorldState(now, {20, 15, 30, 3, 0x55667788u}, true);
    c1.SendShot({55.0f, 65.0f, 71.0f}, {90.0f, 95.0f, 71.0f}, 0x1B06D571u);
    host.SendTeleport({200.0f, 300.0f, 40.0f}, 180.0f);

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
    const bool okRelay = ws && ws->hour == 20 && ws->weatherHash == 0x55667788u &&
                         !shots.empty() && shots[0].weaponHash == 0x1B06D571u &&
                         tp && nearf(tp->targetPos.x, 200.0f);

    host.Stop(); // Sends ServerShutdown to p2p_server.exe
    c1.Stop();
    c2.Stop();
    c3.Stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    server.Stop();
    return okRelay;
}

} // namespace

int main() {
    if (!test_wire_encoding()) {
        std::fprintf(stderr, "FAIL: test_wire_encoding\n");
        return 1;
    }
    if (!test_interpolator()) {
        std::fprintf(stderr, "FAIL: test_interpolator\n");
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
    if (!test_host_invite_parse()) {
        std::fprintf(stderr, "FAIL: test_host_invite_parse\n");
        return 1;
    }
    if (!test_dedicated_server_four_players()) {
        std::fprintf(stderr, "FAIL: test_dedicated_server_four_players\n");
        return 1;
    }
    std::printf("p2p_regression: ALL TESTS PASSED\n");
    return 0;
}
