#pragma once

#include "CoreMinimal.h"

// World-space contacts survive an independent turn of the chassis.
struct FDrifterFoot
{
    FVector Plant=FVector::ZeroVector;
    FVector Takeoff=FVector::ZeroVector;
    FVector Normal=FVector::UpVector;
    float Yaw=0, TakeoffYaw=0, Swing=0, Duration=0, Age=0;
    bool Planted=false;
};

struct FDrifterMotion
{
    FDrifterFoot Feet[2];
    FVector Momentum=FVector::ZeroVector;
    FVector Acceleration=FVector::ZeroVector;
    float StepTimer=0, PriorKnee=0, PriorEvade=0, PriorYaw=0, CollisionDelay=0;
    float Raise=0, RaiseRate=0, AimYaw=0, AimPitch=0;
    int Next=-1;
    bool Initialized=false;
};
