#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Convoy.generated.h"

/** A flight of heavy lifters. Lead() tracks the centre of the carrier and its load. */
UCLASS()
class FIRESOFTRAILER_API AConvoy : public AActor
{
    GENERATED_BODY()

public:
    AConvoy();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    FVector Lead() const { return GetActorLocation(); }

private:
    TSharedPtr<struct FConvoyFlight> Flight;
    double Time = 0.;
};
