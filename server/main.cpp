#include "../transport/secure_udp.hpp"
#include "../protocol/pong.hpp"
#include "../protocol/movement.hpp"
#include "../experiment/profiles.hpp"
#include <chrono>
#include <random>
#include <deque>
#include <tuple>
#include <algorithm>
#include <string>
#include "../protocol/shoot.hpp"
#include <thread>
#include <iostream>

std::uint64_t NowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

int main(int argc, char** argv) {
    const bool secureMode = argc >= 2 && std::string(argv[1]) == "--secure";
    if (secureMode) { ++argv; --argc; }
    const bool bindAny = secureMode && argc >= 2 && std::string(argv[1]) == "--bind-any";
    if (bindAny) { ++argv; --argc; }
    bool skipFirstAck = argc == 2 && std::string(argv[1]) == "--drop-first-ack";
    const auto* profile = experiment::Find(argc > 1 && !skipFirstAck ? argv[1] : "baseline");
    if (!profile || argc > 2) {
        std::cerr << "Usage: server.exe [baseline|delay_50|delay_100|jitter|loss_5|combined|loss_10|loss_20|delay_100_loss_5|jitter_loss_10|--drop-first-ack]\n";
        return 1;
    }
    std::mt19937 random(42);
    std::mt19937 shootRandom(2026);
    std::uniform_int_distribution<int> percent(1, 100);
    std::uniform_int_distribution<int> delay(profile->minDelayMs, profile->maxDelayMs);
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "Cannot start Winsock\n";
        return 1;
    }
    SOCKET socketHandle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socketHandle == INVALID_SOCKET) {
        std::cerr << "socket failed: " << WSAGetLastError() << '\n';
        WSACleanup();
        return 1;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(secureMode ? transport::securePort : 54000);
    address.sin_addr.s_addr = htonl(bindAny ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(socketHandle, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) {
        std::cerr << "bind failed: " << WSAGetLastError() << '\n';
        closesocket(socketHandle);
        WSACleanup();
        return 1;
    }

    std::cout << "Waiting for " << (secureMode ? "ENCRYPTED" : "plain UDP")
              << " on " << (bindAny ? "0.0.0.0" : "127.0.0.1") << ':'
              << (secureMode ? transport::securePort : 54000) << " (" << profile->name << ")" << std::endl;
    transport::ServerSessions sessions;
    auto sendReply = [&](const security::Bytes& reply, const sockaddr_in& sender) {
        return secureMode ? sessions.SendTo(socketHandle, reply, sender)
                          : transport::SendTo(socketHandle, reply, sender);
    };
    using CommandKey = std::tuple<unsigned long, unsigned short, std::uint64_t, std::uint16_t>;
    std::deque<CommandKey> recent;
    std::vector<std::uint8_t> packet;
    while (true) {
        packet.resize(1024);
        sockaddr_in sender{};
        const int received = transport::ReceiveFrom(socketHandle, packet, sender);
        if (received == SOCKET_ERROR) {
            const int error = WSAGetLastError();
            if (error == WSAEMSGSIZE) {
                std::cerr << "Oversized datagram discarded\n";
                continue;
            }
            std::cerr << "recvfrom failed: " << error << '\n';
            break;
        }
        const auto receivedUs = NowUs();
        packet.resize(received);
        std::uint64_t sessionId = 0;
        if (secureMode && !sessions.Receive(socketHandle, sender, packet, sessionId)) continue;
        if (const auto shot = latency::ParseShoot(packet)) {
            // Model a lost incoming datagram before the server processes it.
            if (profile->lossPercent && percent(shootRandom) <= profile->lossPercent) {
                std::cout << "Lost SHOOT #" << shot->sequence << std::endl;
                continue;
            }
            if (profile->maxDelayMs) {
                std::this_thread::sleep_for(std::chrono::milliseconds(delay(shootRandom)));
            }
            const CommandKey key{sender.sin_addr.s_addr, sender.sin_port, sessionId, shot->sequence};
            if (skipFirstAck) {
                std::cout << "Test: first ACK skipped" << std::endl;
                skipFirstAck = false;
            } else {
                const auto ack = latency::SerializeAck(shot->sequence);
                if (sendReply(ack, sender) == SOCKET_ERROR)
                    std::cerr << "ACK send failed: " << WSAGetLastError() << '\n';
            }

            if (std::find(recent.begin(), recent.end(), key) == recent.end()) {
                recent.push_back(key);
                if (recent.size() > 256) recent.pop_front();
                std::cout << "SHOOT #" << shot->sequence << " applied, weapon="
                          << static_cast<int>(shot->weapon) << std::endl;
            } else {
                std::cout << "Duplicate SHOOT #" << shot->sequence << " ignored" << std::endl;
            }
            continue;
        }
        if (const auto move = latency::ParseMovement(packet)) {
            std::cout << "MOVEMENT #" << move->sequence << " position=(" << move->x << ", "
                      << move->y << ", " << move->z << ")" << std::endl;
            continue;
        }
        const auto ping = latency::ParsePing(packet);
        if (!ping) {
            std::cerr << "Invalid or unsupported packet discarded\n";
            continue;
        }

        if (profile->lossPercent > 0 && percent(random) <= profile->lossPercent) {
            std::cout << "Simulated loss #" << ping->sequenceNumber << std::endl;
            continue;
        }
        if (profile->maxDelayMs > 0) {
            const int delayMs = profile->minDelayMs == profile->maxDelayMs
                ? profile->minDelayMs : delay(random);
            std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
        }
        const auto reply = latency::SerializePong(*ping, receivedUs, NowUs());
        if (sendReply(reply, sender) == SOCKET_ERROR) {
            std::cerr << "sendto failed: " << WSAGetLastError() << '\n';
            continue;
        }
        std::cout << "PING #" << ping->sequenceNumber << " -> PONG" << std::endl;
    }
    closesocket(socketHandle);
    WSACleanup();
    return 1;
}
