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
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::size_t kHeaderSize = 12;

std::uint64_t now_ms() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::FILE* g_logFile = nullptr;

void log_line(const std::string& msg) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char line[512];
    std::snprintf(line, sizeof(line), "[%02u:%02u:%02u.%03u] %s\n",
                  st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg.c_str());
    std::fputs(line, stdout);
    std::fflush(stdout);
    if (g_logFile) {
        std::fputs(line, g_logFile);
        std::fflush(g_logFile);
    }
}

void disable_udp_connreset(SOCKET s) {
    BOOL newBehavior = FALSE;
    DWORD bytesReturned = 0;
    WSAIoctl(s, SIO_UDP_CONNRESET, &newBehavior, sizeof(newBehavior),
             nullptr, 0, &bytesReturned, nullptr, nullptr);
}

bool same_endpoint(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_family == b.sin_family &&
           a.sin_port == b.sin_port &&
           a.sin_addr.s_addr == b.sin_addr.s_addr;
}

bool is_loopback(const sockaddr_in& a) {
    return ntohl(a.sin_addr.s_addr) == INADDR_LOOPBACK;
}

std::string endpoint_str(const sockaddr_in& a) {
    char ipBuf[INET_ADDRSTRLEN]{};
    if (!inet_ntop(AF_INET, &a.sin_addr, ipBuf, sizeof(ipBuf))) return "unknown";
    return std::string(ipBuf) + ":" + std::to_string(ntohs(a.sin_port));
}

std::string sanitize_name(std::string_view raw) {
    std::string out;
    out.reserve(coop_p2p::kMaxNameLen);
    for (char c : raw) {
        if (out.size() >= coop_p2p::kMaxNameLen) break;
        if (c >= 32 && c <= 126) out.push_back(c);
    }
    return out.empty() ? std::string("Player") : out;
}

std::uint32_t generate_session_id() {
    std::random_device rd;
    std::uint32_t id = rd();
    return id ? id : 0x53455256u;
}

struct BufWriter {
    std::vector<std::uint8_t> buf;
    void u8(std::uint8_t v) { buf.push_back(v); }
    void u16(std::uint16_t v) {
        buf.push_back(static_cast<std::uint8_t>(v & 0xFF));
        buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    void u32(std::uint32_t v) {
        buf.push_back(static_cast<std::uint8_t>(v & 0xFF));
        buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
        buf.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
        buf.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
    }
    void u64(std::uint64_t v) {
        u32(static_cast<std::uint32_t>(v & 0xFFFFFFFFull));
        u32(static_cast<std::uint32_t>((v >> 32) & 0xFFFFFFFFull));
    }
    void str24(std::string_view s) {
        const std::size_t n = std::min(s.size(), coop_p2p::kMaxNameLen);
        u8(static_cast<std::uint8_t>(n));
        for (std::size_t i = 0; i < n; ++i) u8(static_cast<std::uint8_t>(s[i]));
        for (std::size_t i = n; i < coop_p2p::kMaxNameLen; ++i) u8(0);
    }
    void header(coop_p2p::PacketType type, std::uint32_t sessionId) {
        u32(coop_p2p::kProtocolMagic);
        u16(coop_p2p::kProtocolVersion);
        u8(static_cast<std::uint8_t>(type));
        u8(0);
        u32(sessionId);
    }
};

struct BufReader {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t pos = 0;
    bool ok(std::size_t n) const { return pos + n <= size; }
    bool u8(std::uint8_t& out) {
        if (!ok(1)) return false;
        out = data[pos++];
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
    bool u64(std::uint64_t& out) {
        std::uint32_t lo = 0, hi = 0;
        if (!u32(lo) || !u32(hi)) return false;
        out = static_cast<std::uint64_t>(lo) | (static_cast<std::uint64_t>(hi) << 32);
        return true;
    }
    bool str24(std::string& out) {
        std::uint8_t n = 0;
        if (!u8(n) || !ok(coop_p2p::kMaxNameLen)) return false;
        out.assign(reinterpret_cast<const char*>(data + pos), std::min<std::size_t>(n, coop_p2p::kMaxNameLen));
        pos += coop_p2p::kMaxNameLen;
        return true;
    }
    bool header(coop_p2p::PacketType& type, std::uint32_t& sessionId) {
        std::uint32_t magic = 0;
        std::uint16_t version = 0;
        std::uint8_t rawType = 0, reserved = 0;
        if (!u32(magic) || !u16(version) || !u8(rawType) || !u8(reserved) || !u32(sessionId)) return false;
        if (magic != coop_p2p::kProtocolMagic || version != coop_p2p::kProtocolVersion) return false;
        type = static_cast<coop_p2p::PacketType>(rawType);
        return true;
    }
};

struct PeerSlot {
    bool connected = false;
    sockaddr_in addr{};
    std::string name;
    std::uint16_t pingMs = 0;
    std::uint64_t lastSeenMs = 0;
    std::uint32_t lastEventSeq = 0;
    std::uint32_t lastAnimSeq = 0;
    std::uint32_t lastOutfitSeq = 0;
    std::vector<std::uint8_t> lastOutfitPacket;
};

class RelayServer {
public:
    bool Start(std::uint16_t port, std::string_view serverName) {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            log_line("ERROR: WSAStartup failed");
            return false;
        }
        wsaStarted_ = true;

