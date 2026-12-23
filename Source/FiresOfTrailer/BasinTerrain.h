#pragma once

#include "CoreMinimal.h"

class ARuins;

// World metres. The same function drives collision, relief and prop placement.
namespace BasinTerrain
{
    inline const FVector Reach(1860,180,0);
    inline const FVector Quarry(-240,1840,0);
    inline const FVector Kilns(-1890,-280,0);
    inline const FVector Crown(220,-1880,0);
    double Height(double X,double Y);
    double RoadDistance(double X,double Y);
    void Build(ARuins& Owner);
}
