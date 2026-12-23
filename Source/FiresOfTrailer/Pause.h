#pragma once

#include "CoreMinimal.h"

class AAshfallMode;

/** A modal overlay. Preserves the phase underneath, including a dispatch selection. */
struct FPauseMenu
{
    bool Update(AAshfallMode& Field,float Delta);
    bool Open() const { return Row>=0; }

    enum EItem { Resume, Sensitivity, Invert, Visor, Voice, Subtitles, Title, Quit, Count };
    int32 Row=-1;
    int32 Pending=-1;
    bool Pad=false;
    float Age=0;

private:
    bool Dirty=false;
    bool Drag=false;
    bool CenterStick=false;
    int32 HeldDirection=0;
    float Repeat=0;
    FVector2D PreviousMouse=FVector2D::ZeroVector;
};
