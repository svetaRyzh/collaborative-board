#pragma once

#include "ping.hpp"
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/crypto.h>
#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace security {
using Bytes = std::vector<std::uint8_t>;
using Key = std::array<std::uint8_t, 32>;
using Nonce = std::array<std::uint8_t, 12>;
using Tag = std::array<std::uint8_t, 16>;
using PKey = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using PKeyCtx = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;
using CipherCtx = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;

inline constexpr std::size_t headerSize = 8;
inline constexpr std::size_t maxInnerSize = 1024 - headerSize - 12 - 16;
inline constexpr std::uint16_t request = 1, response = 2;

inline void Require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

inline Bytes Header(latency::PacketType type, std::uint16_t sequence, std::size_t payloadSize) {
    Require(payloadSize <= 65535, "Packet too large");
    Bytes result{static_cast<std::uint8_t>(type)};
    WriteU16(result, sequence);
    WriteU16(result, static_cast<std::uint16_t>(payloadSize));
    WriteU16(result, latency::protocolVersion);
    result.push_back(0);
    return result;
}

inline bool CheckHeader(const Bytes& packet, latency::PacketType type) {
    if (packet.size() < headerSize || packet[0] != static_cast<std::uint8_t>(type))
        return false;
    std::size_t offset = 3;
    const auto length = ReadU16(packet, offset);
    const auto version = ReadU16(packet, offset);
    return length && *length == packet.size() - headerSize &&
           version == latency::protocolVersion && packet[7] == 0;
}

inline PKey GenerateKey() {
    PKeyCtx ctx(EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr), EVP_PKEY_CTX_free);
    EVP_PKEY* key = nullptr;
    Require(ctx && EVP_PKEY_keygen_init(ctx.get()) == 1 &&
            EVP_PKEY_keygen(ctx.get(), &key) == 1, "X25519 generation failed");
    return PKey(key, EVP_PKEY_free);
}

inline Key PublicKey(const PKey& key) {
    Key result{};
    std::size_t length = result.size();
    Require(EVP_PKEY_get_raw_public_key(key.get(), result.data(), &length) == 1 &&
            length == result.size(), "Public key export failed");
    return result;
}

inline Bytes KeyExchange(const Key& publicKey, std::uint16_t role) {
    auto packet = Header(latency::PacketType::KeyExchange, role, publicKey.size());
    packet.insert(packet.end(), publicKey.begin(), publicKey.end());
    return packet;
}

inline std::optional<Key> ParseKeyExchange(const Bytes& packet, std::uint16_t role) {
    if (!CheckHeader(packet, latency::PacketType::KeyExchange) || packet.size() != 40)
        return std::nullopt;
    std::size_t offset = 1;
    if (ReadU16(packet, offset) != role) return std::nullopt;
    Key key{};
    std::copy_n(packet.begin() + headerSize, key.size(), key.begin());
    return key;
}

struct DirectionalKeys {
    Key clientToServer{}, serverToClient{};
    ~DirectionalKeys() {
        OPENSSL_cleanse(clientToServer.data(), clientToServer.size());
        OPENSSL_cleanse(serverToClient.data(), serverToClient.size());
    }
};

inline DirectionalKeys DeriveKeys(const PKey& own, const Key& peer, bool client) {
    PKey peerKey(EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, nullptr,
                                           peer.data(), peer.size()), EVP_PKEY_free);
    PKeyCtx ctx(EVP_PKEY_CTX_new(own.get(), nullptr), EVP_PKEY_CTX_free);
    struct Secret {
        Key bytes{};
        ~Secret() { OPENSSL_cleanse(bytes.data(), bytes.size()); }
    } secret;
    std::size_t length = secret.bytes.size();
    Require(peerKey && ctx && EVP_PKEY_derive_init(ctx.get()) == 1 &&
            EVP_PKEY_derive_set_peer(ctx.get(), peerKey.get()) == 1 &&
            EVP_PKEY_derive(ctx.get(), secret.bytes.data(), &length) == 1 &&
            length == secret.bytes.size(), "X25519 derivation failed");

    const auto ownPublic = PublicKey(own);
    const auto& clientPublic = client ? ownPublic : peer;
    const auto& serverPublic = client ? peer : ownPublic;
    Bytes salt(clientPublic.begin(), clientPublic.end());
    salt.insert(salt.end(), serverPublic.begin(), serverPublic.end());
    auto derive = [&](const std::string& label, Key& output) {
        PKeyCtx hkdf(EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr), EVP_PKEY_CTX_free);
        std::size_t size = output.size();
        Require(hkdf && EVP_PKEY_derive_init(hkdf.get()) == 1 &&
                EVP_PKEY_CTX_set_hkdf_md(hkdf.get(), EVP_sha256()) == 1 &&
                EVP_PKEY_CTX_set1_hkdf_salt(hkdf.get(), salt.data(), static_cast<int>(salt.size())) == 1 &&
                EVP_PKEY_CTX_set1_hkdf_key(hkdf.get(), secret.bytes.data(),
                                         static_cast<int>(secret.bytes.size())) == 1 &&
                EVP_PKEY_CTX_add1_hkdf_info(hkdf.get(),
                    reinterpret_cast<const unsigned char*>(label.data()), static_cast<int>(label.size())) == 1 &&
                EVP_PKEY_derive(hkdf.get(), output.data(), &size) == 1 && size == output.size(),
                "HKDF derivation failed");
    };
    DirectionalKeys result;
    derive("CollaborativeBoard/v2/client-to-server", result.clientToServer);
    derive("CollaborativeBoard/v2/server-to-client", result.serverToClient);
    return result;
}

