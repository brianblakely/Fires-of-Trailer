#include "Foundry.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, FiresOfTrailer, "FiresOfTrailer");

UMaterialInstanceDynamic* Foundry::Surface(UObject* Owner, FLinearColor Color, float Metallic,
                                         float Roughness, float Glow, float Opacity)
{
    auto* Material = LoadObject<UMaterialInterface>(nullptr, Opacity < 1.f
        ? TEXT("/Game/Foundry/M_Vapour.M_Vapour") : TEXT("/Game/Foundry/M_Rime.M_Rime"));
    auto* Instance = UMaterialInstanceDynamic::Create(Material, Owner);
    Instance->SetVectorParameterValue(TEXT("Color"), Color);
    Instance->SetScalarParameterValue(TEXT("Metal"), Metallic);
    Instance->SetScalarParameterValue(TEXT("Rough"), Roughness);
    Instance->SetScalarParameterValue(TEXT("Glow"), Glow);
    Instance->SetScalarParameterValue(TEXT("Opacity"), Opacity);
    if (Glow > 0.f) Instance->SetScalarParameterValue(TEXT("Snow"), 0.f);
    return Instance;
}
