#include <winsock2.h>
#include <iostream>
#include <string>

#include "protocol.hpp"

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
    const auto packet = makeMovementPacket(2, 12.5f, -7.25f, 0.0f);
    int sent = sendto(clientSocket, packet.data(), static_cast<int>(packet.size()), 0, 
        reinterpret_cast<sockaddr*>(&serverAddress), sizeof(serverAddress));

    if (sent == SOCKET_ERROR){
        std::cerr << "sendto failed: " << WSAGetLastError() << '\n';
        closesocket(clientSocket);
        WSACleanup();
        return 1;
    }
    std::cout << "Sent SHOOT: sequence=2, bytes=" << sent << '\n';
    char buffer[1024];
    int received = recvfrom(clientSocket, buffer, sizeof(buffer), 0, nullptr, nullptr);
    
    if (received == SOCKET_ERROR){
        std::cerr << "No reply. Error: " << WSAGetLastError() << '\n';
    } else {
        const bool samePacket = received == static_cast<int>(packet.size()) &&
        std::memcmp(buffer, packet.data(), packet.size()) == 0;

        std::cout << "Received " << received << " bytes\n";
        std::cout << "Echo matches sent packet: " << (samePacket ? "yes" : "no") << '\n';
    }

    closesocket(clientSocket);
    WSACleanup();
    return received == SOCKET_ERROR ? 1 : 0;
}