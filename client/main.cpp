#include "../transport/secure_udp.hpp"
#include <ws2tcpip.h>
#include "../telemetry/baseline.hpp"
#include "../experiment/profiles.hpp"
#include "../protocol/shoot.hpp"
#include "../protocol/movement.hpp"
#include "../reliability/reliable_channel.hpp"
#include <chrono>
#include <filesystem>
#include <sstream>
#include <iostream>
#include <stdexcept>
#include <string>

constexpr std::uint64_t intervalUs = 200'000;

std::uint64_t NowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

void SocketError(const char* operation, int code) {
    throw std::runtime_error(std::string(operation) + ": " + std::to_string(code));
}

void ReceiveReply(transport::ClientTransport& wire, SOCKET socket, const sockaddr_in& server, latency::Series& series) {
    std::vector<std::uint8_t> buffer(1024);
    sockaddr_in sender{};
    const int bytes = wire.ReceiveFrom(socket, buffer, sender);
    const auto now = NowUs();
    if (bytes == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        if (error == WSAEMSGSIZE || error == WSAEWOULDBLOCK) {
            std::cerr << "Oversized datagram discarded\n";
            return;
        }
        SocketError("recvfrom", error);
    }
    if (sender.sin_addr.s_addr != server.sin_addr.s_addr || sender.sin_port != server.sin_port) {
        std::cerr << "Unexpected sender\n";
        return;
    }
    buffer.resize(bytes);
    const auto pong = latency::ParsePong(buffer);
    if (!pong) {
        std::cerr << "Invalid PONG discarded\n";
        return;
    }
    std::cout << "PONG #" << pong->sequenceNumber << ' ' << series.OnPong(*pong, now) << '\n';
}

void Measure(transport::ClientTransport& wire, SOCKET socket, const sockaddr_in& server, latency::Series& series) {
    auto nextSend = NowUs();
    while (!series.Done()) {
        const auto now = NowUs();
        series.Expire(now);
        if (series.Done()) break;
        if (series.Sent() < latency::sampleCount && now >= nextSend) {
            const auto sequence = static_cast<std::uint16_t>(series.Sent() + 1);
            const auto packet = latency::SerializePing(sequence, now);
            if (wire.SendTo(socket, packet, server) == SOCKET_ERROR)
                SocketError("sendto", WSAGetLastError());
            series.OnSent(sequence, now);
            nextSend = now + intervalUs;
        }

        auto wake = series.Sent() < latency::sampleCount ? nextSend : now + latency::timeoutUs;
        wake = series.NextDeadline(wake);
        const auto beforeWait = NowUs();
        if (wake <= beforeWait) continue;
        const auto remaining = wake - beforeWait;
        timeval wait{};
        wait.tv_sec = static_cast<long>(remaining / 1'000'000);
        wait.tv_usec = static_cast<long>(remaining % 1'000'000);
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(socket, &readable);
        const int ready = select(0, &readable, nullptr, nullptr, &wait);
        if (ready == SOCKET_ERROR) SocketError("select", WSAGetLastError());
        if (ready > 0) ReceiveReply(wire, socket, server, series);
    }
}

void SaveCsv(const std::filesystem::path& path, const std::string& contents) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot create CSV: " + path.string());
    DWORD written = 0;
    const bool saved = WriteFile(file, contents.data(), static_cast<DWORD>(contents.size()),
                                 &written, nullptr) && written == contents.size();
    const bool closed = CloseHandle(file) != 0;
    if (!saved || !closed) throw std::runtime_error("Incomplete CSV: " + path.string());
}

void RunLatencySeries(transport::ClientTransport& wire, SOCKET socketHandle, const sockaddr_in& server,
                      const experiment::Profile& profile, const std::filesystem::path& path) {
    latency::Series series(profile.name);
    Measure(wire, socketHandle, server, series);

    std::ostringstream csv;
    series.WriteCsv(csv);
    const auto contents = csv.str();
    SaveCsv(path, contents);
    std::cout << profile.name << ": sent=" << series.Sent() << " received=" << series.Received()
              << " timeout=" << series.Sent() - series.Received() << "\nSaved " << path.string() << '\n';
}

struct Delivery {
    unsigned attempts;
    std::optional<double> timeToAckMs;
};

