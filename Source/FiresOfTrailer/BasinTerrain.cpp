#include "BasinTerrain.h"
#include "Ruins.h"
#include "Foundry.h"
#include "ProceduralMeshComponent.h"

namespace BasinTerrain
{
static double Ramp(double Low,double High,double Value)
{
    const double T=FMath::Clamp((Value-Low)/(High-Low),0.,1.);
    return T*T*(3-2*T);
}

static double Noise(double X,double Y)
{
    return FMath::PerlinNoise2D(FVector2D(X+.4181,Y+.7213));
}

// The four old causeways meet a continuous service road around the inner city.
// Keep the first twelve metres at grade, then blend out into natural banks.
double RoadDistance(double X,double Y)
{
    const double R=FMath::Max(FMath::Abs(X),FMath::Abs(Y));
    const bool NorthSouth=FMath::Abs(X)>FMath::Abs(Y);
    const FVector& Site=NorthSouth?(X>0?Reach:Kilns):(Y>0?Quarry:Crown);
    const double Lateral=NorthSouth?Y-X*Site.Y/Site.X:X-Y*Site.X/Site.Y;
    return FMath::Min(FMath::Abs(Lateral),FMath::Abs(R-1600));
}

double Height(double X,double Y)
{
    const double R=FMath::Max(FMath::Abs(X),FMath::Abs(Y));
    if (R<=1200) return 0;
    const FVector P(X,Y,0);
    const double North=FVector::Dist2D(P,Reach);
    const double East=FVector::Dist2D(P,Quarry);
    const double South=FVector::Dist2D(P,Kilns);
    const double West=FVector::Dist2D(P,Crown);
    const double Near=FMath::Min(FMath::Min(North,East),FMath::Min(South,West));
    const double Road=RoadDistance(X,Y);
    const double Mask=Ramp(1200,1335,R)*Ramp(117,219,Near)*Ramp(19,97,Road);

    // Warped ridges with broad saddles and small, directional wind crust.
    const double U=X+106*Noise(X*.0029,Y*.0021);
    const double V=Y+94*Noise(Y*.0032,X*.0024);
    const double Valley=Noise(U*.00165,V*.00134);
    const double Ridge=FMath::Square(1.-FMath::Abs(Noise(U*.005,V*.0033)));
    const double Spur=FMath::Abs(Noise(U*.0107,V*.0172));
    const double Crust=Noise(X*.024,Y*.053);
    const double Fold=Noise(X*.0061,Y*.0123);
    double Z=(11+124*FMath::Max(0.,Valley))*Ridge+14*Spur+3*Crust+7*Fold;

    // White Reach is a broad glacial plain, flanked by an asymmetric moraine.
    if (X>1200)
    {
        const double Cover=1.-Ramp(225,725,FMath::Abs(Y-155));
        const double Sastrugi=4.2+5.5*Noise(X*.009,Y*.017)+3.4*Fold+1.45*Crust+5*Spur;
        Z=FMath::Lerp(Z,Sastrugi,Cover);
        Z+=75*Ramp(-255,125,-Y)*(1.-Ramp(600,875,-Y))*Ridge*Spur;
    }
    // A mine cut into six successive benches with a low central load floor.
    if (East<665)
    {
        const double D=East+9*Fold+3*Crust;
        double Bench=0;
        for (int K=0; K<6; ++K)
            Bench+=13.5*Ramp(152+K*57,170+K*57,D);
        const double HaulRoad=Ramp(18,94,FMath::Abs(Y-Quarry.Y));
        Z=FMath::Lerp(Bench*HaulRoad+2.1*Spur,Z,Ramp(490,665,East));
    }
    Z*=Ramp(287,467,South)*Ramp(316,525,West);
    Z=FMath::Max(0.,Z)*Mask;

    // Long glacial spurs close the boundary before the background ridges.
    const double Pass=Ramp(1670,2230,X)*(1.-Ramp(270,790,FMath::Abs(Y-195)));
    const double Wall=Ramp(2295+50*Fold,2500,R);
    const double Divide=Ramp(2490,2950,R);
    // The far 22 m mesh cannot resolve the small folds in the playable
    // surface. Give it broad folded strata rather than aliasing the cusp at
    // each ridge crest into a needle. Leave a long, open northern glacial pass.
    const double Face=Noise(.00107*X+2.,.00143*Y+.13*Valley);
    const double Shoulder=Noise(.0029*X-.16*Face,.00232*Y+.17*Face);
    const double Folded=1.-FMath::Abs(Noise(.00186*X,.0012*Y+.19*Face));
    const double Alpine=FMath::Max(0.,84+197*Face+80*Shoulder+59*Folded+22*Valley+12*Fold);
    Z=FMath::Lerp(Z,12.+25*Spur,Wall);
    Z+=Wall*(1.-Pass*.87)*(.52*Alpine+19.);
    Z+=Divide*(1.-Pass*.75)*(84.+.83*Alpine);
    return Z;
}

// Subdivide each axis independently so adjacent tiles share all boundary
// vertices, including the transition to the lower-detail distant ranges.
static int Segments(int Tile)
{
    return Tile>=-7 && Tile<7 ? 56 : 18;
}

static void Patch(ARuins& Owner,int TX,int TY,UMaterialInterface* Material)
{
    constexpr double Side=400;
    const int NX=Segments(TX), NY=Segments(TY);
    const double DX=Side/NX,DY=Side/NY;
    const bool Collision=TX>=-7 && TX<7 && TY>=-7 && TY<7;
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> T;
    TArray<int32> Indices;
    const int Count=(NX+1)*(NY+1);
    V.Reserve(Count);
    N.Reserve(Count);
    UV.Reserve(Count);
    T.Reserve(Count);
    Indices.Reserve(NX*NY*6);
    TArray<double> Samples;
    Samples.Reserve((NX+3)*(NY+3));
    for (int J=-1; J<=NY+1; ++J)
        for (int I=-1; I<=NX+1; ++I)
            Samples.Add(Height(TX*Side+I*DX,TY*Side+J*DY));
    for (int J=0; J<=NY; ++J)
    for (int I=0; I<=NX; ++I)
    {
        const int Index=(J+1)*(NX+3)+I+1;
        const int Vertex=V.Num();
        const double HX=(Samples[Index+1]-Samples[Index-1])/(2*DX);
        const double HY=(Samples[Index+NX+3]-Samples[Index-NX-3])/(2*DY);
        V.Emplace(I*DX*100,J*DY*100,Samples[Index]*100);
        N.Emplace(FVector(-HX,-HY,1).GetSafeNormal());
        T.Emplace(FVector(1,0,HX).GetSafeNormal(),false);
        UV.Emplace(I*DX*.25,J*DY*.25);
        if (I<NX && J<NY)
        {
            Indices.Add(Vertex);
            Indices.Add(Vertex+NX+1);
            Indices.Add(Vertex+1);
            Indices.Add(Vertex+1);
            Indices.Add(Vertex+NX+1);
            Indices.Add(Vertex+NX+2);
        }
    }
    auto* Mesh=NewObject<UProceduralMeshComponent>(&Owner);
    Mesh->SetupAttachment(Owner.GetRootComponent());
    Mesh->SetMobility(EComponentMobility::Static);
    Mesh->SetRelativeLocation(FVector(TX*Side*100,TY*Side*100,0));
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCollisionObjectType(ECC_WorldStatic);
    Mesh->SetCollisionResponseToAllChannels(ECR_Block);
    Mesh->SetCollisionEnabled(Collision?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->bUseComplexAsSimpleCollision=true;
    Mesh->bUseAsyncCooking=false;
    Mesh->SetCastShadow(Collision);
    Mesh->SetMaterial(0,Material);
    Mesh->CreateMeshSection_LinearColor(0,V,Indices,N,UV,{},T,Collision);
    Mesh->RegisterComponent();
}

void Build(ARuins& Owner)
{
    auto* Ice=Foundry::Surface(&Owner,{.134f,.165f,.193f},.04f,.86f);
    auto* Coal=Foundry::Surface(&Owner,{.085f,.068f,.055f},.11f,.81f);
    for (int X=-10; X<10; ++X)
        for (int Y=-10; Y<10; ++Y)
        {
            if (X>=-3 && X<3 && Y>=-3 && Y<3) continue;
            Patch(Owner,X,Y,Y>=3 && Y<=5 && X>=-2 && X<=0?Coal:Ice);
        }
}
}
