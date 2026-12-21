#include "BoardGameInstance.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "OnlineSubsystem.h"
#include "Online/OnlineSessionNames.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogBoardSession, Log, All);

namespace
{
    const FName SessionName(TEXT("GameSession"));
    const FName ProjectKey(TEXT("PROJECT_TAG"));
    const FName VersionKey(TEXT("BUILD_ID"));
    const FString ProjectTag(TEXT("CollaborativeBoard_Ryzhikh"));
    const FString BuildId(TEXT("pr7-v1"));
    const FString MapName(TEXT("/Game/ThirdPerson/Lvl_ThirdPerson"));
    constexpr int32 Capacity = 4;
}

void UBoardGameInstance::Init()
{
    Super::Init();
    LoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::Loaded);
    if (GEngine)
    {
        NetworkHandle = GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::NetworkFailed);
        TravelHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::TravelFailed);
    }
}

void UBoardGameInstance::OnStart()
{
    Super::OnStart();
    FString Service;
    GConfig->GetString(TEXT("OnlineSubsystem"), TEXT("DefaultPlatformService"), Service, GEngineIni);
    LogState(*FString::Printf(TEXT("Started with configured service '%s'."), *Service));
    if (IsRunningDedicatedServer() && Service.Equals(TEXT("Steam"), ESearchCase::IgnoreCase))
    {
        Host();
    }
}

void UBoardGameInstance::ClearCallbacks()
{
    if (Sessions.IsValid())
    {
        if (CreateHandle.IsValid()) Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
        if (FindHandle.IsValid()) Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
        if (JoinHandle.IsValid()) Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
        if (DestroyHandle.IsValid()) Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
    }
    CreateHandle.Reset();
    FindHandle.Reset();
    JoinHandle.Reset();
    DestroyHandle.Reset();
}

void UBoardGameInstance::Shutdown()
{
    bShuttingDown = true;
    FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(LoadHandle);
    if (GEngine)
    {
        GEngine->OnNetworkFailure().Remove(NetworkHandle);
        GEngine->OnTravelFailure().Remove(TravelHandle);
    }
    ClearCallbacks();

    // Fallback only. The explicit BoardStop command waits for DestroySession.
    if (Sessions.IsValid() && Sessions->GetNamedSession(SessionName))
    {
        Sessions->DestroySession(SessionName);
    }
    Search.Reset();
    Sessions.Reset();
    Super::Shutdown();
}

bool UBoardGameInstance::GetSteamSessions()
{
    IOnlineSubsystem* OSS = IOnlineSubsystem::Get();
    const FString Subsystem = OSS ? OSS->GetSubsystemName().ToString() : TEXT("None");
    UE_LOG(LogBoardSession, Display, TEXT("Active OnlineSubsystem: %s"), *Subsystem);
    if (!OSS || OSS->GetSubsystemName() != FName(TEXT("STEAM")))
    {
        Fail(TEXT("Steam subsystem unavailable. Run with -CustomConfig=Steam, with Steam running."));
        return false;
    }
    Sessions = OSS->GetSessionInterface();
    if (!Sessions.IsValid())
    {
        Fail(TEXT("Steam SessionInterface unavailable."));
        return false;
    }
    return true;
}

bool UBoardGameInstance::IsBusy() const
{
    return Phase == EPhase::Creating || Phase == EPhase::Searching ||
        Phase == EPhase::Joining || Phase == EPhase::Connecting || Phase == EPhase::Leaving;
}

