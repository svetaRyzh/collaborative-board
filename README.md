# Collaborative Board

A client-server project for a shared drawing board, written in C++.
The first practical assignment implements and tests the UDP protocol
for exchanging commands between a console client and a server.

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