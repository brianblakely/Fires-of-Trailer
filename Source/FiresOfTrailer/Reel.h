#pragma once

#include "CoreMinimal.h"

class UWorld;

struct FReel
{
    /** Schedule one LDR frame after this tick's Canvas HUD. Start a new take at index 0. */
    static void Frame(UWorld* World, int32 Index);
};
