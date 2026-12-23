#pragma once

#include "CoreMinimal.h"

class AAshfallMode;
class ADrifter;

struct FPoser
{
    static constexpr int32 Site=15;
    static FVector Start() { return {-160000,-56000,466}; }
    static FVector End() { return {-160000,-72000,466}; }
    TWeakObjectPtr<ADrifter> Rig;
    bool Hostile=false, Watching=false, Passed=false, Down=false;

    void Tick(AAshfallMode& M,float Dt);
    void Stop(AAshfallMode& M);
    void Defeat(AAshfallMode& M);

private:
    bool Ordered=false, Entered=false;
    double Furthest=0;
};