void UBoardGameInstance::LogState(const TCHAR* Message) const
{
    const TCHAR* Name = TEXT("Idle");
    switch (Phase)
    {
        case EPhase::Creating: Name = TEXT("Creating"); break;
        case EPhase::Hosting: Name = TEXT("Hosting"); break;
        case EPhase::Searching: Name = TEXT("Searching"); break;
        case EPhase::ResultsReady: Name = TEXT("ResultsReady"); break;
        case EPhase::Joining: Name = TEXT("Joining"); break;
        case EPhase::Connecting: Name = TEXT("Connecting"); break;
        case EPhase::InGame: Name = TEXT("InGame"); break;
        case EPhase::Leaving: Name = TEXT("Leaving"); break;
        case EPhase::Error: Name = TEXT("Error"); break;
        default: break;
    }
    UE_LOG(LogBoardSession, Display, TEXT("[%s] %s"), Name, Message);
    if (GEngine && !IsRunningDedicatedServer())
        GEngine->AddOnScreenDebugMessage(-1, 8.0f, FColor::Cyan, FString::Printf(TEXT("[%s] %s"), Name, Message));
}

void UBoardGameInstance::Fail(const FString& Message)
{
    Phase = EPhase::Error;
    LogState(*Message);
}

void UBoardGameInstance::Host()
{
    if (IsBusy() || Phase == EPhase::Hosting) { LogState(TEXT("Host request ignored: session is busy or already hosted.")); return; }
    if (!IsRunningDedicatedServer() || !GetWorld() || GetWorld()->GetNetMode() != NM_DedicatedServer)
    {
        Fail(TEXT("Create is available only on a running dedicated server."));
        return;
    }
    if (!GetSteamSessions()) return;
    if (Sessions->GetNamedSession(SessionName)) { Fail(TEXT("Previous session exists; destroy it first.")); return; }

    FOnlineSessionSettings Settings;
    Settings.bIsDedicated = true;
    Settings.bIsLANMatch = false;
    Settings.bShouldAdvertise = true;
    Settings.bAllowJoinInProgress = true;
    Settings.bUsesPresence = false;
    Settings.bUseLobbiesIfAvailable = false;
    Settings.NumPublicConnections = Capacity;
    Settings.NumPrivateConnections = 0;
    Settings.Set(ProjectKey, ProjectTag, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    Settings.Set(VersionKey, BuildId, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    Settings.Set(SETTING_MAPNAME, FString(TEXT("Lvl_ThirdPerson")), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    Settings.Set(SETTING_GAMEMODE, FString(TEXT("CollaborativeBoard")), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);

    Phase = EPhase::Creating;
    LogState(TEXT("Publishing dedicated Steam session."));
    CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::Created));
    // Steam's dedicated path does not need a local PlayerController.
    if (!Sessions->CreateSession(0, SessionName, Settings) && Phase == EPhase::Creating)
    {
        ClearCallbacks();
        Fail(TEXT("Could not start CreateSession."));
    }
}

void UBoardGameInstance::Created(FName Name, bool bSuccess)
{
    if (Name != SessionName || Phase != EPhase::Creating || bShuttingDown) return;
    Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
    CreateHandle.Reset();
    if (!bSuccess) { Fail(TEXT("CreateSession callback failed.")); return; }
    Phase = EPhase::Hosting;
    LogState(TEXT("CreateSession completed successfully."));
    if (GetWorld() && GetWorld()->GetNetDriver())
        LogState(*FString::Printf(TEXT("NetDriver: %s"), *GetWorld()->GetNetDriver()->GetClass()->GetName()));
}

void UBoardGameInstance::Find()
{
    if (IsBusy()) { LogState(TEXT("Search ignored: previous operation still running.")); return; }
    if (IsRunningDedicatedServer()) { Fail(TEXT("Search is a client operation.")); return; }
    if (!GetSteamSessions()) return;
    if (Sessions->GetNamedSession(SessionName)) { LogState(TEXT("Leave the existing session before searching again.")); return; }
    Results.Reset();
    Search = MakeShared<FOnlineSessionSearch>();
    Search->bIsLanQuery = false;
    Search->MaxSearchResults = 100;
    Search->QuerySettings.Set(SEARCH_DEDICATED_ONLY, true, EOnlineComparisonOp::Equals);
    FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::Found));
    Phase = EPhase::Searching;
    LogState(TEXT("Searching dedicated Steam sessions."));
    if (!Sessions->FindSessions(0, Search.ToSharedRef()) && Phase == EPhase::Searching)
    {
        ClearCallbacks();
        Search.Reset();
        Fail(TEXT("Could not start FindSessions."));
    }
}

