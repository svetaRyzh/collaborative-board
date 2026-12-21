#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "BoardGameInstance.generated.h"

UCLASS()
class BOARDPREDICTION_API UBoardGameInstance : public UGameInstance
{
    GENERATED_BODY()

public:
    virtual void Init() override;
    virtual void OnStart() override;
    virtual void Shutdown() override;
    virtual bool Exec(UWorld* InWorld, const TCHAR* Cmd, FOutputDevice& Out) override;

private:
    enum class EPhase : uint8
    {
        Idle, Creating, Hosting, Searching, ResultsReady, Joining, Connecting, InGame, Leaving, Error
    };

    EPhase Phase = EPhase::Idle;
    IOnlineSessionPtr Sessions;
    TSharedPtr<FOnlineSessionSearch> Search;
    TArray<FOnlineSessionSearchResult> Results;
    FDelegateHandle CreateHandle, FindHandle, JoinHandle, DestroyHandle, LoadHandle, NetworkHandle, TravelHandle;
    bool bStopAfterDestroy = false;
    bool bReturnAfterDestroy = false;
    bool bShuttingDown = false;

    bool GetSteamSessions();
    bool IsBusy() const;
    void LogState(const TCHAR* Message) const;
    void Fail(const FString& Message);
    void Host();
    void Find();
    void Join(int32 Index);
    void Leave(bool bStop, bool bReturnToMap);
    void Created(FName Name, bool bSuccess);
    void Found(bool bSuccess);
    void Joined(FName Name, EOnJoinSessionCompleteResult::Type Result);
    void Destroyed(FName Name, bool bSuccess);
    void Loaded(UWorld* World);
    void NetworkFailed(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Failure, const FString& Error);
    void TravelFailed(UWorld* World, ETravelFailure::Type Failure, const FString& Error);
    void ClearCallbacks();
};
