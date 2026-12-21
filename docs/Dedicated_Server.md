# PR7: dedicated server and deployment

## Current status

- Unreal Engine: 5.9 Launcher installation (not a source build).
- The user confirmed Docker Desktop 4.46.0, Engine 28.4.0, Linux/amd64.
- Two clients demonstrated server-authoritative jumps in PIE Play as Client. A client was disconnected in PIE; the other remained in the map. This is an intermediate test, not a packaged server or VM test.
- The C++ project module, server build target, server map and Docker launch configuration are prepared. Compose configuration was parsed successfully. The Linux package has not been built or run: a compatible UE source build and Linux toolchain are prerequisites.
- Steam publication, searching, joining, external connections and container restart verification are still pending.

## Build (Windows host, Linux target)

Use a UE 5.9 source build prepared from the matching engine release and the matching Linux cross-compilation SDK. From repository root:

    powershell -ExecutionPolicy Bypass -File deploy/BuildDedicatedServer.ps1 -EngineRoot "D:\UE5-source"

The script requests the Development Server Linux package, cooks/stages the project and archives it in deploy/artifact/LinuxServer; the artifact is excluded from Git. Do not run Docker build before verifying that the package exists. Check packaged dependencies against the container image.

## IP-profile deployment

On a Linux VM with Docker Engine and Compose, copy the repository configuration and the **actual** staged LinuxServer package into deploy/artifact/LinuxServer. Run from the repository root:

    docker compose -f deploy/compose.yaml config
    docker compose -f deploy/compose.yaml up -d --build
    docker compose -f deploy/compose.yaml logs --tail 100 server

The simple IP profile publishes UDP 7777, runs as uid 10001, and restarts on failure unless manually stopped. Restrict SSH in the VM firewall/cloud rules and permit UDP 7777 only for the test clients as appropriate. No cloud account, IP address, or credential is included.

Connect two compatible clients to the real VM IP via Unreal console command 'open <VM-IP>:7777'. Confirm both see each other and can jump. Disconnect one and check the other. For a controlled crash test after the server is successfully deployed, end the server process inside the container, inspect RestartCount, then verify client reconnection. Finish using 'docker compose -f deploy/compose.yaml down'.

The above procedure is a prepared plan, not evidence of external connectivity.

## Local IP-profile verification

The Windows editor-hosted dedicated server was started in a separate process, with two separate game processes connecting to loopback UDP 7777.

    $ue = "$HOME\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
    $p = "$PWD\BoardPrediction\BoardPrediction.uproject"
    & $ue $p /Game/ThirdPerson/Lvl_ThirdPerson -server -port=7777 -log -nullrhi
    # Run twice from another PowerShell:
    & $ue $p 127.0.0.1:7777 -game -windowed -ResX=800 -ResY=450

The server reported IpNetDriver listening on 7777 and two independent successful Join requests. Both clients received 'Welcomed by server'. The server log recorded requests and approvals for jumps from both characters; both clients displayed the replicated characters and jumps. This demonstrates separate local processes, not an external VM or packaged Linux binary.

The user also successfully built the Win64 Development Editor target twice: the second build included BoardGameInstance and linked UnrealEditor-BoardPrediction.dll. A missing MSVC delayimp.lib initially blocked linking; the corresponding VS v143 x64/x86 tools were repaired.
