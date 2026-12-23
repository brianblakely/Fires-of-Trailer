#pragma once

#include "CoreMinimal.h"

class AVisor;
class UFont;

namespace Visor
{
inline const FLinearColor Ink(.004f,.009f,.014f);
inline const FLinearColor Frost(.87f,.92f,.92f);
inline const FLinearColor Mist(.46f,.56f,.59f);
inline const FLinearColor Ochre(1.f,.53f,.105f);
inline const FLinearColor Iris(1.f,.063f,.035f);
inline const FLinearColor Ice(.23f,.83f,.94f);

FLinearColor Fade(FLinearColor C,float Alpha);
FString RangeLabel(double Cm);
float Fit(const AVisor& HUD,UFont& Face,float Scale,const FString& Text,
          float Height,float Limit,bool Mono=false);
}
