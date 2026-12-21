#pragma once

#include "board_state.hpp"
#include "../reliability/reliable_channel.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>

namespace board {

struct Endpoint {
    std::uint32_t address = 0;
    std::uint16_t port = 0;

    bool operator==(const Endpoint& other) const {
        return address == other.address && port == other.port;
    }
};

struct EndpointHash {
    std::size_t operator()(const Endpoint& endpoint) const {
        return (static_cast<std::size_t>(endpoint.address) << 16) ^ endpoint.port;
    }
};

struct Datagram {
    Endpoint to;
    std::vector<std::uint8_t> bytes;
};

inline Endpoint FromSockaddr(const sockaddr_in& address) {
    return Endpoint{address.sin_addr.s_addr, address.sin_port};
}

inline sockaddr_in ToSockaddr(const Endpoint& endpoint) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = endpoint.address;
    address.sin_port = endpoint.port;
    return address;
}

class BoardServer {
public:
    static constexpr std::uint64_t kRetransmitAfterUs = 200000;
    static constexpr std::size_t kRecentLimit = 256;

    explicit BoardServer(std::uint64_t nowUs) : nowUs_(nowUs) {}

    std::vector<Datagram> HandleDatagram(
        const sockaddr_in& from,
        const std::vector<std::uint8_t>& packet,
        std::uint64_t nowUs
    ) {
        nowUs_ = nowUs;
        std::vector<Datagram> outgoing;
        const auto header = ParseHeaderOnly(packet);
        if (!header) {
            return outgoing;
        }

        if (header->type == PacketType::Ack) {
            const auto acknowledged = ParseAck(packet);
            if (acknowledged) {
                RememberAck(FromSockaddr(from), *acknowledged);
            }
            return outgoing;
        }

        if (header->type == PacketType::Join) {
            if (header->payloadSize != 0) {
                return outgoing;
            }
            outgoing = OnJoin(from);
            return outgoing;
        }

        Client* client = FindClient(FromSockaddr(from));
        if (client == nullptr) {
            return outgoing;
        }

        if (header->requiresAck == 1) {
            outgoing.push_back(Datagram{client->endpoint, SerializeAck(header->sequence)});
            if (!RememberInbound(*client, header->sequence)) {
                return outgoing;
            }
        }

        if (header->type == PacketType::Stroke) {
            auto chunk = ParseStroke(packet);
            if (!chunk || chunk->author != 0) {
                return outgoing;
            }
            chunk->author = client->id;
            if (state_.AddChunk(*chunk)) {
                Append(outgoing, Broadcast(*chunk, client->endpoint));
            }
            return outgoing;
        }

        if (header->type == PacketType::Undo) {
            const auto undo = ParseUndo(packet);
            if (!undo || undo->second != 0) {
                return outgoing;
            }
            const std::uint32_t strokeId = undo->first;
            state_.Erase(client->id, strokeId);
            Append(outgoing, BroadcastUndo(client->id, strokeId, client->endpoint));
        }
        return outgoing;
    }

    std::vector<Datagram> Tick(std::uint64_t nowUs) {
        nowUs_ = nowUs;
        std::vector<Datagram> outgoing;
        for (auto& [endpoint, client] : clients_) {
            (void)endpoint;
            const auto due = client.channel.CollectForRetransmission(nowUs_, kRetransmitAfterUs);
            for (const auto& pending : due) {
                outgoing.push_back(Datagram{client.endpoint, pending.rawBytes});
            }
        }
        return outgoing;
    }

    const BoardState& State() const { return state_; }
    std::size_t ClientCount() const { return clients_.size(); }

private:
    struct Client {
        Endpoint endpoint;
        std::uint16_t id = 0;
        std::uint8_t red = 0;
        std::uint8_t green = 0;
        std::uint8_t blue = 0;
        std::uint16_t nextSequence = 1;
        bool snapshotSent = false;
        reliability::ReliableChannel channel;
        std::deque<std::uint16_t> recentInbound;
    };

    Client* FindClient(const Endpoint& endpoint) {
        const auto it = clients_.find(endpoint);
        if (it == clients_.end()) {
            return nullptr;
        }
        return &it->second;
    }

    bool RememberInbound(Client& client, std::uint16_t sequence) {
        for (const std::uint16_t seen : client.recentInbound) {
            if (seen == sequence) {
                return false;
            }
        }
        client.recentInbound.push_back(sequence);
        if (client.recentInbound.size() > kRecentLimit) {
            client.recentInbound.pop_front();
        }
        return true;
    }

