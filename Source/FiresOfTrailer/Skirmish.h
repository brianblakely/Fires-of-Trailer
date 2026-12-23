#pragma once

#include "CoreMinimal.h"

class AAshfallMode;
class ADrifter;

// Four slots, always in the same order in a save: Directorate lead and wing,
// Union lead and wing. The units themselves exist only near the battlefield.
struct FSkirmish
{
    static constexpr int32 Site=12;
    int32 District=-1;
    float Seconds=0;
    FVector Muster=FVector::ZeroVector;
    TArray<TWeakObjectPtr<ADrifter>> Allies;

    void Begin(AAshfallMode& M,int32 DistrictIndex);
    void Stop(AAshfallMode& M);
    void Tick(AAshfallMode& M,float Dt);
    void Hit(AAshfallMode& M,ADrifter& Enemy,float Damage);
    bool Friendly(ADrifter* Rig) const;
    ADrifter* Prey(AAshfallMode& M,ADrifter& Enemy) const;
    FVector Target(const AAshfallMode& M) const;
    FString Order(const AAshfallMode& M) const;

private:
    bool Deployed=false;
    bool UnionFiring=false;
    TWeakObjectPtr<ADrifter> Units[4];
    TArray<TWeakObjectPtr<ADrifter>> Departing;
    float DepartTime=0;
    void Deploy(AAshfallMode& M);
    void Withdraw(AAshfallMode& M,bool FlyOut=false);
    void Depart(AAshfallMode& M,float Dt);
    void Remember(AAshfallMode& M) const;
    void UnionPilot(AAshfallMode& M,ADrifter& Pilot,float Dt);
    void Resolve(AAshfallMode& M,bool Secured);
};
