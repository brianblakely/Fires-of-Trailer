#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Ruins.generated.h"

/** The industrial basin, built in deterministic batches when the map starts. */
UCLASS()
class ARuins : public AActor
{
    GENERATED_BODY()

public:
    ARuins();

    /** Release the transfer bridge in White Reach. Safe to call more than once. */
    void Fracture();

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<USceneComponent> Cutter;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Leaves;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> Fans;

    UPROPERTY()
    TObjectPtr<class UInstancedStaticMeshComponent> Fragments;

    TArray<FTransform> Debris;
    double LandingPitch[2] = {60,60};
    double BreakTime=-1.;
};
