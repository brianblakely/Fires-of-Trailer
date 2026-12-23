#pragma once

#include "CoreMinimal.h"

class AAshfallMode;
class AActor;
class ADrifter;
class UMaterialInstanceDynamic;

// First four contacts are workshops. The last two take their position from
// independent route clocks, so a trader waits while the other keeps walking.
struct FWaystations
{
    void Build(AAshfallMode& M);
    void Tick(AAshfallMode& M,float Dt);
    void SetOwnership(AAshfallMode& M,int32 Index,int32 Owner);
    FVector Location(int32 Index) const;
    // Local to the three story contacts, independent of market indices.
    FVector Witness(int32 Index) const;
    FString Place(int32 Index) const;

private:
    TWeakObjectPtr<AActor> Towns[4];
    TWeakObjectPtr<UMaterialInstanceDynamic> Livery[4];
    TWeakObjectPtr<ADrifter> Pilots[6];
    TWeakObjectPtr<AActor> Sleds[2];
    TWeakObjectPtr<AActor> Posts[3];
    TWeakObjectPtr<ADrifter> Witnesses[3];
    bool Waiting[2]={};
    void Walk(AAshfallMode& M,int32 Route,float Dt);
};
