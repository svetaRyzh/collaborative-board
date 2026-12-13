#include <winsock2.h>
#include <windows.h>
#include <iostream>
#include <string>

#include "protocol.hpp"

bool sendAndCheck(SOCKET clientSocket, const sockaddr_in& serverAddress, const char* data, int size){
    int sent = sendto(clientSocket, data, size, 0, reinterpret_cast<const sockaddr*>(&serverAddress), sizeof(serverAddress));

    if (sent == SOCKET_ERROR){
        std::cerr << "sendto failed: " << WSAGetLastError() << '\n';
        return false;
    }

    char buffer[1024];
    int received = recvfrom(clientSocket, buffer, sizeof(buffer), 0, nullptr, nullptr);
    if (received == SOCKET_ERROR){
        std::cerr << "No reply. Error: " << WSAGetLastError() << '\n';
        return false;
    }
    if (received != size){
        std::cerr << "Reply has an unexpected size\n";
        return false;
    }
    if (std::memcmp(buffer, data, size) != 0){
        std::cerr << "Reply differs from the sent packet\n";
        return false;
    }
    std::cout << "Server confirmed " << received << " bytes\n";
    return true;
}

int main(){
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0){
        std::cerr << "Cannot start Winsock\n";
        return 1;
    }

    SOCKET clientSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (clientSocket == INVALID_SOCKET){
        std::cerr << "socket failed: " << WSAGetLastError() << '\n';
        WSACleanup();
        return 1;
    }

    DWORD timeoutMs = 3000;
    if (setsockopt(clientSocket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs)) == SOCKET_ERROR){
        std::cerr << "Cannot set timeout: " << WSAGetLastError() << '\n';
        closesocket(clientSocket);
        WSACleanup();
        return 1;
    }

    sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(54000);
    serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const std::uint16_t packetCount = 4;
    bool success = true;

    for (std::uint16_t number = 1; number <= packetCount; ++number) {
        if (number % 2 == 1) {
            const float x = 12.5f + (number - 1);
            const float y = -7.25f;
            const float z = 0.0f;

            const auto packet = makeMovementPacket(number, x, y, z);

            std::cout << "Sending MOVEMENT #" << number
                      << ": (" << x << ", " << y << ", " << z << ")\n";

            success = sendAndCheck(clientSocket, serverAddress, packet.data(),
                                   static_cast<int>(packet.size()));
        } else {
            const std::uint8_t weaponId = 3;
            const auto packet = makeShootPacket(number, weaponId);

            std::cout << "Sending SHOOT #" << number
                      << ": weapon=" << static_cast<int>(weaponId) << '\n';

            success = sendAndCheck(clientSocket, serverAddress, packet.data(),
                                   static_cast<int>(packet.size()));
        }

        if (!success) {
            break;
        }

        if (number < packetCount) {
            Sleep(1000);
        }
    }

    closesocket(clientSocket);
    WSACleanup();

    if (!success) {
        return 1;
    }
    return 0;
}