void UBoardGameInstance::Found(bool bSuccess)
{
    if (Phase != EPhase::Searching || bShuttingDown) return;
    Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
    FindHandle.Reset();
    if (!bSuccess || !Search.IsValid()) { Search.Reset(); Fail(TEXT("FindSessions callback failed.")); return; }
    const int32 RawCount = Search->SearchResults.Num();
    for (const FOnlineSessionSearchResult& Item : Search->SearchResults)
    {
        FString Tag, Version;
        if (Item.IsValid() &&
            Item.Session.SessionSettings.bIsDedicated &&
            Item.Session.SessionSettings.Get(ProjectKey, Tag) && Tag == ProjectTag &&
            Item.Session.SessionSettings.Get(VersionKey, Version) && Version == BuildId)
        {
            Results.Add(Item);
        }
    }
    Search.Reset();
    Phase = EPhase::ResultsReady;
    LogState(*FString::Printf(TEXT("Search completed: %d matching / %d received."), Results.Num(), RawCount));
    for (int32 I = 0; I < Results.Num(); ++I)
    {
        const auto& Session = Results[I].Session;
        FString Map, Mode;
        Session.SessionSettings.Get(SETTING_MAPNAME, Map);
        Session.SessionSettings.Get(SETTING_GAMEMODE, Mode);
        const int32 Max = Session.SessionSettings.NumPublicConnections;
        const int32 Used = FMath::Clamp(Max - Session.NumOpenPublicConnections, 0, Max);
        LogState(*FString::Printf(TEXT("%d: %s | %s / %s | %d/%d | %d ms"),
            I, *Session.OwningUserName, *Map, *Mode, Used, Max, Results[I].PingInMs));
    }
    if (Results.IsEmpty()) LogState(TEXT("No compatible dedicated servers found."));
}

void UBoardGameInstance::Join(int32 Index)
{
    if (IsBusy()) { LogState(TEXT("Join ignored: operation still running.")); return; }
    if (Phase != EPhase::ResultsReady || !Results.IsValidIndex(Index)) { Fail(TEXT("Run BoardFind and select a valid result index.")); return; }
    if (Results[Index].Session.NumOpenPublicConnections <= 0) { LogState(TEXT("Session is full. Search again.")); return; }
    if (!GetSteamSessions()) return;
    JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::Joined));
    Phase = EPhase::Joining;
    LogState(TEXT("Joining selected session."));
    if (!Sessions->JoinSession(0, SessionName, Results[Index]) && Phase == EPhase::Joining)
    {
        ClearCallbacks();
        Fail(TEXT("Could not start JoinSession."));
    }
}

void UBoardGameInstance::Joined(FName Name, EOnJoinSessionCompleteResult::Type Result)
{
    if (Name != SessionName || Phase != EPhase::Joining || bShuttingDown) return;
    Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
    JoinHandle.Reset();
    if (Result != EOnJoinSessionCompleteResult::Success)
    {
        Fail(FString::Printf(TEXT("JoinSession failed (code %d)."), int32(Result)));
        return;
    }
    FString Address;
    APlayerController* Player = GetFirstLocalPlayerController();
    if (!Player || !Sessions->GetResolvedConnectString(SessionName, Address) || Address.IsEmpty())
    {
        Fail(TEXT("Joined session could not resolve game connection."));
        Leave(false, false);
        return;
    }
    Phase = EPhase::Connecting;
    const bool bSteamAddress = Address.StartsWith(TEXT("steam."), ESearchCase::IgnoreCase);
    LogState(bSteamAddress ? TEXT("Steam address resolved; starting ClientTravel.") : TEXT("Connect string resolved; starting ClientTravel."));
    Player->ClientTravel(Address, TRAVEL_Absolute);
}

