#include "../protocol/secure_channel.hpp"
#include "../protocol/shoot.hpp"
#include "../protocol/movement.hpp"
#include <iostream>

void Check(bool condition, const char* name) {
    if (!condition) throw std::runtime_error(name);
    std::cout << "PASS: " << name << '\n';
}

int main() {
    try {
        const auto clientKey = security::GenerateKey();
        const auto serverKey = security::GenerateKey();
        const auto clientPublic = security::PublicKey(clientKey);
        const auto serverPublic = security::PublicKey(serverKey);
        const auto hello = security::KeyExchange(clientPublic, security::request);
        Check(security::ParseKeyExchange(hello, security::request) == clientPublic &&
              !security::ParseKeyExchange(hello, security::response), "KEY_EXCHANGE encoding and role");
        const auto c = security::DeriveKeys(clientKey, serverPublic, true);
        const auto s = security::DeriveKeys(serverKey, clientPublic, false);
        Check(c.clientToServer == s.clientToServer && c.serverToClient == s.serverToClient &&
              c.clientToServer != c.serverToClient, "X25519 + HKDF directional keys");
        security::Session client(c, true), server(s, false);
        security::Bytes decoded;
        const auto move = latency::SerializeMovement({1, 1.0f, -2.0f, 0.5f});
        const auto encrypted = client.Seal(move);
        Check(encrypted.size() == move.size() + 36 &&
              server.Open(encrypted, decoded) == security::OpenResult::Ok && decoded == move,
              "AES-256-GCM MOVEMENT roundtrip and overhead");
        Check(server.Open(encrypted, decoded) == security::OpenResult::Replay && decoded.empty(),
              "replayed packet rejected");
        const auto ack = latency::SerializeAck(17);
        Check(client.Open(server.Seal(ack), decoded) == security::OpenResult::Ok && decoded == ack,
              "encrypted ACK in reverse direction");
        const auto good = client.Seal(move);
        auto bad = good;
        bad[security::headerSize + 12] ^= 1;
        Check(server.Open(bad, decoded) == security::OpenResult::AuthFail && decoded.empty(),
              "ciphertext bit flip rejected");
        bad = good;
        bad.back() ^= 1;
        Check(server.Open(bad, decoded) == security::OpenResult::AuthFail && decoded.empty(),
              "modified GCM tag rejected");
        Check(server.Open(good, decoded) == security::OpenResult::Ok && decoded == move,
              "authentication failures do not consume nonce");
        auto p3 = client.Seal(move);
        auto p4 = client.Seal(move);
        Check(p3 != p4, "retransmission uses distinct nonce");
        Check(server.Open(p4, decoded) == security::OpenResult::Ok &&
              server.Open(p3, decoded) == security::OpenResult::Ok, "UDP reordering accepted");
        const auto otherKey = security::GenerateKey();
        security::Session other(security::DeriveKeys(otherKey, serverPublic, true), true);
        Check(server.Open(other.Seal(move), decoded) == security::OpenResult::AuthFail,
              "different client key rejected");
        auto cut = client.Seal(move);
        cut.pop_back();
        Check(server.Open(cut, decoded) == security::OpenResult::AuthFail, "truncated packet rejected");
        security::Nonce nonce{};
        security::Tag tag{};
        security::Bytes aad{1, 2, 3};
        auto cipher = security::EncryptAES(c.clientToServer, nonce, aad, move, tag);
        aad[0] ^= 1;
        Check(!security::DecryptAES(c.clientToServer, nonce, aad, cipher, tag), "modified AAD rejected");
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
