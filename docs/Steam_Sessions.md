# Steam session lifecycle (PR7)

The default IP profile uses the Null subsystem and IpNetDriver. Steam is opt-in with the separate Unreal configuration in BoardPrediction/Config/Custom/Steam/DefaultEngine.ini. SteamSockets and OnlineSubsystemSteam are enabled in the project. The profile uses the shared development App ID 480; a production project needs its own authorized App ID and corresponding server registration metadata.

BoardGameInstance implements the lifecycle through the existing UE IOnlineSession API. The session interface is checked before use; the dedicated server initiates CreateSession after starting the map. Public capacity: 4, no LAN, no lobby/presence. Project tag and build ID are advertised and checked on the client, together with the map and mode. FindSessions searches for dedicated servers and filters matching results locally. JoinSession checks the result index and available capacity, obtains the resolved connection string and performs ClientTravel. InGame is reached only after a client map loads with an active net driver. Leave and Stop call DestroySession and use its completion callback before continuing. Network/travel failures clear local session state. Pending operations reject duplicate commands; each callback is removed when completed. BoardStop is intended for a deliberate server shutdown; engine shutdown cleanup is best-effort.

## Editor-based local diagnostic (not a packaged Linux server)

Run from repository root in Windows PowerShell:

    $ue = "$HOME\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
    $p = "$PWD\BoardPrediction\BoardPrediction.uproject"
    & $ue $p /Game/ThirdPerson/Lvl_ThirdPerson -server -CustomConfig=Steam -port=7787 -QueryPort=27016 -log -nullrhi

When the Steam client is running, a separate client process can be started using:

    & $ue $p -game -CustomConfig=Steam -log -windowed -ResX=900 -ResY=550

Open the game console and use:
- BoardStatus: active service and session interface availability.
- BoardFind: search dedicated sessions.
- BoardJoin 0: choose the first compatible result, if available.
- BoardLeave: destroy the local session association and return to the map.
- BoardHost and BoardStop: create and destroy the dedicated server session; the server also attempts hosting at startup.

The server uses a separate game/query port from the client to avoid a local Steam Game Server API initialization conflict. The timeout for Steam CreateServer is 60 seconds (default was 15). This is a bounded backend wait, not a guarantee of registration.

The editor-based client initialized Steam and completed a real search with zero results. The server initialized Steam Game Server API and SteamSocketsNetDriver started listening on 7787, but CreateSession failed on its asynchronous callback, including with the 60-second timeout. Steam authentication of the server itself was observed, but session publication and client gameplay over Steam were not confirmed. A diagnostic direct Steam-address connection failed with PendingConnectionFailure. No successful join/leave session lifecycle is claimed. Relay initialization messages do not establish the actual game connection route.

For a real deployed Steam profile, agree on the App ID and dedicated product metadata with the instructor/project owner, build the compatible client and Linux dedicated server, publish the appropriate ports for the selected transport, and repeat end-to-end tests on distinct machines.
