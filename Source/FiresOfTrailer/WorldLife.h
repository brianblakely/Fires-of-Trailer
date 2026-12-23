#pragma once

#include "CoreMinimal.h"
#include "Waystations.h"
#include "Skirmish.h"
#include "Poser.h"

class AAshfallMode;
class ADrifter;

struct FMarketRow
{
    FString Label, Detail, Price;
    bool Ready;
    int32 Action;
    int32 Credits=0, Parts=0, Alloy=0;
};

// Map keys: settlements 0-3, traveling dealers 4-5, distress 6, front 7,
// bounty 8, road patrol 9, local pilots 10-12. Menus stop simulation.
struct FWorldLife
{
    static constexpr int32 ContactCount=13;
    FPoser Poser;
    bool Talking=false;
    int32 TradeChoice=0;
    FString LastCue;
    void OpenContact(AAshfallMode& M,int32 Who);
    void Discuss(AAshfallMode& M);
    bool HasLead(const AAshfallMode& M,int32 I) const;
    TArray<FMarketRow> Questions(const AAshfallMode& M) const;
    void Ask(AAshfallMode& M, int32 Index);
    void HeardReply(AAshfallMode& M, const FString& Cue);
    FWaystations Stations;
    FSkirmish War;
    bool Enabled=false;
    int32 Pin=-1, Row=0, Nearby=-1, Vendor=-1, Choice=0;
    float Mayday=0, Link=0;
    float Autosave=0;
    int32 Beacon=-1;
    FVector Crash=FVector::ZeroVector;
    TWeakObjectPtr<ADrifter> Survivor;
    bool Ambushed=false, Pursuit=false;
    float Chase=0;

    void Init(AAshfallMode& M);
    void Stop(AAshfallMode& M);
    void Tick(AAshfallMode& M,float Dt);
    bool Menu(AAshfallMode& M);
    void Claim(AAshfallMode& M,int32 District,int32 Owner);
    void Wanted(AAshfallMode& M,int32 Amount);
    void StartCall(AAshfallMode& M);
    void EndCall(AAshfallMode& M,bool Saved);
    void StartHunt(AAshfallMode& M);
    void Clear(AAshfallMode& M,int32 Site);
    int32 HunterCount(const AAshfallMode& M) const;
    bool Visible(int32 I) const;
    FVector Point(const AAshfallMode& M,int32 I) const;
    FString Name(int32 I) const;
    FString Detail(const AAshfallMode& M,int32 I) const;
    FString Agent(int32 I) const;
    FString Faction(int32 Owner) const;
    TArray<FMarketRow> Stock(const AAshfallMode& M) const;
    void Buy(AAshfallMode& M);
};
