#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Barrage.generated.h"

/** Combat, weather and the local stereo mix. Positions and dimensions are in cm. */
UCLASS()
class FIRESOFTRAILER_API ABarrage : public AActor
{
    GENERATED_BODY()

public:
    ABarrage();
    static ABarrage* Get(const UObject* Context);
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    void Blast(FVector At, float Scale = 1.f);
    // Ignition point at floor height. Travel is displacement over 1.2 seconds.
    void FireFront(FVector At, FVector Travel, float HalfWidth = 4200.f);
    // Charge each tick from 0 to 1. Fire once at the point reached by the shot.
    void BeamCharge(FVector From, FVector To, float Progress);
    void BeamFire(FVector From, FVector To, bool Shielded = false);
    // Trace fires once at the muzzle. Tracer updates a projectile in flight.
    void Trace(FVector From, FVector To, bool bEnemy = false);
    void Tracer(FVector From, FVector To, bool bEnemy = false);
    void Impact(FVector At, FVector Normal, bool bShield = false);
    void Jet(FVector At, FVector ExhaustDirection, float Power = 1.f);
    // One-shot events. Direction points along the dash or strike, in world space.
    void Burst(FVector At, FVector Direction);
    void Crush(FVector At, FVector Direction, bool Electric);
    void Trail(FVector At, FVector Direction);
    void Missile(FVector At);
    void Shield(FVector At, float Radius = 650.f);
    void Guard(FVector At, float Radius = 650.f);
    void Step(FVector At);
    void GroundRush(FVector At, FVector Travel);
    void WreckFire(FVector At, float Age);
    void Hammer(FVector At);
    void Chime(bool bPositive = true);
    void Engine(float Drive, float Boost);
    void Score();
    void Prelude();
    void SkipPrelude();
    float Say(const FString& Name);
    void DialogueGain(float Gain);

private:
    TSharedPtr<struct FBarrageState> State;

    UPROPERTY(Transient)
    TObjectPtr<class USoundWaveProcedural> Stream;

    UPROPERTY(Transient)
    TObjectPtr<class UAudioComponent> Playback;
};
