#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "KestrelImport.generated.h"

UCLASS()
class UKestrelImportCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
