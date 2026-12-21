#include "board_state.hpp"
#include "../reliability/reliable_channel.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr int kStatusHeight = 36;
constexpr wchar_t kWindowClass[] = L"CollaborativeBoardWindow";

struct App {
    SOCKET socket = INVALID_SOCKET;
    sockaddr_in server{};
    board::BoardState state;
    reliability::ReliableChannel channel{5};
    std::uint16_t nextSequence = 1;
    std::uint16_t clientId = 0;
    bool welcomed = false;
    std::uint8_t red = 20;
    std::uint8_t green = 20;
    std::uint8_t blue = 20;
    std::uint8_t thickness = 3;
    bool drawing = false;
    board::Stroke current;
    std::size_t sentPoints = 0;
    std::vector<std::uint32_t> ownStrokes;
    std::uint32_t nextStrokeId = 1;
    std::deque<std::uint16_t> seen;
    std::uint64_t lastJoinUs = 0;
    HWND window = nullptr;
};

App g_app;

std::uint64_t NowUs() {
    using clock = std::chrono::steady_clock;
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            clock::now().time_since_epoch()
        ).count()
    );
}

bool AlreadySeen(std::uint16_t sequence) {
    for (const std::uint16_t seen : g_app.seen) {
        if (seen == sequence) {
            return true;
        }
    }
    g_app.seen.push_back(sequence);
    if (g_app.seen.size() > 256) {
        g_app.seen.pop_front();
    }
    return false;
}

void SendRaw(const std::vector<std::uint8_t>& packet) {
    sendto(
        g_app.socket, reinterpret_cast<const char*>(packet.data()),
        static_cast<int>(packet.size()), 0,
        reinterpret_cast<const sockaddr*>(&g_app.server), sizeof(g_app.server)
    );
}

std::uint16_t NextSequence() {
    const std::uint16_t sequence = g_app.nextSequence++;
    if (g_app.nextSequence == 0) {
        g_app.nextSequence = 1;
    }
    return sequence;
}

void SendReliable(std::vector<std::uint8_t> packet) {
    if (packet.size() < board::kHeaderSize) {
        return;
    }
    const std::uint16_t sequence = static_cast<std::uint16_t>(
        (packet[1] << 8) | packet[2]
    );
    g_app.channel.OnSent(sequence, packet, NowUs());
    SendRaw(packet);
}

void SendJoin() {
    SendRaw(board::SerializeJoin(1));
    g_app.lastJoinUs = NowUs();
}

void SendUndo(std::uint32_t strokeId) {
    const std::uint16_t sequence = NextSequence();
    SendReliable(board::SerializeUndo(sequence, strokeId, 0, 1));
}

void SendChunk(const std::vector<board::Point>& points) {
    if (points.empty() || g_app.current.id == 0) {
        return;
    }
    board::StrokeChunk chunk;
    chunk.sequence = NextSequence();
    chunk.requiresAck = 1;
    chunk.strokeId = g_app.current.id;
    chunk.author = 0;
    chunk.red = g_app.current.red;
    chunk.green = g_app.current.green;
    chunk.blue = g_app.current.blue;
    chunk.thickness = g_app.current.thickness;
    chunk.points = points;
    SendReliable(board::SerializeStroke(chunk));
}

void FlushChunks(bool sendRemainder) {
    while (g_app.sentPoints < g_app.current.points.size()) {
        const std::size_t pending = g_app.current.points.size() - g_app.sentPoints;
        if (!sendRemainder && pending < 40) {
            return;
        }
        const std::size_t count = std::min(pending, board::kMaxPointsPerChunk);
        std::vector<board::Point> points(
            g_app.current.points.begin() + static_cast<std::ptrdiff_t>(g_app.sentPoints),
            g_app.current.points.begin() + static_cast<std::ptrdiff_t>(g_app.sentPoints + count)
        );
        g_app.sentPoints += count;
        SendChunk(points);
        if (!sendRemainder) {
            return;
        }
    }
}

