#pragma once

#include "CoreMinimal.h"

class AAshfallMode;
class AActor;
struct FOpStage;

enum class EOpAction : uint8 { Hold, Guard, Lift, Strike, Race, Carry, Fight, Mines, Shelling, Escape };

// Operations are live while dispatched. Only paid contracts persist across tours of the map.
// Actor lifetimes belong to the level (props) and Mode.Band (fighters).
struct FOperations
{
    static constexpr int32 Site=11; // 9: depot flight, 10: hauler ambush
    int32 Step=0;
    void Populate(AAshfallMode& Mode);
    void Start(AAshfallMode& Mode);
    void Stop(AAshfallMode& Mode);
    bool Tick(AAshfallMode& Mode,float Dt);
    FVector Target(const AAshfallMode& Mode) const;
    FString Order(const AAshfallMode& Mode) const;
    EOpAction Kind() const;
private:
    const FOpStage* Current=nullptr;
    FVector Point=FVector::ZeroVector, Previous=FVector::ZeroVector, StrikePoint=FVector::ZeroVector;
    TArray<TWeakObjectPtr<AActor>> Equipment;
    TArray<FVector> Mines;
    float Time=0, Charge=0, LastHP=0, DamageTaken=0, Battery=0;
    bool Deployed=false, Armed=false;
    void Enter(AAshfallMode& Mode,int32 Stage);
    void RemoveEquipment();
    void Deploy(AAshfallMode& Mode);
    void Barrage(AAshfallMode& Mode,float Dt);
};
