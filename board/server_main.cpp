#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "session.hpp"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <iostream>
#include <string>

namespace {

std::uint64_t NowUs() {
    using clock = std::chrono::steady_clock;
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            clock::now().time_since_epoch()
        ).count()
    );
}

}  // namespace

int main() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
        return 1;
    }

    SOCKET socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket == INVALID_SOCKET) {
        std::cerr << "socket failed\n";
        WSACleanup();
        return 1;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(board::kDefaultPort);
    if (bind(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR) {
        std::cerr << "bind failed\n";
        closesocket(socket);
        WSACleanup();
        return 1;
    }

    u_long nonBlocking = 1;
    ioctlsocket(socket, FIONBIO, &nonBlocking);

    std::cout << "Board server is listening on UDP port " << board::kDefaultPort << '\n';
    board::BoardServer server(NowUs());
    std::size_t lastClients = 0;
    std::size_t lastStrokes = 0;

    std::vector<std::uint8_t> buffer(2048);
    while (true) {
        const std::uint64_t now = NowUs();
        for (;;) {
            sockaddr_in sender{};
            int senderSize = sizeof(sender);
            const int received = recvfrom(
                socket, reinterpret_cast<char*>(buffer.data()),
                static_cast<int>(buffer.size()), 0,
                reinterpret_cast<sockaddr*>(&sender), &senderSize
            );
            if (received == SOCKET_ERROR) {
                if (WSAGetLastError() != WSAEWOULDBLOCK) {
                    std::cerr << "recvfrom failed\n";
                }
                break;
            }
            if (received <= 0) {
                break;
            }
            std::vector<std::uint8_t> packet(buffer.begin(), buffer.begin() + received);
            for (const board::Datagram& datagram : server.HandleDatagram(sender, packet, now)) {
                const sockaddr_in destination = board::ToSockaddr(datagram.to);
                sendto(
                    socket, reinterpret_cast<const char*>(datagram.bytes.data()),
                    static_cast<int>(datagram.bytes.size()), 0,
                    reinterpret_cast<const sockaddr*>(&destination), sizeof(destination)
                );
            }
        }

        for (const board::Datagram& datagram : server.Tick(now)) {
            const sockaddr_in destination = board::ToSockaddr(datagram.to);
            sendto(
                socket, reinterpret_cast<const char*>(datagram.bytes.data()),
                static_cast<int>(datagram.bytes.size()), 0,
                reinterpret_cast<const sockaddr*>(&destination), sizeof(destination)
            );
        }

        if (server.ClientCount() != lastClients || server.State().Strokes().size() != lastStrokes) {
            lastClients = server.ClientCount();
            lastStrokes = server.State().Strokes().size();
            std::cout << "clients=" << lastClients << " strokes=" << lastStrokes << '\n';
        }
        Sleep(10);
    }
}
