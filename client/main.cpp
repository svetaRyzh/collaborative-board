#include "../transport/udp_io.hpp"
#include "../telemetry/baseline.hpp"
#include "../experiment/profiles.hpp"
#include "../protocol/shoot.hpp"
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

void ReceiveReply(SOCKET socket, const sockaddr_in& server, latency::Series& series) {
    std::vector<std::uint8_t> buffer(1024);
    sockaddr_in sender{};
    const int bytes = transport::ReceiveFrom(socket, buffer, sender);
    const auto now = NowUs();
    if (bytes == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        if (error == WSAEMSGSIZE) {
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

void Measure(SOCKET socket, const sockaddr_in& server, latency::Series& series) {
    auto nextSend = NowUs();
    while (!series.Done()) {
        const auto now = NowUs();
        series.Expire(now);
        if (series.Done()) break;
        if (series.Sent() < latency::sampleCount && now >= nextSend) {
            const auto sequence = static_cast<std::uint16_t>(series.Sent() + 1);
            const auto packet = latency::SerializePing(sequence, now);
            if (transport::SendTo(socket, packet, server) == SOCKET_ERROR)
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
        if (ready > 0) ReceiveReply(socket, server, series);
    }
}

void RunLatencySeries(SOCKET socketHandle, const sockaddr_in& server,
                      const experiment::Profile& profile, const std::filesystem::path& path) {
    latency::Series series(profile.name);
    Measure(socketHandle, server, series);

    std::ostringstream csv;
    series.WriteCsv(csv);
    const auto contents = csv.str();
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot create CSV: " + path.string());
    DWORD written = 0;
    const bool saved = WriteFile(file, contents.data(), static_cast<DWORD>(contents.size()),
                                 &written, nullptr) && written == contents.size();
    const bool closed = CloseHandle(file) != 0;
    if (!saved || !closed) throw std::runtime_error("Incomplete CSV: " + path.string());
    std::cout << profile.name << ": sent=" << series.Sent() << " received=" << series.Received()
              << " timeout=" << series.Sent() - series.Received() << "\nSaved " << path.string() << '\n';
}

void SendOneShoot(SOCKET socket, const sockaddr_in& server) {
    reliability::ReliableChannel channel;
    reliability::AdaptiveTimeout timeout;
    const latency::Shoot command{17, 3};
    const auto bytes = latency::SerializeShoot(command);
    auto sentAt = NowUs();
    const auto firstSent = sentAt;
    if (transport::SendTo(socket, bytes, server) == SOCKET_ERROR)
        SocketError("sendto", WSAGetLastError());
    channel.OnSent(command.sequence, bytes, sentAt);
    unsigned attempts = 1;
    std::cout << "SHOOT #17 attempt 1\n";
    std::vector<std::uint8_t> buffer(1024);
    while (channel.PendingCount() != 0) {
        const auto now = NowUs();
        const auto deadline = sentAt + timeout.RtoUs();
        if (now >= deadline) {
            for (const auto& retry : channel.CollectForRetransmission(now, timeout.RtoUs())) {
                if (transport::SendTo(socket, retry.rawBytes, server) == SOCKET_ERROR)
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
        const int count = transport::ReceiveFrom(socket, buffer, sender);
        const auto receivedAt = NowUs();
        if (count == SOCKET_ERROR) {
            const int error = WSAGetLastError();
            if (error == WSAEMSGSIZE) continue;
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
    }
    if (channel.FailedCount()) throw std::runtime_error("SHOOT #17 unconfirmed");
}

int main(int argc, char** argv) {
    const bool shootMode = argc == 2 && std::string(argv[1]) == "--shoot";
    const std::filesystem::path path = argc > 1 ? argv[1] : "docs/latency_samples.csv";
    const auto* profile = experiment::Find(argc > 2 ? argv[2] : "baseline");
    if (!profile || argc > 3) {
        std::cerr << "Usage: client.exe [csv_path [experiment]]\n";
        return 1;
    }
    if (!shootMode && std::filesystem::exists(path)) {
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
        server.sin_port = htons(54000);
        server.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (shootMode) SendOneShoot(socketHandle, server);
        else RunLatencySeries(socketHandle, server, *profile, path);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    closesocket(socketHandle);
    WSACleanup();
    return result;
}