        sock_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock_ == INVALID_SOCKET) {
            log_line("ERROR: socket() failed WSA " + std::to_string(WSAGetLastError()));
            return false;
        }
        u_long nonBlocking = 1;
        ioctlsocket(sock_, FIONBIO, &nonBlocking);
        disable_udp_connreset(sock_);
        int exclusive = 1;
        setsockopt(sock_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));

        sockaddr_in bindAddr{};
        bindAddr.sin_family = AF_INET;
        bindAddr.sin_addr.s_addr = INADDR_ANY;
        bindAddr.sin_port = htons(port);
        if (bind(sock_, reinterpret_cast<const sockaddr*>(&bindAddr), sizeof(bindAddr)) == SOCKET_ERROR) {
            const int err = WSAGetLastError();
            log_line("ERROR: bind(0.0.0.0:" + std::to_string(port) + ") failed WSA " + std::to_string(err));
            return false;
        }
        sockaddr_in actual{};
        int actualLen = sizeof(actual);
        if (getsockname(sock_, reinterpret_cast<sockaddr*>(&actual), &actualLen) == 0) {
            port_ = ntohs(actual.sin_port);
        } else {
            port_ = port;
        }
        serverName_ = sanitize_name(serverName);
        sessionId_ = generate_session_id();
        log_line("SERVER STARTED on UDP 0.0.0.0:" + std::to_string(port_) +
                 " name='" + serverName_ + "' session=" + std::to_string(sessionId_));
        return true;
    }

    int Run() {
        std::uint64_t lastRosterMs = 0;
        std::uint8_t buf[2048];

        while (running_) {
            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(sock_, &readSet);
            timeval tv{0, 10000}; // 10 ms select timeout
            select(0, &readSet, nullptr, nullptr, &tv);

            const std::uint64_t now = now_ms();
            for (int i = 0; i < 128; ++i) {
                sockaddr_in from{};
                int fromLen = sizeof(from);
                const int n = recvfrom(sock_, reinterpret_cast<char*>(buf), sizeof(buf), 0,
                                       reinterpret_cast<sockaddr*>(&from), &fromLen);
                if (n <= 0) break;
                HandlePacket(buf, static_cast<std::size_t>(n), from, now);
                if (!running_) break;
            }
            if (!running_) break;

            bool rosterChanged = false;
            for (int i = 0; i < coop_p2p::kMaxPlayers; ++i) {
                if (peers_[i].connected && now > peers_[i].lastSeenMs &&
                    now - peers_[i].lastSeenMs >= coop_p2p::kPeerTimeoutMs) {
                    log_line("TIMEOUT: P" + std::to_string(i + 1) + " '" + peers_[i].name +
                             "' (" + endpoint_str(peers_[i].addr) + ")");
                    peers_[i] = {};
                    rosterChanged = true;
                }
            }
            if (rosterChanged || now - lastRosterMs >= coop_p2p::kHeartbeatIntervalMs) {
                lastRosterMs = now;
                BroadcastRoster();
            }
        }
        log_line("SERVER STOPPED cleanly.");
        return 0;
    }

    ~RelayServer() {
        if (sock_ != INVALID_SOCKET) closesocket(sock_);
        if (wsaStarted_) WSACleanup();
    }