Delivery SendOneShoot(transport::ClientTransport& wire, SOCKET socket, const sockaddr_in& server, std::uint16_t sequence,
                      reliability::AdaptiveTimeout& timeout) {
    reliability::ReliableChannel channel;
    const latency::Shoot command{sequence, 3};
    const auto bytes = latency::SerializeShoot(command);
    auto sentAt = NowUs();
    const auto firstSent = sentAt;
    if (wire.SendTo(socket, bytes, server) == SOCKET_ERROR)
        SocketError("sendto", WSAGetLastError());
    channel.OnSent(command.sequence, bytes, sentAt);
    unsigned attempts = 1;
    std::cout << "SHOOT #" << sequence << " attempt 1\n";
    std::vector<std::uint8_t> buffer(1024);
    while (channel.PendingCount() != 0) {
        const auto now = NowUs();
        const auto deadline = sentAt + timeout.RtoUs();
        if (now >= deadline) {
            for (const auto& retry : channel.CollectForRetransmission(now, timeout.RtoUs())) {
                if (wire.SendTo(socket, retry.rawBytes, server) == SOCKET_ERROR)
                    SocketError("sendto", WSAGetLastError());
                sentAt = retry.lastSentAtUs;
                attempts = retry.attempts;
                std::cout << "SHOOT #" << retry.sequence << " attempt " << attempts << '\n';
            }
            continue;
        }

        const auto remaining = deadline - now;
        timeval wait{};
        wait.tv_sec = static_cast<long>(remaining / 1'000'000);
        wait.tv_usec = static_cast<long>(remaining % 1'000'000);
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(socket, &readable);
        const int ready = select(0, &readable, nullptr, nullptr, &wait);
        if (ready == SOCKET_ERROR) SocketError("select", WSAGetLastError());
        if (ready == 0) continue;

        sockaddr_in sender{};
        buffer.resize(1024);
        const int count = wire.ReceiveFrom(socket, buffer, sender);
        const auto receivedAt = NowUs();
        if (count == SOCKET_ERROR) {
            const int error = WSAGetLastError();
            if (error == WSAEMSGSIZE || error == WSAEWOULDBLOCK) continue;
            SocketError("recvfrom", error);
        }
        if (sender.sin_addr.s_addr != server.sin_addr.s_addr || sender.sin_port != server.sin_port)
            continue;
        buffer.resize(count);
        const auto ack = latency::ParseAck(buffer);
        if (!ack || !channel.OnAckReceived(*ack)) continue;
        const double elapsedMs = (receivedAt - firstSent) / 1000.0;
        if (attempts == 1) timeout.OnSample(elapsedMs);
        std::cout << "ACK #" << *ack << ", attempts=" << attempts
                  << ", time-to-ACK=" << elapsedMs << " ms\n";
        return {attempts, elapsedMs};
    }
    std::cout << "SHOOT #" << sequence << " unconfirmed\n";
    return {attempts, std::nullopt};
}

void WarmUp(transport::ClientTransport& wire, SOCKET socket, const sockaddr_in& server, reliability::AdaptiveTimeout& timeout) {
    const auto sent = NowUs();
    const auto ping = latency::SerializePing(0, sent);
    if (wire.SendTo(socket, ping, server) == SOCKET_ERROR)
        SocketError("sendto", WSAGetLastError());
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(socket, &readable);
    timeval wait{1, 0};
    const int ready = select(0, &readable, nullptr, nullptr, &wait);
    if (ready == SOCKET_ERROR) SocketError("select", WSAGetLastError());
    if (ready == 0) return;
    sockaddr_in sender{};
    std::vector<std::uint8_t> buffer(1024);
    const int size = wire.ReceiveFrom(socket, buffer, sender);
    const auto now = NowUs();
    if (size == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        if (error == WSAEMSGSIZE || error == WSAEWOULDBLOCK) return;
        SocketError("recvfrom", error);
    }
    if (sender.sin_addr.s_addr != server.sin_addr.s_addr || sender.sin_port != server.sin_port)
        return;
    buffer.resize(size);
    const auto pong = latency::ParsePong(buffer);
    if (pong && pong->sequenceNumber == 0 && pong->clientSendTimeUs == sent)
        timeout.OnSample((now - sent) / 1000.0);
}

