#include <winsock2.h>
#include <iostream>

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
        int received = recvfrom(serverSocket, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr*>(&clientAddress), &addressSize);
        if (received == SOCKET_ERROR) {
            std::cerr << "recvfrom failed: " << WSAGetLastError() << '\n';
            break;
        }
        std::cout << "Received from client: ";
        std::cout.write(buffer, received) << '\n';
        int sent = sendto(serverSocket, buffer, received, 0, reinterpret_cast<sockaddr*>(&clientAddress), addressSize);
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