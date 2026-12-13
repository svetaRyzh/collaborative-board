#pragma once
#include <winsock2.h>
#include <cstdint>
#include <vector>

namespace transport {

inline int ReceiveFrom(SOCKET socket, std::vector<std::uint8_t>& buffer,
                       sockaddr_in& sender) {
    int addressSize = sizeof(sender);
    return recvfrom(socket, reinterpret_cast<char*>(buffer.data()),
                    static_cast<int>(buffer.size()), 0,
                    reinterpret_cast<sockaddr*>(&sender), &addressSize);
}

inline int SendTo(SOCKET socket, const std::vector<std::uint8_t>& packet,
                  const sockaddr_in& recipient) {
    return sendto(socket, reinterpret_cast<const char*>(packet.data()),
                  static_cast<int>(packet.size()), 0,
                  reinterpret_cast<const sockaddr*>(&recipient), sizeof(recipient));
}

}