inline Bytes EncryptAES(const Key& key, const Nonce& nonce, const Bytes& aad,
                        const Bytes& plain, Tag& tag) {
    Require(plain.size() <= maxInnerSize, "Plaintext too large");
    CipherCtx ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int size = 0, total = 0;
    Bytes cipher(plain.size() + 16);
    Require(ctx && EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(nonce.size()), nullptr) == 1 &&
            EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, key.data(), nonce.data()) == 1 &&
            EVP_EncryptUpdate(ctx.get(), nullptr, &size, aad.data(), static_cast<int>(aad.size())) == 1 &&
            EVP_EncryptUpdate(ctx.get(), cipher.data(), &size, plain.data(), static_cast<int>(plain.size())) == 1,
            "AES-GCM encryption failed");
    total = size;
    Require(EVP_EncryptFinal_ex(ctx.get(), cipher.data() + total, &size) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, static_cast<int>(tag.size()), tag.data()) == 1,
            "AES-GCM encryption final failed");
    cipher.resize(total + size);
    return cipher;
}

inline std::optional<Bytes> DecryptAES(const Key& key, const Nonce& nonce, const Bytes& aad,
                                      const Bytes& cipher, Tag tag) {
    if (cipher.size() > maxInnerSize) return std::nullopt;
    CipherCtx ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int size = 0, total = 0;
    Bytes plain(cipher.size() + 16);
    if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(nonce.size()), nullptr) != 1 ||
        EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, key.data(), nonce.data()) != 1 ||
        EVP_DecryptUpdate(ctx.get(), nullptr, &size, aad.data(), static_cast<int>(aad.size())) != 1 ||
        EVP_DecryptUpdate(ctx.get(), plain.data(), &size, cipher.data(), static_cast<int>(cipher.size())) != 1)
        return std::nullopt;
    total = size;
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_TAG, static_cast<int>(tag.size()), tag.data()) != 1 ||
        EVP_DecryptFinal_ex(ctx.get(), plain.data() + total, &size) != 1) {
        OPENSSL_cleanse(plain.data(), plain.size());
        return std::nullopt;
    }
    plain.resize(total + size);
    return plain;
}

enum class OpenResult { Ok, AuthFail, Replay };

class Session {
    Key sendKey_, receiveKey_;
    std::uint64_t sendCounter_ = 0, receiveMax_ = 0, receiveMask_ = 0;
public:
    Session(const DirectionalKeys& keys, bool client)
        : sendKey_(client ? keys.clientToServer : keys.serverToClient),
          receiveKey_(client ? keys.serverToClient : keys.clientToServer) {}
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    ~Session() {
        OPENSSL_cleanse(sendKey_.data(), sendKey_.size());
        OPENSSL_cleanse(receiveKey_.data(), receiveKey_.size());
    }

    Bytes Seal(const Bytes& plain) {
        Require(plain.size() >= headerSize && plain.size() <= maxInnerSize, "Invalid inner size");
        Require(sendCounter_ != (std::numeric_limits<std::uint64_t>::max)(), "Nonce exhausted: new session required");
        const auto counter = ++sendCounter_;
        Nonce nonce{};
        for (int i = 0; i < 8; ++i)
            nonce[4 + i] = static_cast<std::uint8_t>(counter >> (56 - 8*i));
        Tag tag{};
        auto packet = Header(latency::PacketType::Encrypted, static_cast<std::uint16_t>(counter),
                             nonce.size() + plain.size() + tag.size());
        const auto cipher = EncryptAES(sendKey_, nonce, packet, plain, tag);
        packet.insert(packet.end(), nonce.begin(), nonce.end());
        packet.insert(packet.end(), cipher.begin(), cipher.end());
        packet.insert(packet.end(), tag.begin(), tag.end());
        return packet;
    }

    OpenResult Open(const Bytes& packet, Bytes& plain) {
        plain.clear();
        if (!CheckHeader(packet, latency::PacketType::Encrypted) ||
            packet.size() < headerSize + 12 + headerSize + 16 || packet.size() > 1024)
            return OpenResult::AuthFail;
        Nonce nonce{};
        std::copy_n(packet.begin() + headerSize, nonce.size(), nonce.begin());
        if (std::any_of(nonce.begin(), nonce.begin() + 4, [](auto n) { return n != 0; }))
            return OpenResult::AuthFail;
        std::uint64_t counter = 0;
        for (int i = 4; i < 12; ++i) counter = (counter << 8) | nonce[i];
        std::size_t offset = 1;
        if (counter == 0 || ReadU16(packet, offset) != static_cast<std::uint16_t>(counter))
            return OpenResult::AuthFail;
        Tag tag{};
        std::copy_n(packet.end() - tag.size(), tag.size(), tag.begin());
        auto decoded = DecryptAES(receiveKey_, nonce, Bytes(packet.begin(), packet.begin() + headerSize),
            Bytes(packet.begin() + headerSize + nonce.size(), packet.end() - tag.size()), tag);
        if (!decoded) return OpenResult::AuthFail;
        // Update the window only after a successful tag check; accept modest UDP reordering.
        if (counter > receiveMax_) {
            const auto shift = counter - receiveMax_;
            receiveMask_ = shift >= 64 ? 1 : ((receiveMask_ << shift) | 1);
            receiveMax_ = counter;
        } else {
            const auto delta = receiveMax_ - counter;
            if (delta >= 64 || (receiveMask_ & (std::uint64_t{1} << delta)))
                return OpenResult::Replay;
            receiveMask_ |= std::uint64_t{1} << delta;
        }
        plain = std::move(*decoded);
        return OpenResult::Ok;
    }
};
} // namespace security
