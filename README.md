# Collaborative Board

A client-server project for a shared drawing board, written in C++.
The first practical assignment implements and tests the UDP protocol
for exchanging commands between a console client and a server.

## Practical assignment 6: UDP encryption

- [Security design, build instructions and local tests](docs/Security.md)
- [Cloudflare Spectrum deployment plan (not deployed)](docs/Cloudflare_Spectrum_Setup.md)

Build with `tools\build_security.cmd` (MSVC x64 and OpenSSL 3 SDK).
The script produces the client, server and cryptographic unit tests.
Run the server and client with `--secure` to use UDP port 9000.

## Practical assignment 1

- [Client, server and packet definitions](pr1/)
- [Architecture design](docs/Architecture_Design.md)
- [UDP protocol specification](docs/Protocol_Specification.md)

## Build and run on Windows

From the repository root, build both programs with MinGW:

    g++ -std=c++17 pr1/server.cpp -o pr1/server.exe -lws2_32
    g++ -std=c++17 pr1/client.cpp -o pr1/client.exe -lws2_32

Run `.\pr1\server.exe` in one PowerShell terminal, then run
`.\pr1\client.exe` in a second terminal. The client sends four commands
and checks the server's reply after each one.

## Практическая работа № 4. Предсказание движения в Unreal Engine

Откройте [BoardPrediction.uproject](BoardPrediction/BoardPrediction.uproject) в Unreal Engine 5.9.0. Для сетевой проверки запустите двух игроков в режиме Listen Server и нажмите пробел в окне подключённого клиента.

- [Реализация, версии для сравнения и порядок запуска](docs/Prediction_Implementation.md)
- [Матрица испытаний T1–T5, скриншоты и журнал](docs/Prediction_Test_Matrix.md)