private:
    bool wsaStarted_ = false;
    bool running_ = true;
    SOCKET sock_ = INVALID_SOCKET;
    std::uint16_t port_ = 0;
    std::uint32_t sessionId_ = 0;
    std::string serverName_ = "Host";
    std::array<PeerSlot, coop_p2p::kMaxPlayers> peers_{};

    int ConnectedCount() const {
        int c = 0;
        for (const auto& p : peers_) {
            if (p.connected) ++c;
        }
        return c;
    }

    void SendTo(const sockaddr_in& to, const std::uint8_t* data, std::size_t len) {
        sendto(sock_, reinterpret_cast<const char*>(data), static_cast<int>(len), 0,
               reinterpret_cast<const sockaddr*>(&to), sizeof(to));
    }

    void Relay(const std::uint8_t* data, std::size_t len, int excludeSlot) {
        for (int i = 0; i < coop_p2p::kMaxPlayers; ++i) {
            if (i == excludeSlot || !peers_[i].connected) continue;
            SendTo(peers_[i].addr, data, len);
        }
    }

    void BroadcastRoster() {
        BufWriter w;
        w.header(coop_p2p::PacketType::RosterUpdate, sessionId_);
        for (int i = 0; i < coop_p2p::kMaxPlayers; ++i) {
            w.u8(peers_[i].connected ? 1 : 0);
            w.u16(peers_[i].pingMs);
            w.str24(peers_[i].name);
        }
        Relay(w.buf.data(), w.buf.size(), -1);
    }

    void HandlePacket(const std::uint8_t* data, std::size_t len, const sockaddr_in& from, std::uint64_t now) {
        if (len < kHeaderSize) return;
        BufReader r{data, len, 0};
        coop_p2p::PacketType type{};
        std::uint32_t pktSession = 0;
        if (!r.header(type, pktSession)) return;

        if (type == coop_p2p::PacketType::DiscoverReq) {
            BufWriter resp;
            resp.header(coop_p2p::PacketType::DiscoverResp, sessionId_);
            resp.u16(port_);
            resp.u8(static_cast<std::uint8_t>(ConnectedCount()));
            resp.u8(static_cast<std::uint8_t>(coop_p2p::kMaxPlayers));
            resp.str24(peers_[0].connected ? peers_[0].name : serverName_);
            SendTo(from, resp.buf.data(), resp.buf.size());
            log_line("DISCOVER from " + endpoint_str(from));
            return;
        }

        if (type == coop_p2p::PacketType::JoinRequest) {
            std::string name;
            if (!r.str24(name)) return;
            name = sanitize_name(name);
            std::uint8_t wantHost = 0;
            r.u8(wantHost); // Optional flag; 1 = local Host game claiming Slot 0.

            // Re-transmission from an already-connected endpoint?
            int slot = -1;
            for (int i = 0; i < coop_p2p::kMaxPlayers; ++i) {
                if (peers_[i].connected && same_endpoint(peers_[i].addr, from)) {
                    slot = i;
                    break;
                }
            }
            if (slot < 0) {
                if (wantHost == 1 && is_loopback(from) && !peers_[0].connected) {
                    slot = 0;
                } else {
                    for (int i = 1; i < coop_p2p::kMaxPlayers; ++i) {
                        if (!peers_[i].connected) {
                            slot = i;
                            break;
                        }
                    }
                    // If running standalone without a separate host, allow loopback client to claim slot 0.
                    if (slot < 0 && !peers_[0].connected && is_loopback(from)) {
                        slot = 0;
                    }
                }
            }
            if (slot < 0) {
                BufWriter rej;
                rej.header(coop_p2p::PacketType::JoinReject, sessionId_);
                rej.u8(1);
                SendTo(from, rej.buf.data(), rej.buf.size());
                log_line("REJECT (full) '" + name + "' from " + endpoint_str(from));
                return;
            }

            const bool isNew = !peers_[slot].connected;
            peers_[slot].connected = true;
            peers_[slot].addr = from;
            peers_[slot].name = name;
            peers_[slot].lastSeenMs = now;
            if (slot == 0) serverName_ = name;

            BufWriter acc;
            acc.header(coop_p2p::PacketType::JoinAccept, sessionId_);
            acc.u8(static_cast<std::uint8_t>(slot));
            SendTo(from, acc.buf.data(), acc.buf.size());
            BroadcastRoster();
            if (isNew) {
                log_line("JOIN: P" + std::to_string(slot + 1) + " '" + name + "' from " + endpoint_str(from) +
                         " (" + std::to_string(ConnectedCount()) + "/4)");
                // Immediately forward every other connected player's latest outfit to the newcomer.
                for (int i = 0; i < coop_p2p::kMaxPlayers; ++i) {
                    if (i != slot && peers_[i].connected && !peers_[i].lastOutfitPacket.empty()) {
                        SendTo(from, peers_[i].lastOutfitPacket.data(), peers_[i].lastOutfitPacket.size());
                    }
                }
            }
            return;
        }

        if (type == coop_p2p::PacketType::ServerShutdown) {
            if (is_loopback(from) && (pktSession == sessionId_ || pktSession == 0)) {
                log_line("SHUTDOWN requested by local host " + endpoint_str(from));
                running_ = false;
            }
            return;
        }

        if (pktSession != sessionId_) return;

        int senderSlot = -1;
        for (int i = 0; i < coop_p2p::kMaxPlayers; ++i) {
            if (peers_[i].connected && same_endpoint(peers_[i].addr, from)) {
                senderSlot = i;
                break;
            }
        }
        // Auto-recover local host slot 0 after a long pause/loading screen timeout.
        if (senderSlot < 0 && is_loopback(from) && !peers_[0].connected) {
            peers_[0].connected = true;
            peers_[0].addr = from;
            peers_[0].name = serverName_;
            peers_[0].lastSeenMs = now;
            senderSlot = 0;
            BroadcastRoster();
            log_line("RECOVERED: P1 '" + serverName_ + "' from " + endpoint_str(from));
        }
        if (senderSlot < 0) return;
        peers_[senderSlot].lastSeenMs = now;

        switch (type) {
            case coop_p2p::PacketType::Disconnect:
                log_line("DISCONNECT: P" + std::to_string(senderSlot + 1) + " '" + peers_[senderSlot].name + "'");
                peers_[senderSlot] = {};
                BroadcastRoster();
                break;
            case coop_p2p::PacketType::PlayerState:
                Relay(data, len, senderSlot);
                break;
            case coop_p2p::PacketType::WorldSync:
                if (senderSlot == 0) Relay(data, len, 0);
                break;
            case coop_p2p::PacketType::AnimEvent: {
                coop_p2p::AnimTransitionEvent ev{};
                std::uint32_t sid = 0;
                if (coop_p2p::DecodeAnimTransitionEvent(data, len, sid, ev) && ev.slot == senderSlot) {
                    if (ev.eventSeq > peers_[senderSlot].lastAnimSeq) {
                        peers_[senderSlot].lastAnimSeq = ev.eventSeq;
                        Relay(data, len, senderSlot);
                    }
                }
                break;
            }
            case coop_p2p::PacketType::OutfitSync: {
                coop_p2p::OutfitSyncState st{};
                std::uint32_t sid = 0;
                if (coop_p2p::DecodeOutfitSync(data, len, sid, st) && st.slot == senderSlot) {
                    if (st.outfitSeq > peers_[senderSlot].lastOutfitSeq) {
                        peers_[senderSlot].lastOutfitSeq = st.outfitSeq;
                        peers_[senderSlot].lastOutfitPacket.assign(data, data + len);
                        Relay(data, len, senderSlot);
                    }
                }
                break;
            }
            case coop_p2p::PacketType::ShotEvent: {
                coop_p2p::ShotEvent ev{};
                std::uint32_t sid = 0;
                if (coop_p2p::DecodeShotEvent(data, len, sid, ev) && ev.shooterSlot == senderSlot) {
                    if (ev.eventSeq > peers_[senderSlot].lastEventSeq) {
                        peers_[senderSlot].lastEventSeq = ev.eventSeq;
                        Relay(data, len, senderSlot);
                    }
                }
                break;
            }
            case coop_p2p::PacketType::Teleport: {
                coop_p2p::TeleportEvent ev{};
                std::uint32_t sid = 0;
                if (coop_p2p::DecodeTeleportEvent(data, len, sid, ev) && ev.initiatorSlot == senderSlot) {
                    if (ev.eventSeq > peers_[senderSlot].lastEventSeq) {
                        peers_[senderSlot].lastEventSeq = ev.eventSeq;
                        Relay(data, len, senderSlot);
                    }
                }
                break;
            }
            case coop_p2p::PacketType::Damage: {
                std::uint8_t attacker = 0, victim = 0;
                if (r.u8(attacker) && r.u8(victim) && attacker == senderSlot &&
                    victim < coop_p2p::kMaxPlayers && peers_[victim].connected) {
                    SendTo(peers_[victim].addr, data, len);
                }
                break;
            }
            case coop_p2p::PacketType::Ping: {
                std::uint64_t sentMs = 0;
                if (r.u64(sentMs)) {
                    BufWriter pong;
                    pong.header(coop_p2p::PacketType::Pong, sessionId_);
                    pong.u64(sentMs);
                    SendTo(from, pong.buf.data(), pong.buf.size());
                }
                break;
            }
            case coop_p2p::PacketType::Pong: {
                std::uint64_t sentMs = 0;
                if (r.u64(sentMs) && now >= sentMs) {
                    peers_[senderSlot].pingMs = static_cast<std::uint16_t>(std::min<std::uint64_t>(now - sentMs, 65535));
                }
                break;
            }
            default:
                break;
        }
    }
};

} // namespace

int main(int argc, char** argv) {
    std::uint16_t port = coop_p2p::kDefaultPort;
    std::string name = "Host";
    std::string logPath;

    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg == "--port" && i + 1 < argc) {
            const long p = std::strtol(argv[++i], nullptr, 10);
            if (p >= 1 && p <= 65535) port = static_cast<std::uint16_t>(p);
        } else if (arg == "--name" && i + 1 < argc) {
            name = argv[++i];
        } else if (arg == "--log" && i + 1 < argc) {
            logPath = argv[++i];
        }
    }

    if (!logPath.empty()) {
        g_logFile = std::fopen(logPath.c_str(), "wb");
    }

    RelayServer server;
    if (!server.Start(port, name)) {
        if (g_logFile) std::fclose(g_logFile);
        return 1;
    }
    const int rc = server.Run();
    if (g_logFile) std::fclose(g_logFile);
    return rc;
}