void FinishStroke() {
    if (!g_app.drawing) {
        return;
    }
    if (g_app.current.points.size() == 1) {
        g_app.current.points.push_back(g_app.current.points.front());
    }
    FlushChunks(true);
    if (!g_app.current.points.empty()) {
        g_app.state.AddChunk([&] {
            board::StrokeChunk chunk;
            chunk.strokeId = g_app.current.id;
            chunk.author = g_app.clientId;
            chunk.red = g_app.current.red;
            chunk.green = g_app.current.green;
            chunk.blue = g_app.current.blue;
            chunk.thickness = g_app.current.thickness;
            chunk.points = g_app.current.points;
            return chunk;
        }());
        g_app.ownStrokes.push_back(g_app.current.id);
    }
    g_app.drawing = false;
    g_app.current = {};
    g_app.sentPoints = 0;
}

void CancelOrUndo() {
    if (g_app.drawing) {
        const std::uint32_t strokeId = g_app.current.id;
        const bool delivered = g_app.sentPoints > 0;
        g_app.drawing = false;
        g_app.current = {};
        g_app.sentPoints = 0;
        if (delivered && g_app.clientId != 0) {
            g_app.state.Erase(g_app.clientId, strokeId);
            SendUndo(strokeId);
        }
        InvalidateRect(g_app.window, nullptr, FALSE);
        return;
    }
    if (g_app.ownStrokes.empty() || g_app.clientId == 0) {
        return;
    }
    const std::uint32_t strokeId = g_app.ownStrokes.back();
    g_app.ownStrokes.pop_back();
    g_app.state.Erase(g_app.clientId, strokeId);
    SendUndo(strokeId);
    InvalidateRect(g_app.window, nullptr, FALSE);
}

void PaintStroke(HDC dc, const board::Stroke& stroke) {
    if (stroke.points.empty()) {
        return;
    }
    HPEN pen = CreatePen(PS_SOLID, stroke.thickness, RGB(stroke.red, stroke.green, stroke.blue));
    HGDIOBJ old = SelectObject(dc, pen);
    bool singlePoint = true;
    for (const board::Point& point : stroke.points) {
        if (point.x != stroke.points[0].x || point.y != stroke.points[0].y) {
            singlePoint = false;
            break;
        }
    }
    if (singlePoint) {
        const int radius = std::max(1, stroke.thickness / 2);
        Ellipse(
            dc,
            stroke.points[0].x - radius, stroke.points[0].y - radius,
            stroke.points[0].x + radius, stroke.points[0].y + radius
        );
    } else {
        MoveToEx(dc, stroke.points[0].x, stroke.points[0].y, nullptr);
        for (std::size_t index = 1; index < stroke.points.size(); ++index) {
            LineTo(dc, stroke.points[index].x, stroke.points[index].y);
        }
    }
    SelectObject(dc, old);
    DeleteObject(pen);
}

void DrawBoard(HDC dc, int width, int height) {
    RECT background{0, 0, width, height};
    HBRUSH paper = CreateSolidBrush(RGB(250, 248, 242));
    FillRect(dc, &background, paper);
    DeleteObject(paper);

    for (const board::Stroke& stroke : g_app.state.Strokes()) {
        PaintStroke(dc, stroke);
    }
    if (g_app.drawing) {
        PaintStroke(dc, g_app.current);
    }

    RECT status{0, height - kStatusHeight, width, height};
    HBRUSH bar = CreateSolidBrush(RGB(32, 36, 42));
    FillRect(dc, &status, bar);
    DeleteObject(bar);
    RECT swatch{12, height - kStatusHeight + 10, 28, height - 10};
    HBRUSH color = CreateSolidBrush(RGB(g_app.red, g_app.green, g_app.blue));
    FillRect(dc, &swatch, color);
    DeleteObject(color);

    const wchar_t* connection = g_app.welcomed
        ? L"\u0412 \u0441\u0435\u0442\u0438"
        : L"\u041f\u043e\u0434\u043a\u043b\u044e\u0447\u0435\u043d\u0438\u0435...";
    std::wstring text = connection;
    text += L"   1-8 \u0446\u0432\u0435\u0442    +/- \u0442\u043e\u043b\u0449\u0438\u043d\u0430 ";
    text += std::to_wstring(g_app.thickness);
    text += L"    Z \u043e\u0442\u043c\u0435\u043d\u0430 \u0441\u0432\u043e\u0435\u0433\u043e \u0448\u0442\u0440\u0438\u0445\u0430    \u041b\u041a\u041c \u0440\u0438\u0441\u043e\u0432\u0430\u0442\u044c";
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(240, 240, 240));
    TextOutW(dc, 38, height - kStatusHeight + 9, text.c_str(), static_cast<int>(text.size()));
}

