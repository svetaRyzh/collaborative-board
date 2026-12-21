#pragma once
#include "udp_io.hpp"
#include "../protocol/secure_channel.hpp"
#include <chrono>
#include <iostream>
#include <map>

namespace transport {
inline constexpr unsigned short securePort = 9000;

inline bool SamePeer(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

class ClientTransport {
    std::unique_ptr<security::Session> session_;
    sockaddr_in server_{};
public:
    void Handshake(SOCKET socket, const sockaddr_in& server) {
        server_ = server;
        const auto key = security::GenerateKey();
        const auto hello = security::KeyExchange(security::PublicKey(key), security::request);
        for (int i = 0; i < 3; ++i) {
            security::Require(transport::SendTo(socket, hello, server) != SOCKET_ERROR, "KEY_EXCHANGE send failed");
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
            while (std::chrono::steady_clock::now() < deadline) {
                const auto remaining = std::chrono::duration_cast<std::chrono::microseconds>(
                    deadline - std::chrono::steady_clock::now()).count();
                if (remaining <= 0) break;
                timeval timeout{static_cast<long>(remaining / 1000000), static_cast<long>(remaining % 1000000)};
                fd_set readable;
                FD_ZERO(&readable);
                FD_SET(socket, &readable);
                const int ready = select(0, &readable, nullptr, nullptr, &timeout);
                security::Require(ready != SOCKET_ERROR, "KEY_EXCHANGE select failed");
                if (!ready) break;
                security::Bytes reply(1024);
                sockaddr_in sender{};
                const auto count = transport::ReceiveFrom(socket, reply, sender);
                if (count == SOCKET_ERROR || !SamePeer(sender, server)) continue;
                reply.resize(count);
                const auto peer = security::ParseKeyExchange(reply, security::response);
                if (!peer) continue;
                session_ = std::make_unique<security::Session>(security::DeriveKeys(key, *peer, true), true);
                std::cout << "KEY_EXCHANGE OK: X25519 / HKDF-SHA256 / AES-256-GCM" << std::endl;
                return;
            }
        }
        throw std::runtime_error("KEY_EXCHANGE timeout");
    }

    int SendTo(SOCKET socket, const security::Bytes& plain, const sockaddr_in& recipient) {
        if (!session_) return transport::SendTo(socket, plain, recipient);
        return transport::SendTo(socket, session_->Seal(plain), recipient);
    }

    int ReceiveFrom(SOCKET socket, security::Bytes& buffer, sockaddr_in& sender) {
        const auto count = transport::ReceiveFrom(socket, buffer, sender);
        if (count == SOCKET_ERROR || !session_) return count;
        if (!SamePeer(sender, server_)) {
            WSASetLastError(WSAEWOULDBLOCK);
            return SOCKET_ERROR;
        }
        buffer.resize(count);
        security::Bytes plain;
        if (session_->Open(buffer, plain) != security::OpenResult::Ok) {
            WSASetLastError(WSAEWOULDBLOCK);
            return SOCKET_ERROR;
        }
        buffer = std::move(plain);
        return static_cast<int>(buffer.size());
    }

    void Tamper(SOCKET socket, const sockaddr_in& server, const security::Bytes& plain) {
        security::Require(session_ != nullptr, "Tamper test requires an encrypted session");
        auto corrupted = session_->Seal(plain);
        corrupted[security::headerSize + 12] ^= 1; // Flip one ciphertext bit, not the GCM tag.
        security::Require(transport::SendTo(socket, corrupted, server) != SOCKET_ERROR,
                          "Tamper test send failed");
        std::cout << "TEST: sent ENCRYPTED with one modified ciphertext bit" << std::endl;
    }
};

class ServerSessions {
    using Endpoint = std::pair<unsigned long, unsigned short>;
    using Clock = std::chrono::steady_clock;
    struct Entry {
        security::Key peer{}, own{};
        std::unique_ptr<security::Session> session;
        std::uint64_t id;
        Clock::time_point last;
    };
    std::map<Endpoint, Entry> entries_;
    std::uint64_t nextId_ = 0;

    static Endpoint Id(const sockaddr_in& peer) {
        return {peer.sin_addr.s_addr, peer.sin_port};
    }

public:
    // Handshake packets are separate from application data and never reach its parser.
    bool Receive(SOCKET socket, const sockaddr_in& sender, security::Bytes& packet,
                 std::uint64_t& sessionId) {
        const auto endpoint = Id(sender);
        const auto now = Clock::now();
        for (auto it = entries_.begin(); it != entries_.end();) {
            if (now - it->second.last > std::chrono::minutes(5)) it = entries_.erase(it);
            else ++it;
        }
        auto it = entries_.find(endpoint);
        if (const auto peer = security::ParseKeyExchange(packet, security::request)) {
            try {
                if (it == entries_.end() || it->second.peer != *peer) {
                    if (it == entries_.end() && entries_.size() >= 128) {
                        std::cerr << "Session limit reached" << std::endl;
                        return false;
                    }
                    const auto own = security::GenerateKey();
                    Entry entry{*peer, security::PublicKey(own),
                        std::make_unique<security::Session>(security::DeriveKeys(own, *peer, false), false),
                        ++nextId_, now};
                    it = entries_.insert_or_assign(endpoint, std::move(entry)).first;
                    std::cout << "KEY_EXCHANGE OK: client session " << it->second.id << std::endl;
                }
                const auto reply = security::KeyExchange(it->second.own, security::response);
                if (transport::SendTo(socket, reply, sender) == SOCKET_ERROR)
                    std::cerr << "KEY_EXCHANGE reply failed" << std::endl;
            } catch (const std::exception&) {
                std::cerr << "KEY_EXCHANGE invalid peer key" << std::endl;
            }
            return false;
        }
        if (it == entries_.end()) {
            std::cerr << "AUTH_FAIL: no session" << std::endl;
            return false;
        }
        security::Bytes plain;
        const auto result = it->second.session->Open(packet, plain);
        if (result != security::OpenResult::Ok) {
            std::cerr << (result == security::OpenResult::Replay ? "REPLAY rejected" : "AUTH_FAIL: packet rejected")
                      << std::endl;
            return false;
        }
        it->second.last = now;
        sessionId = it->second.id;
        packet = std::move(plain);
        std::cout << "AUTH_OK: decrypted " << packet.size() << " bytes" << std::endl;
        return true;
    }

    int SendTo(SOCKET socket, const security::Bytes& plain, const sockaddr_in& recipient) {
        const auto it = entries_.find(Id(recipient));
        if (it == entries_.end()) return SOCKET_ERROR;
        return transport::SendTo(socket, it->second.session->Seal(plain), recipient);
    }
};
} // namespace transport