void RunDeliverySeries(transport::ClientTransport& wire, SOCKET socket, const sockaddr_in& server, const char* name,
                       const std::filesystem::path& path) {
    reliability::AdaptiveTimeout timeout;
    WarmUp(wire, socket, server, timeout);
    std::ostringstream csv;
    csv << "experiment_id;sequence;sent_at_ms;attempts;status;time_to_ack_ms;rto_before_ms;rto_after_ms\n"
        << std::fixed << std::setprecision(3);
    const auto start = NowUs();
    unsigned delivered = 0;
    for (std::uint16_t sequence = 1; sequence <= 50; ++sequence) {
        const auto sentAtMs = (NowUs() - start) / 1000.0;
        const double rtoBefore = timeout.RtoMs();
        const auto result = SendOneShoot(wire, socket, server, sequence, timeout);
        csv << name << ';' << sequence << ';' << sentAtMs << ';' << result.attempts << ';';
        if (result.timeToAckMs) {
            ++delivered;
            csv << "confirmed;" << *result.timeToAckMs;
        } else {
            csv << "failed;";
        }
        csv << ';' << rtoBefore << ';' << timeout.RtoMs() << '\n';
    }
    SaveCsv(path, csv.str());
    std::cout << name << ": sent=50 confirmed=" << delivered
              << " failed=" << 50 - delivered << std::endl;
}

int main(int argc, char** argv) {
    const bool secureMode = argc >= 2 && std::string(argv[1]) == "--secure";
    if (secureMode) { ++argv; --argc; }
    std::string host = "127.0.0.1";
    if (secureMode && argc >= 3 && std::string(argv[1]) == "--host") {
        host = argv[2];
        argv += 2; argc -= 2;
    }
    const bool tamperMode = secureMode && argc == 2 && std::string(argv[1]) == "--tamper";
    const bool seriesMode = argc >= 2 && std::string(argv[1]) == "--series";
    if (seriesMode && argc != 4) {
        std::cerr << "Usage: client.exe --series profile new.csv\n";
        return 1;
    }
    const bool movementMode = argc == 2 && std::string(argv[1]) == "--movement";
    const bool shootMode = argc == 2 && std::string(argv[1]) == "--shoot";
    const std::filesystem::path path = seriesMode ? argv[3] : argc > 1 ? argv[1] : "docs/latency_samples.csv";
    const auto* profile = experiment::Find(argc > 2 ? argv[2] : "baseline");
    if (!profile || (!seriesMode && argc > 3)) {
        std::cerr << "Usage: client.exe [csv_path [experiment]]\n";
        return 1;
    }
    if (!shootMode && !movementMode && !tamperMode && std::filesystem::exists(path)) {
        std::cerr << "CSV already exists. Supply a new CSV path to keep both runs.\n";
        return 1;
    }
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
    const SOCKET socketHandle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socketHandle == INVALID_SOCKET) {
        std::cerr << "socket failed: " << WSAGetLastError() << '\n';
        WSACleanup();
        return 1;
    }

    int result = 0;
    try {
        sockaddr_in server{};
        server.sin_family = AF_INET;
        server.sin_port = htons(secureMode ? transport::securePort : 54000);
        addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
        addrinfo* addresses = nullptr;
        if (getaddrinfo(host.c_str(), nullptr, &hints, &addresses) != 0 || !addresses)
            throw std::runtime_error("Cannot resolve server address");
        server.sin_addr = reinterpret_cast<sockaddr_in*>(addresses->ai_addr)->sin_addr;
        freeaddrinfo(addresses);
        transport::ClientTransport wire;
        if (secureMode) wire.Handshake(socketHandle, server);
        if (seriesMode) RunDeliverySeries(wire, socketHandle, server, profile->name, path);
        else if (tamperMode) {
            const auto move = latency::SerializeMovement({2, 1.0f, -2.0f, 0.5f});
            wire.Tamper(socketHandle, server, move);
        }
        else if (movementMode) {
            const auto move = latency::SerializeMovement({1, 1.0f, -2.0f, 0.5f});
            if (wire.SendTo(socketHandle, move, server) == SOCKET_ERROR)
                SocketError("sendto", WSAGetLastError());
            std::cout << "MOVEMENT #1 sent" << std::endl;
        }
        else if (shootMode) {
            reliability::AdaptiveTimeout timeout;
            if (!SendOneShoot(wire, socketHandle, server, 17, timeout).timeToAckMs) result = 1;
        }
        else RunLatencySeries(wire, socketHandle, server, *profile, path);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    closesocket(socketHandle);
    WSACleanup();
    return result;
}