void PumpNetwork() {
    if (g_app.socket == INVALID_SOCKET) {
        return;
    }
    const std::uint64_t now = NowUs();
    if (!g_app.welcomed && (g_app.lastJoinUs == 0 || now - g_app.lastJoinUs > 300000)) {
        SendJoin();
    }

    std::vector<std::uint8_t> buffer(2048);
    for (;;) {
        sockaddr_in sender{};
        int senderSize = sizeof(sender);
        const int received = recvfrom(
            g_app.socket, reinterpret_cast<char*>(buffer.data()),
            static_cast<int>(buffer.size()), 0,
            reinterpret_cast<sockaddr*>(&sender), &senderSize
        );
        if (received == SOCKET_ERROR || received <= 0) {
            break;
        }
        std::vector<std::uint8_t> packet(buffer.begin(), buffer.begin() + received);
        const auto header = board::ParseHeaderOnly(packet);
        if (!header) {
            continue;
        }
        if (header->type == board::PacketType::Ack) {
            const auto ack = board::ParseAck(packet);
            if (ack) {
                g_app.channel.OnAckReceived(*ack);
            }
            continue;
        }
        if (header->requiresAck == 1) {
            SendRaw(board::SerializeAck(header->sequence));
            if (AlreadySeen(header->sequence)) {
                continue;
            }
        }
        bool changed = false;
        if (header->type == board::PacketType::Welcome) {
            const auto welcome = board::ParseWelcome(packet);
            if (welcome && !g_app.welcomed) {
                g_app.clientId = welcome->clientId;
                g_app.red = welcome->red;
                g_app.green = welcome->green;
                g_app.blue = welcome->blue;
                g_app.welcomed = true;
                changed = true;
            }
        } else if (header->type == board::PacketType::Stroke) {
            const auto chunk = board::ParseStroke(packet);
            if (chunk && chunk->author != 0) {
                changed = g_app.state.AddChunk(*chunk);
            }
        } else if (header->type == board::PacketType::Undo) {
            const auto undo = board::ParseUndo(packet);
            if (undo && undo->second != 0) {
                g_app.state.Erase(undo->second, undo->first);
                changed = true;
            }
        }
        if (changed) {
            InvalidateRect(g_app.window, nullptr, FALSE);
        }
    }

    for (const auto& pending : g_app.channel.CollectForRetransmission(now, 200000)) {
        SendRaw(pending.rawBytes);
    }
}

