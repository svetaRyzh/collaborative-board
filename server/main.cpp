#include "../transport/udp_io.hpp"
#include "../protocol/pong.hpp"
#include "../experiment/profiles.hpp"
#include <chrono>
#include <random>
#include <thread>
#include <iostream>

std::uint64_t NowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

int main(int argc, char** argv) {
    const auto* profile = experiment::Find(argc > 1 ? argv[1] : "baseline");
    if (!profile || argc > 2) {
        std::cerr << "Usage: server.exe [baseline|delay_50|delay_100|jitter|loss_5|combined]\n";
        return 1;
    }
    std::mt19937 random(42);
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
    address.sin_port = htons(54000);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(socketHandle, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) {
        std::cerr << "bind failed: " << WSAGetLastError() << '\n';
        closesocket(socketHandle);
        WSACleanup();
        return 1;
    }

    std::cout << "Waiting for PING on 127.0.0.1:54000 (" << profile->name << ")" << std::endl;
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
        const auto ping = latency::ParsePing(packet);
        if (!ping) {
            std::cerr << "Invalid PING discarded\n";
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
        if (transport::SendTo(socketHandle, reply, sender) == SOCKET_ERROR) {
            std::cerr << "sendto failed: " << WSAGetLastError() << '\n';
            continue;
        }
        std::cout << "PING #" << ping->sequenceNumber << " -> PONG" << std::endl;
    }
    closesocket(socketHandle);
    WSACleanup();
    return 1;
}