void UBoardGameInstance::Loaded(UWorld* World)
{
    if (bShuttingDown || Phase != EPhase::Connecting || !World || World->GetGameInstance() != this) return;
    if (World->GetNetMode() == NM_Client && World->GetNetDriver())
    {
        Phase = EPhase::InGame;
        LogState(*FString::Printf(TEXT("Connected to game map. NetDriver: %s"), *World->GetNetDriver()->GetClass()->GetName()));
    }
}

void UBoardGameInstance::Leave(bool bStop, bool bReturnToMap)
{
    if (IsBusy()) { LogState(TEXT("Operation still running; wait for completion.")); return; }
    bStopAfterDestroy = bStop;
    bReturnAfterDestroy = bReturnToMap;
    if (!Sessions.IsValid() || !Sessions->GetNamedSession(SessionName))
    {
        Destroyed(SessionName, true);
        return;
    }
    Phase = EPhase::Leaving;
    LogState(TEXT("Destroying local session state."));
    DestroyHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::Destroyed));
    if (!Sessions->DestroySession(SessionName) && Phase == EPhase::Leaving)
    {
        ClearCallbacks();
        Fail(TEXT("Could not start DestroySession."));
    }
}

void UBoardGameInstance::Destroyed(FName Name, bool bSuccess)
{
    if (Name != SessionName || bShuttingDown) return;
    if (Sessions.IsValid() && DestroyHandle.IsValid())
        Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroyHandle);
    DestroyHandle.Reset();
    if (!bSuccess) { Fail(TEXT("DestroySession callback failed.")); return; }
    Results.Reset();
    Phase = EPhase::Idle;
    LogState(TEXT("Session state cleared."));
    if (bStopAfterDestroy) FPlatformMisc::RequestExit(false);
    else if (bReturnAfterDestroy && GetWorld())
        UGameplayStatics::OpenLevel(GetWorld(), FName(*MapName));
}

void UBoardGameInstance::NetworkFailed(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Failure, const FString& Error)
{
    if (bShuttingDown || !World || World->GetGameInstance() != this) return;
    if (Phase == EPhase::Connecting || Phase == EPhase::InGame)
    {
        Fail(FString::Printf(TEXT("Network failure: %s"), *Error));
        Leave(false, false);
    }
}

void UBoardGameInstance::TravelFailed(UWorld* World, ETravelFailure::Type Failure, const FString& Error)
{
    if (bShuttingDown || !World || World->GetGameInstance() != this || Phase != EPhase::Connecting) return;
    Fail(FString::Printf(TEXT("Travel failure: %s"), *Error));
    Leave(false, false);
}

bool UBoardGameInstance::Exec(UWorld* InWorld, const TCHAR* Cmd, FOutputDevice& Out)
{
    if (FParse::Command(&Cmd, TEXT("BoardHost"))) { Host(); return true; }
    if (FParse::Command(&Cmd, TEXT("BoardFind"))) { Find(); return true; }
    if (FParse::Command(&Cmd, TEXT("BoardJoin")))
    {
        FString Arg = FParse::Token(Cmd, false);
        if (Arg.IsNumeric()) Join(FCString::Atoi(*Arg));
        else LogState(TEXT("Usage: BoardJoin 0"));
        return true;
    }
    if (FParse::Command(&Cmd, TEXT("BoardLeave"))) { if (!IsRunningDedicatedServer()) Leave(false, true); return true; }
    if (FParse::Command(&Cmd, TEXT("BoardStop"))) { if (IsRunningDedicatedServer()) Leave(true, false); return true; }
    if (FParse::Command(&Cmd, TEXT("BoardStatus")))
    {
        if (GetSteamSessions())
            LogState(TEXT("Steam SessionInterface ready. BoardFind, BoardJoin <index>, BoardLeave."));
        return true;
    }
    return Super::Exec(InWorld, Cmd, Out);
}