void SetColor(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    if (g_app.drawing) {
        return;
    }
    g_app.red = red;
    g_app.green = green;
    g_app.blue = blue;
    InvalidateRect(g_app.window, nullptr, FALSE);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_TIMER:
        PumpNetwork();
        return 0;
    case WM_LBUTTONDOWN:
        if (!g_app.welcomed) {
            return 0;
        }
        FinishStroke();
        g_app.drawing = true;
        g_app.sentPoints = 0;
        g_app.current = {};
        g_app.current.id = g_app.nextStrokeId++;
        g_app.current.author = g_app.clientId;
        g_app.current.red = g_app.red;
        g_app.current.green = g_app.green;
        g_app.current.blue = g_app.blue;
        g_app.current.thickness = g_app.thickness;
        g_app.current.points.push_back(board::Point{
            static_cast<std::uint16_t>(GET_X_LPARAM(lParam)),
            static_cast<std::uint16_t>(GET_Y_LPARAM(lParam))
        });
        SetCapture(window);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (!g_app.drawing) {
            return 0;
        }
        {
            RECT client{};
            GetClientRect(window, &client);
            const int x = GET_X_LPARAM(lParam);
            const int y = GET_Y_LPARAM(lParam);
            if (x < 0 || y < 0 || x >= client.right || y >= client.bottom - kStatusHeight) {
                return 0;
            }
            const board::Point point{
                static_cast<std::uint16_t>(x),
                static_cast<std::uint16_t>(y)
            };
            const board::Point& previous = g_app.current.points.back();
            const int dx = static_cast<int>(point.x) - previous.x;
            const int dy = static_cast<int>(point.y) - previous.y;
            if (dx * dx + dy * dy < 4) {
                return 0;
            }
            g_app.current.points.push_back(point);
            FlushChunks(false);
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_app.drawing) {
            ReleaseCapture();
            FinishStroke();
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if (lParam & (1 << 30)) {
            return 0;
        }
        switch (wParam) {
        case '1': SetColor(20, 20, 20); break;
        case '2': SetColor(200, 40, 40); break;
        case '3': SetColor(30, 140, 60); break;
        case '4': SetColor(30, 80, 200); break;
        case '5': SetColor(220, 120, 20); break;
        case '6': SetColor(130, 40, 170); break;
        case '7': SetColor(120, 80, 40); break;
        case '8': SetColor(80, 80, 80); break;
        case VK_OEM_PLUS:
        case VK_ADD:
            g_app.thickness = static_cast<std::uint8_t>(std::min(24, g_app.thickness + 1));
            InvalidateRect(window, nullptr, FALSE);
            break;
        case VK_OEM_MINUS:
        case VK_SUBTRACT:
            g_app.thickness = static_cast<std::uint8_t>(std::max(1, g_app.thickness - 1));
            InvalidateRect(window, nullptr, FALSE);
            break;
        case 'Z':
            CancelOrUndo();
            break;
        default:
            break;
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        HDC memory = CreateCompatibleDC(dc);
        HBITMAP bitmap = CreateCompatibleBitmap(dc, client.right, client.bottom);
        HGDIOBJ old = SelectObject(memory, bitmap);
        DrawBoard(memory, client.right, client.bottom);
        BitBlt(dc, 0, 0, client.right, client.bottom, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        DeleteObject(bitmap);
        DeleteDC(memory);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

}  // namespace

int main(int argc, char** argv) {
    const char* host = argc > 1 ? argv[1] : "127.0.0.1";
    const unsigned short port = argc > 2
        ? static_cast<unsigned short>(std::strtoul(argv[2], nullptr, 10))
        : board::kDefaultPort;

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::cerr << "WSAStartup failed\n";
        return 1;
    }
    g_app.socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_app.socket == INVALID_SOCKET) {
        std::cerr << "socket failed\n";
        WSACleanup();
        return 1;
    }
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons(0);
    if (bind(g_app.socket, reinterpret_cast<sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR) {
        std::cerr << "bind failed\n";
        closesocket(g_app.socket);
        WSACleanup();
        return 1;
    }
    u_long nonBlocking = 1;
    ioctlsocket(g_app.socket, FIONBIO, &nonBlocking);

    g_app.server.sin_family = AF_INET;
    g_app.server.sin_port = htons(port);
    if (inet_pton(AF_INET, host, &g_app.server.sin_addr) != 1) {
        std::cerr << "invalid server address\n";
        closesocket(g_app.socket);
        WSACleanup();
        return 1;
    }

    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kWindowClass;
    windowClass.hCursor = LoadCursor(nullptr, IDC_CROSS);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&windowClass);

    g_app.window = CreateWindowExW(
        0, kWindowClass,
        L"\u0418\u043d\u0442\u0435\u0440\u0430\u043a\u0442\u0438\u0432\u043d\u0430\u044f \u0434\u043e\u0441\u043a\u0430",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 1100, 760,
        nullptr, nullptr, instance, nullptr
    );
    if (g_app.window == nullptr) {
        std::cerr << "window failed\n";
        return 1;
    }
    SetTimer(g_app.window, 1, 15, nullptr);
    SendJoin();

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    closesocket(g_app.socket);
    WSACleanup();
    return 0;
}
