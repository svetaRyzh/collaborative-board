#include <winsock2.h>
#include <iostream>

#include "protocol.hpp"

int main(){
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0){
        std::cerr << "Cannot start Winsock\n";
        return 1;
    }

    SOCKET serverSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (serverSocket == INVALID_SOCKET) {
        std::cerr << "socket faild: " << WSAGetLastError() << '\n';
        WSACleanup();
        return 1;
    }

    sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(54000);
    serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(serverSocket, reinterpret_cast<sockaddr*>(&serverAddress), sizeof(serverAddress)) == SOCKET_ERROR) {
        std::cerr << "bind failed: " << WSAGetLastError() << '\n';
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    std::cout << "UDP server is listening on 127.0.0.1:54000\n";
    char buffer[1024];
    while (true) {
        sockaddr_in clientAddress{};
        int addressSize = sizeof(clientAddress);
        int received = recvfrom(serverSocket, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr*>(&clientAddress), 
            &addressSize);
        if (received == SOCKET_ERROR) {
            std::cerr << "recvfrom failed: " << WSAGetLastError() << '\n';
            break;
        }
        if (received < 5){
            std::cerr << "Packet is too short for a header\n";
            continue;
        }

        const auto type = static_cast<PacketType>(buffer[0]);
        std::uint16_t networkSequence{};
        std::memcpy(&networkSequence, buffer + 1, sizeof(networkSequence));
        const std::uint16_t sequenceNumber = ntohs(networkSequence);

        std::uint16_t networkPayloadSize{};
        std::memcpy(&networkPayloadSize, buffer + 3, sizeof(networkPayloadSize));
        const std::uint16_t payloadSize = ntohs(networkPayloadSize);

        if (payloadSize != received - 5){
            std::cerr << "Payload size does not match the packet length\n";
            continue;
        }
        
        if (type == PacketType::Shoot && payloadSize == 1){
            const auto weaponID = static_cast<std::uint8_t>(buffer[5]);
            std::cout << "SHOOT: sequence=" << sequenceNumber << ", weapon=" << static_cast<int>(weaponID) << '\n';
        } else if (type == PacketType::Movement && payloadSize == 12){
            const float x = readCoordinate(buffer + 5);
            const float y = readCoordinate(buffer + 9);
            const float z = readCoordinate(buffer + 13);

            std::cout << "MOVEMENT: sequence=" << sequenceNumber << ", position=(" << x << ", " << y << ", " << z << ")\n";
        }else {
            std::cerr << "Unknown command or invalid payload size\n";
            continue;
        }

        int sent = sendto(serverSocket, buffer, received, 0, reinterpret_cast<sockaddr*>(&clientAddress), 
            addressSize);
        if (sent == SOCKET_ERROR){
            std::cerr << "sendto failed: " << WSAGetLastError() << '\n';
            break;
        }

        std::cerr << "Echo sent (" << sent << " bytes)\n";
    }

    closesocket(serverSocket);
    WSACleanup();
    return 1;
}