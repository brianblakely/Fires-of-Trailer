#pragma once

#include "CoreMinimal.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace Foundry
{
    UMaterialInstanceDynamic* Surface(UObject* Owner, FLinearColor Color, float Metallic = 0.55f,
                                     float Roughness = 0.5f, float Glow = 0.f, float Opacity = 1.f);
}