    void RememberAck(const Endpoint& endpoint, std::uint16_t sequence) {
        Client* client = FindClient(endpoint);
        if (client != nullptr) {
            client->channel.OnAckReceived(sequence);
        }
    }

    std::vector<Datagram> OnJoin(const sockaddr_in& from) {
        std::vector<Datagram> outgoing;
        const Endpoint endpoint = FromSockaddr(from);
        Client* existing = FindClient(endpoint);
        if (existing != nullptr) {
            Queue(outgoing, *existing, SerializeWelcome(
                existing->nextSequence,
                existing->id,
                existing->red,
                existing->green,
                existing->blue
            ), false);
            return outgoing;
        }

        Client client;
        client.endpoint = endpoint;
        client.id = nextClientId_++;
        const std::uint8_t palette[][3] = {
            {20, 20, 20}, {200, 40, 40}, {30, 140, 60}, {30, 80, 200},
            {220, 120, 20}, {130, 40, 170}, {120, 80, 40}, {80, 80, 80}
        };
        const std::uint8_t* color = palette[(client.id - 1) % 8];
        client.red = color[0];
        client.green = color[1];
        client.blue = color[2];

        auto [it, inserted] = clients_.emplace(endpoint, std::move(client));
        (void)inserted;
        Client& stored = it->second;
        Queue(outgoing, stored, SerializeWelcome(
            stored.nextSequence, stored.id, stored.red, stored.green, stored.blue
        ), false);
        SendSnapshot(outgoing, stored);
        stored.snapshotSent = true;
        return outgoing;
    }

    void SendSnapshot(std::vector<Datagram>& outgoing, Client& client) {
        for (const Stroke& stroke : state_.Strokes()) {
            std::size_t offset = 0;
            while (offset < stroke.points.size()) {
                StrokeChunk chunk;
                chunk.strokeId = stroke.id;
                chunk.author = stroke.author;
                chunk.red = stroke.red;
                chunk.green = stroke.green;
                chunk.blue = stroke.blue;
                chunk.thickness = stroke.thickness;
                const std::size_t count = std::min(
                    kMaxPointsPerChunk, stroke.points.size() - offset
                );
                chunk.points.assign(
                    stroke.points.begin() + static_cast<std::ptrdiff_t>(offset),
                    stroke.points.begin() + static_cast<std::ptrdiff_t>(offset + count)
                );
                offset += count;
                Queue(outgoing, client, SerializeStroke(chunk), true);
            }
        }
    }

    std::vector<Datagram> Broadcast(StrokeChunk chunk, const Endpoint& except) {
        std::vector<Datagram> outgoing;
        for (auto& [endpoint, client] : clients_) {
            if (endpoint == except) {
                continue;
            }
            chunk.sequence = client.nextSequence;
            chunk.requiresAck = 1;
            Queue(outgoing, client, SerializeStroke(chunk), true);
        }
        return outgoing;
    }

    std::vector<Datagram> BroadcastUndo(
        std::uint16_t author,
        std::uint32_t strokeId,
        const Endpoint& except
    ) {
        std::vector<Datagram> outgoing;
        for (auto& [endpoint, client] : clients_) {
            if (endpoint == except) {
                continue;
            }
            Queue(outgoing, client, SerializeUndo(client.nextSequence, strokeId, author, 1), true);
        }
        return outgoing;
    }

    void Queue(
        std::vector<Datagram>& outgoing,
        Client& client,
        std::vector<std::uint8_t> packet,
        bool reliable
    ) {
        const std::uint16_t sequence = client.nextSequence++;
        if (client.nextSequence == 0) {
            client.nextSequence = 1;
        }
        if (packet.size() >= kHeaderSize) {
            packet[1] = static_cast<std::uint8_t>((sequence >> 8) & 0xFF);
            packet[2] = static_cast<std::uint8_t>(sequence & 0xFF);
            if (packet[0] == static_cast<std::uint8_t>(PacketType::Ack)) {
                packet[8] = packet[1];
                packet[9] = packet[2];
            }
        }
        if (reliable) {
            client.channel.OnSent(sequence, packet, nowUs_);
        }
        outgoing.push_back(Datagram{client.endpoint, std::move(packet)});
    }

    static void Append(std::vector<Datagram>& target, std::vector<Datagram> extra) {
        target.insert(target.end(), extra.begin(), extra.end());
    }

    std::uint64_t nowUs_ = 0;
    std::uint16_t nextClientId_ = 1;
    BoardState state_;
    std::unordered_map<Endpoint, Client, EndpointHash> clients_;
};

}  // namespace board
