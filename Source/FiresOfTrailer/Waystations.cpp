#include "Waystations.h"
#include "Ashfall.h"
#include "BasinTerrain.h"
#include "Foundry.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace RoadCrew
{
// Local coordinates are metres. The open end of each yard is local -X.
struct FStop { double X,Y,Yaw; };
static const FStop Stops[]={{-68,41,149},{1044,130,90},{-168,1110,180},{-1080,-189,-90}};
static const TCHAR* Names[]={TEXT("Rivet Yard"),TEXT("Frostgate"),TEXT("Pump Nine"),
    TEXT("Slag Bend"),TEXT("Brass Jack"),TEXT("Long Tom")};
static const FLinearColor Colors[]={{1,.43f,.053f},{.027f,.88f,.84f},{1.f,.036f,.014f}};

// These pilots face the depot or the road. The apron in front of each rig
// remains empty, including at the exact waypoint returned by Witness().
struct FPost { FStop Stop; FLinearColor Hull,Light; int Cargo; };
static const FPost Sites[]={
    {{-16,-86,-100},{.51f,.315f,.081f},{1,.6f,.16f},6},       // Cal Rusk
    {{-72,700,7.4},{.056f,.252f,.328f},{.47f,.85f,1},4},       // Ned Bell
    {{73,-800,-173.3},{.263f,.107f,.203f},{1,.77f,.52f},2}     // Orrin Vale
};

static AActor* Base(UWorld& World,FVector Position,FRotator Angle)
{
    auto* Actor=World.SpawnActor<AActor>();
    auto* Pivot=NewObject<USceneComponent>(Actor);
    Pivot->SetMobility(EComponentMobility::Movable);
    Actor->SetRootComponent(Pivot);
    Pivot->RegisterComponent();
    Actor->SetActorLocationAndRotation(Position,Angle);
    Actor->SetActorEnableCollision(false);
    return Actor;
}

enum ECoat { Graphite, Steel, Rubble, Zinc, Rust, Paint, Warm, White, Flag, Brass, Coats };
struct FEnamel { FLinearColor Tint; float Metal,Rough,Emission; };
static const FEnamel Finishes[]={
    {{.021,.028,.032},.54f,.58f,0},{{.075,.095,.113},.73f,.39f,0},
    {{.134,.128,.114},.1f,.84f,0},{{.328,.346,.359},.66f,.33f,0},
    {{.22,.058,.025},.57f,.67f,0},{{.55,.202,.028},.54f,.49f,0},
    {{1,.36,.091},0,.15f,7},{{.55,.82,1},0,.17f,8},{{1,.43,.053},.02f,.28f,4},
    {{.61,.368,.094},.78f,.29f,0}
};

// All fittings of the same shape/finish on a building or trailer share
// one batch. Nothing here can obstruct a delivery route or a projectile.
struct FWorkshop
{
    TArray<FTransform> Batches[2][Coats];

    void Box(FVector At,FVector Size,ECoat Coat,FRotator Angle=FRotator::ZeroRotator)
    {
        Batches[0][Coat].Emplace(Angle.Quaternion(),At*100.,Size);
    }
    void Beam(FVector A,FVector B,double Width,ECoat Coat,double Depth=0)
    {
        const FVector D=B-A;
        Box((A+B)*.5,{D.Size(),Width,Depth>0?Depth:Width},Coat,D.Rotation());
    }
    void Pipe(FVector A,FVector B,double Width,ECoat Coat)
    {
        const FVector D=B-A;
        Batches[1][Coat].Emplace(FRotationMatrix::MakeFromZ(D).ToQuat(),(A+B)*50.,FVector(Width,Width,D.Size()));
    }
    void Cable(FVector A,FVector B,double Sag,bool Lamps)
    {
        FVector Prev=A;
        for (int K=1;K<=15;++K)
        {
            const double T=double(K)/15.;
            const FVector P=FMath::Lerp(A,B,T)-FVector(0,0,4*Sag*T*(1-T));
            Beam(Prev,P,.049,Graphite);
            if (Lamps && K%2)
            {
                Box(P-FVector(0,0,.094),{.27,.27,.18},Steel);
                Box(P-FVector(0,0,.24),{.18,.18,.15},Warm);
            }
            Prev=P;
        }
    }
    UMaterialInstanceDynamic* Install(AActor& Actor,bool Mobile=false)
    {
        UStaticMesh* Shapes[]={LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")),
            LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))};
        UMaterialInstanceDynamic* Signal=nullptr;
        for (int C=0;C<Coats;++C)
        {
            const auto& Finish=Finishes[C];
            if (Batches[0][C].IsEmpty() && Batches[1][C].IsEmpty()) continue;
            auto* Skin=Foundry::Surface(&Actor,Finish.Tint,Finish.Metal,Finish.Rough,Finish.Emission);
            if (C==Flag) Signal=Skin;
            for (int S=0;S<2;++S)
            {
                auto& Items=Batches[S][C];
                if (Items.IsEmpty()) continue;
                auto* Parts=NewObject<UInstancedStaticMeshComponent>(&Actor);
                Parts->SetupAttachment(Actor.GetRootComponent());
                Parts->SetMobility(EComponentMobility::Movable);
                Parts->SetStaticMesh(Shapes[S]);
                Parts->SetCanEverAffectNavigation(false);
                Parts->SetGenerateOverlapEvents(false);
                Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Parts->SetCastShadow(!Finish.Emission);
                Parts->SetMaterial(0,Skin);
                Parts->SetCullDistances(Mobile?53000:90000,Mobile?66000:115000);
                Parts->AddInstances(Items,false,false,false);
                Parts->RegisterComponent();
            }
        }
        return Signal;
    }

    // Cargo containers converted to heated two-man bunks. An external
    // walkway wraps the doors and the exhaust exits above the snow line.
    void Cabin(FVector BasePt,double Yaw,int Unit)
    {
        const FRotator Angle(0,Yaw,0);
        auto Local=[&](FVector V){return BasePt+Angle.RotateVector(V);};
        auto B=[&](FVector P,FVector D,ECoat C){Box(Local(P),D,C,Angle);};
        B({0,0,1.52},{5.2,11.9,3.04},Unit%3?Steel:Rust);
        B({0,0,3.1},{5.55,12.3,.23},Graphite);
        B({0,0,.13},{5.68,12.2,.41},Rubble);
        B({-2.64,0,2.81},{.26,12.1,.19},Unit%3?Paint:Zinc);
        B({-3.35,0,.18},{1.66,12,.19},Steel);
        for (double Y:{-5.85,-3.45,-.95,1.45,3.68,5.85})
        {
            B({-2.65,Y,1.41},{.22,.22,2.81},Graphite);
            B({-4.1,Y,.83},{.072,.072,1.19},Zinc);
            Beam(Local({-2.12,Y,-1.26}),Local({-4.05,Y,.1}),.1,Graphite);
        }
        for (double Z:{.79,1.4}) B({-4.1,.96,Z},{.074,9.97,.072},Zinc);
        B({-2.71,-4.55,1.47},{.21,1.6,2.31},Graphite);
        B({-2.85,-4.55,1.45},{.09,1.35,2.19},Unit%2?Rust:Steel);
        B({-2.917,-4.55,1.93},{.07,.74,.36},Warm);
        B({-2.98,-4.55,2.73},{.48,1.84,.083},White);
        for (int I=0;I<4;++I)
        {
            const double Y=-2.21+2.31*I;
            B({-2.69,Y,1.89},{.17,2.02,1.24},Graphite);
            for (double S:{-1.,1.})
                B({-2.795,Y+.47*S,1.87},{.079,.86,.83},(Unit+I)%4?Warm:Steel);
            B({-2.96,Y,2.49},{.69,2.1,.065},Zinc);
        }
        for (int I=-7;I<=7;++I)
            B({2.61,.76*I,1.51},{.15,.11,2.96},Graphite);
        Pipe(Local({1.6,3.5,2.9}),Local({1.6,3.5,4.65}),.44,Steel);
        Pipe(Local({1.6,3.5,4.59}),Local({1.6,3.5,4.79}),.78,Graphite);
    }

    void Tank(FVector Origin,double Height,ECoat Body)
    {
        Pipe(Origin,Origin+FVector(0,0,Height),3.16,Body);
        for (int K=0;K<6;++K)
        {
            const FVector P=Origin+FVector(0,0,.52+(Height-1)*K/5.);
            Pipe(P,P+FVector(0,0,.18),3.38,Graphite);
        }
        Pipe(Origin+FVector(0,0,Height),Origin+FVector(0,0,Height+.51),1.39,Zinc);
        Pipe(Origin+FVector(-1.68,0,0),Origin+FVector(-1.68,0,Height),.14,Paint);
        Box(Origin+FVector(-1.74,0,Height-.9),{.19,.81,.24},Warm);
    }

    // Snow runners, swinging tow bar, crossed tie-downs, protected lamps.
    // Brass Jack hauls wrapped scrap billets, Long Tom carries coolant.
    void Sled(int Route)
    {
        Box({0,0,1.01},{9,4.45,.47},Steel);
        for (double S:{-1.,1.})
        {
            Box({0,1.76*S,.22},{9.35,.81,.43},Graphite);
            Beam({4.5,S*1.76,.22},{5.63,S*1.76,1.08},.82,Graphite,.41);
            for (int I=-3;I<=3;++I)
                Box({1.23*I,S*1.76,.62},{.51,.61,.82},Zinc,FRotator(25,0,0));
            Beam({3.5,S*1.89,1.14},{9.4,0,3.45},.24,Steel);
            Box({0,S*2.24,1.05},{9.16,.26,.53},Paint);
            for (int I=-4;I<=4;++I)
                Box({1.*I,S*2.39,1.11},{.38,.06,.16},Warm);
            Box({-4.7,S*1.42,1.2},{.31,1.42,1.12},Graphite);
            Box({-4.91,S*1.42,1.18},{.21,1.18,.32},Warm);
        }
        if (Route==0)
        {
            for (int I=0;I<3;++I)
            {
                const double X=(I-1)*2.82;
                for (int K=0;K<3+(I%2);++K)
                {
                    Box({X,0,1.78+K*1.11},{2.64,3.85,1.03},(I+K)%3?Rust:Steel);
                    Box({X,0,2.17+K*1.11},{2.77,3.96,.11},Graphite);
                }
                for (double S:{-1.,1.})
                    Box({X+.87*S,0,2.93+.55*(I%2)},{.112,4.,3.49+1.1*(I%2)},Zinc);
            }
        }
        else
        {
            Pipe({-3.92,0,3.1},{3.92,0,3.1},3.57,Zinc);
            for (int I=-3;I<=3;++I)
                Pipe({I*1.28-.11,0,3.1},{I*1.28+.11,0,3.1},3.76,I%2?Paint:Graphite);
            for (double S:{-1.,1.})
            {
                Pipe({-4.04,S*1.73,2.16},{4.04,S*1.73,2.16},.34,Rust);
                Pipe({-4.06,.58*S,2.06},{-4.06,.58*S,4.23},.17,Graphite);
            }
            Pipe({0,0,4.75},{0,0,5.27},1.38,Graphite);
            Pipe({0,0,5.24},{0,0,5.39},1.55,White);
        }
        Pipe({-4,1.89,1.4},{-4,1.89,7.46},.11,Steel);
        Pipe({-4,1.89,6.71},{-4,1.89,7.32},.31,Warm);
        for (int I=0;I<=Route;++I)
            Box({-4.84,1.89,6.38-I*.55},{1.81,.098,.39},Paint,FRotator(-14,0,0));
    }

    // The empty pegs and dark slots in the tally board are intentional.
    // A few tags hang crooked, with their punch marks facing the approach.
    void RollCall()
    {
        Box({9,4.5,3.61},{.78,10.4,7.32},Graphite);
        Box({7.65,4.5,7.48},{4.48,11.03,.38},Steel);
        Box({5.36,4.5,7.44},{.19,11.16,.54},Rust);
        for (double Y:{-.65,9.65})
        {
            Box({9,Y,3.5},{.88,.52,7.92},Steel);
            Beam({8.9,Y,4.86},{5.51,Y,7.41},.24,Zinc);
            Box({9,Y,.53},{2.8,1.36,1.51},Rubble);
        }
        for (int J=0;J<6;++J)
        {
            const double Z=1.18+J*.96;
            Box({8.52,4.5,Z+.42},{.2,9.81,.14},Steel);
            for (int I=0;I<16;++I)
            {
                const double Y=I*.6;
                Pipe({8.27,Y,Z+.34},{8.67,Y,Z+.34},.086,Zinc);
                if ((I*7+J*11)%13<3) continue;
                const double Tilt=((I+J*5)%7-3)*2.7;
                Box({8.37,Y,Z},{.08,.43,.67},Brass,FRotator(0,0,Tilt));
                Box({8.32,Y,Z-.09},{.04,.26,.055},Graphite,FRotator(0,0,Tilt));
            }
        }
        for (double Y:{1.54,4.5,7.46})
        {
            Box({7.66,Y,7.15},{.68,2.81,.32},Graphite);
            Box({7.66,Y,6.96},{.51,2.51,.099},Flag);
        }
        Box({7.79,4.5,.54},{1.63,9.84,.31},Steel);
        for (int I=0;I<6;++I)
            Box({7.69,6.9,.76+.123*I},{.81,1.5,.102},I%2?Rust:Zinc,FRotator(0,4*I-10,0));
        Cable({5.36,-.6,7.25},{5.36,9.6,7.25},.54,true);
    }

    void WireWalk()
    {
        // A service tower and a shorter takeoff pole, joined by three
        // suspended pairs. The lowest run clears the pilot's shoulders.
        for (double S:{-1.,1.})
        {
            Box({8,5+1.1*S,9.5},{.42,.41,19.16},Steel);
            Beam({8,5+1.1*S,6.7},{8,5+3.7*S,0},.33,Zinc);
            for (int I=0;I<6;++I)
                Beam({8,5+1.1*S,3.*I},{8,5-1.1*S,3.*I+3.},.19,I%2?Rust:Steel);
        }
        Pipe({9,-9,0},{9,-9,13.6},.7,Steel);
        for (const FVector& Head:{FVector(8,5,19),FVector(9,-9,13.6)})
        {
            Box(Head,{6.3,.46,.45},Paint);
            Box(Head+FVector(0,0,.68),{.45,.45,.7},Flag);
            for (double X:{-2.6,-1.7,-.8,.8,1.7,2.6})
            {
                const FVector P=Head+FVector(X,0,0);
                Pipe(P,P+FVector(0,0,1),.16,Zinc);
                for (double Z:{.34,.56,.78}) Pipe(P+FVector(0,0,Z),P+FVector(0,0,Z+.12),.46,Steel);
            }
        }
        for (double X:{-2.6,-1.7,-.8,.8,1.7,2.6})
            Cable({8+X,5,20},{9+X,-9,14.6},1.6+.19*X,false);
        // Two flanges and individually wound cable on the repair drum.
        for (double X:{4.8,7.1}) Pipe({X-.12,5,2},{X+.12,5,2},4.01,Rust);
        for (int I=0;I<12;++I)
            Pipe({4.92+.17*I,5,2},{5.08+.17*I,5,2},3.4,I%2?Graphite:Steel);
        Pipe({4.36,5,2},{7.7,5,2},.67,Zinc);
        Cable({6.38,5,3.69},{8,6.1,16.41},1.6,false);
        Box({7.96,5,11.95},{4.5,4.5,.4},Steel);
        Box({5.66,5,11.93},{.19,3.71,.21},Flag);
    }

    void ShiftClock()
    {
        for (double S:{-1.,1.})
        {
            const double Y=4.7+2.52*S;
            Box({9,Y,4.71},{1.23,.91,9.94},Steel);
            Box({9,Y,.56},{3.1,2.16,1.64},Rubble);
            Beam({9,Y,1.24},{9,9.4-Y,6.37},.32,Rust);
            Box({9,Y,3.36},{1.51,1.16,.51},Paint);
        }
        // Face the approach (-X). Read clockwise from +Z toward +Y.
        const FVector C(7.55,4.7,10);
        auto Radial=[](double Degrees)
        {
            const double A=FMath::DegreesToRadians(Degrees);
            return FVector(0,FMath::Sin(A),FMath::Cos(A));
        };
        Pipe(C+FVector(.59,0,0),C+FVector(2.39,0,0),10.27,Steel);
        Pipe(C+FVector(.36,0,0),C+FVector(.62,0,0),9.97,Brass);
        Pipe(C+FVector(.29,0,0),C+FVector(.4,0,0),9.45,Graphite);
        for (int I=0;I<60;++I)
        {
            const FVector Axis=Radial(I*6.);
            const FVector Face=C+FVector(.224,0,0);
            Beam(Face+Axis*4.46,Face+Axis*(I%5?4.15:3.61),I%5?.085:.22,I%5?Zinc:Flag);
        }
        // The works seized at 10:08. The hour hand has moved four degrees.
        Beam(C-Radial(304)*.44,C+Radial(304)*2.88,.29,Brass);
        Beam(C-Radial(48)*.95,C+Radial(48)*3.94,.18,White);
        Pipe(C-FVector(.31,0,0),C+FVector(.39,0,0),.76,Paint);
        Pipe(C-FVector(.46,0,0),C-FVector(.31,0,0),.44,Flag);
    }

    void Yard(int Index)
    {
        // A segmented docking circle around the talk/trade position.
        Pipe({0,0,-.23},{0,0,.065},15.4,Steel);
        Pipe({0,0,.066},{0,0,.088},13.9,Graphite);
        for (int I=0;I<32;++I)
        {
            const FRotator Q(0,I*11.25,0);
            Box(Q.Vector()*7.38+FVector(0,0,.095),{.42,1.06,.049},I%4?Paint:Flag,Q);
        }
        for (int J=0;J<3;++J)
        {
            Cabin({17.,12.*(J-1),0},0,Index+J);
            if (J==1 || Index==1 || Index==3)
                Cabin({17.,12.*(J-1),3.23},0,Index+J+3);
        }
        for (double S:{-1.,1.})
        {
            Cabin({5,16*S,0},90*S,Index+int(S)+2);
            Cabin({5,16*S,3.23},90*S,Index+int(S)+4);
            // Open service gantry over the apron. Indicators and upper sash
            // reflect the live faction signal without rebuilding the geometry.
            const double Y=10*S;
            Box({-4,Y,.82},{2.4,2.79,2.16},Rubble);
            for (double X:{-4.66,-3.34}) Box({X,Y,6.93},{.46,.69,13.8},Steel);
            for (int I=0;I<5;++I)
            {
                const double X=I%2?-4.66:-3.34;
                Beam({X,Y,1.6+I*2.4},{-8-X,Y,4.+I*2.4},.22,Paint);
                Box({-4,Y,1.6+I*2.4},{1.98,.94,.18},Graphite);
            }
            Box({-5.02,Y,8.6},{.28,1.61,6.42},Graphite);
            for (int K=0;K<3;++K)
                Box({-5.21,Y+.43*(K-1),8.67},{.1,.26,5.72-K*.87},Flag);
            Beam({-4,Y,8.83},{-4,6.08*S,13.17},.48,Steel);
            Beam({-4,Y,10.18},{-4,7.02*S,13.17},.16,Paint);
            Beam({-4,Y,12.8},{11,Y,7.34},.2,Steel);
            Cable({-4,Y,12.58},{10,14*S,7.3},1.77,true);
            Cable({-4,Y,13.35},{18,12*S,7.5},2.3,false);
            for (int I=0;I<6;++I)
            {
                const double X=-18.+3.5*I;
                Box({X,S*6.31,.08},{2.6,.21,.12},Paint);
                Box({X,S*6.68,.15},{.48,.23,.33},White);
            }
            for (int K=0;K<9;++K)
            {
                const double Z=(K%3)*.93;
                const double X=6.48+(K/3)*1.72;
                Box({X,9.98*S,Z+.446},{1.64,2.48,.81},K%2?Steel:Rust);
                for (double B:{-.48,.48}) Box({X+B,9.98*S,Z+.46},{.072,2.52,.886},Zinc);
            }
        }
        for (double Z:{13.15,14.53}) Box({-4,0,Z},{1.9,22.87,.26},Steel);
        for (int I=0;I<14;++I)
        {
            const double Y=(I-7)*1.57;
            Beam({-4.65,Y,13.15},{-4.65,Y+1.57,14.53},.21,Zinc);
            Box({-4,Y,12.94},{.73,.82,.19},I%3?Warm:Graphite);
        }
        Box({-5,0,13.95},{.62,9.5,2.45},Graphite);
        for (int I=0;I<=Index;++I)
            Box({-5.38,(I-Index*.5)*1.72,13.96},{.17,1.05,1.97},Flag,FRotator(0,0,-24));
        Box({-5.4,0,12.71},{.09,9.31,.086},Flag);
        // Distinct skylines allow recognition beyond the interaction radius.
        if (Index==0) // Salvage yard, lift beam, hoist and hanging hook.
        {
            Box({14,7,7.9},{1.72,1.72,16.7},Steel);
            Box({14,0,16.23},{2.05,24.4,1.63},Paint);
            for (int I=-8;I<=8;++I)
                Box({12.9,I*1.42,16.23},{.23,1.09,1.05},Graphite);
            Box({14,-7,16.2},{3.31,3.13,2.63},Steel);
            for (double Y:{-7.7,-6.3}) Pipe({14,Y,15.2},{14,Y,10},.11,Graphite);
            Box({14,-7,9.94},{1.64,2,.91},Paint);
            Pipe({14,-7,9.58},{14,-7,8.61},.35,Zinc);
            Beam({14,-7,8.68},{14,-6.47,9.02},.31,Zinc);
        }
        if (Index==1) // Windbreaks and de-icing antenna arrays.
        {
            for (int K=0;K<3;++K)
            {
                const double Y=(K-1)*9.;
                const double H=K==1?27.:18.;
                Pipe({19,Y,5.42},{19,Y,H},.47,Zinc);
                for (int I=0;I<7;++I)
                    Box({19,Y,H-1.32*I},{.36,6.52-.39*I,.17},I?Steel:Flag);
                Cable({19,Y,H-4},{11,Y,6.8},.29,false);
            }
        }
        if (Index==2) // Pressure vessels and return lines.
        {
            for (int I=-3;I<=3;++I)
            {
                const double Y=I*4.6;
                Tank({23,Y,0},16-FMath::Abs(I)*1.7,I%2?Steel:Rust);
                Pipe({23,Y,8.1},{14,Y,8.1},.65,Paint);
                Pipe({14,Y,8.1},{14,Y,1.6},.65,Paint);
            }
        }
        if (Index==3) // Black stacks with sunset-hot louvers.
        {
            for (int I=0;I<3;++I)
            {
                const double Y=-12.+5*I;
                const double H=21.+I*4;
                Tank({23,Y,0},H,Graphite);
                for (int K=1;K<=4;++K)
                    Pipe({23,Y,H-K*1.3},{23,Y,H-K*1.3+.32},3.23,Warm);
            }
        }
    }
};

// Distance along a closed road rather than a sequence of timed teleports.
// The rail route doglegs around the refinery and returns on the opposite
// verge. Two moving averages round the corners for the long tow frame.
struct FRoute
{
    TArray<FVector> Points;
    TArray<double> End;
    double Length=0;
    explicit FRoute(int Number)
    {
        if (Number==0)
        {
            Points={{100,11,0},{322,36,0},{377,44,0},{433,76,0},{512,77,0},
                    {648,62,0},{1485,144,0},{1566,152,0},{1576,160,0},{1566,168,0},
                    {1485,158,0},{648,75,0},{512,91,0},{432,90,0},{372,57,0},
                    {322,50,0},{239,35,0},{157,23,0},{100,22,0},{93,16,0}};
        }
        else
        {
            Points={{-172,1600,0},{1584,1600,0},{1600,1584,0},{1600,-1584,0},
                    {1584,-1600,0},{-1584,-1600,0},{-1600,-1584,0},{-1600,1584,0},{-1584,1600,0}};
        }
        for (int32 J=0;J<Points.Num();++J)
        {
            Length+=FVector::Dist(Points[J],Points[(J+1)%Points.Num()]);
            End.Add(Length);
        }
    }
    FVector Sample(double Metres) const
    {
        const double Arc=FMath::Fmod(Metres+Length,Length);
        double Start=0;
        for (int32 I=0;I<End.Num();++I)
        {
            if (Arc<End[I])
                return FMath::Lerp(Points[I],Points[(I+1)%Points.Num()],(Arc-Start)/(End[I]-Start));
            Start=End[I];
        }
        return Points[0];
    }
    FVector At(double Metres) const
    {
        const FVector P=(Sample(Metres-5)+Sample(Metres)*2.+Sample(Metres+5))*.25;
        return FVector(P.X,P.Y,BasinTerrain::Height(P.X,P.Y))*100.;
    }
};

static ADrifter* Crew(AAshfallMode& M,FVector At,FRotator Angle,int Index,const FPost* Post=nullptr)
{
    FActorSpawnParameters Args;
    Args.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Rig=M.GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),At,Angle,Args);
    Rig->FinishPaint(false,false);
    Rig->SetActorEnableCollision(false);
    // Reuse the rack fitted to convoy carriers, outside the combat roster.
    Rig->Site=-2;
    Rig->LoadRack(Post ? Post->Cargo : Index>=4 ? 8 : 2+2*(Index%3));
    Rig->Site=-4;
    // Neutral service pilots keep warm hazard optics under either regime.
    // The tanker's blue enamel and scrapper's brass distinguish the dealers
    // from raiders even when approaching head-on with the sled out of sight.
    const FLinearColor Tint=Post ? Post->Hull : Index==5 ? FLinearColor(.061,.156,.36) :
        Index==4 ? FLinearColor(.53,.22,.041) : FLinearColor(.42,.39,.29);
    const FLinearColor Marker=Post ? Post->Light : FLinearColor(1,.44,.042);
    auto* Service=Foundry::Surface(Rig,Tint,.61f,.43f);
    Service->SetScalarParameterValue(TEXT("Rig"),1);
    Service->SetScalarParameterValue(TEXT("Snow"),0);
    auto* Lamps=Foundry::Surface(Rig,Marker,.12f,.23f,6);
    for (const auto& Pair:Rig->Bones)
    {
        auto* Bone=Pair.Value.Get();
        for (FName Slot:{FName("Ivory"),FName("Red"),FName("Eye")})
        {
            const int32 ID=Bone->GetMaterialIndex(Slot);
            if (ID>=0) Bone->SetMaterial(ID,Slot=="Eye" ? Lamps : Service);
        }
    }
    if (Rig->Beacon) Rig->Beacon->SetLightColor(Marker);
    Rig->Ground=true;
    Rig->Look=Angle;
    Rig->Look.Pitch=-21;
    Rig->Serial=(Post?111:101)+Index;
    Rig->Pose(.016f);
    return Rig;
}
}

FString FWaystations::Place(int32 Index) const
{
    return Index>=0 && Index<6 ? FString(RoadCrew::Names[Index]) : FString();
}

FVector FWaystations::Location(int32 Index) const
{
    if (Index<0 || Index>=6) return FVector::ZeroVector;
    if (Index>=4) return Pilots[Index].IsValid()?Pilots[Index]->GetActorLocation():FVector::ZeroVector;
    const auto& Stop=RoadCrew::Stops[Index];
    return {Stop.X*100.,Stop.Y*100.,466.};
}

FVector FWaystations::Witness(int32 Index) const
{
    if (Index<0 || Index>=3) return FVector::ZeroVector;
    const auto& Stop=RoadCrew::Sites[Index].Stop;
    return {Stop.X*100.,Stop.Y*100.,466.};
}

void FWaystations::SetOwnership(AAshfallMode&,int32 Index,int32 Owner)
{
    if (Index>=0 && Index<4 && Livery[Index].IsValid())
        Livery[Index]->SetVectorParameterValue(TEXT("Color"),RoadCrew::Colors[FMath::Clamp(Owner,0,2)]);
}

void FWaystations::Build(AAshfallMode& M)
{
    for (int I=0;I<4;++I)
    {
        if (Towns[I].IsValid()) continue;
        const auto& Stop=RoadCrew::Stops[I];
        const FRotator Facing(0,Stop.Yaw,0);
        auto* Yard=RoadCrew::Base(*M.GetWorld(),Location(I)-FVector(0,0,466),Facing);
        Towns[I]=Yard;
        RoadCrew::FWorkshop Shop;
        Shop.Yard(I);
        Livery[I]=Shop.Install(*Yard);
        auto* Lamp=NewObject<UPointLightComponent>(Yard);
        Lamp->SetupAttachment(Yard->GetRootComponent());
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetRelativeLocation(FVector(450,0,1060));
        Lamp->SetIntensityUnits(ELightUnits::Candelas);
        Lamp->SetIntensity(1120);
        Lamp->SetLightColor(FLinearColor(1,.46,.16));
        Lamp->SetAttenuationRadius(2060);
        Lamp->SetSourceRadius(160);
        Lamp->SetCastShadows(false);
        Lamp->SetVolumetricScatteringIntensity(.3f);
        Lamp->RegisterComponent();
        Pilots[I]=RoadCrew::Crew(M,Location(I)+Facing.Vector()*760.,FRotator(0,Stop.Yaw+180.,0),I);
    }
    for (int I=0;I<2;++I)
    {
        if (Sleds[I].IsValid()) continue;
        auto* Trailer=RoadCrew::Base(*M.GetWorld(),FVector::ZeroVector,FRotator::ZeroRotator);
        Sleds[I]=Trailer;
        RoadCrew::FWorkshop Workshop;
        Workshop.Sled(I);
        Workshop.Install(*Trailer,true);
        Walk(M,I,0);
    }
    for (int I=0;I<3;++I)
    {
        const auto& Site=RoadCrew::Sites[I];
        const FRotator Facing(0,Site.Stop.Yaw,0);
        const FVector At=Witness(I);
        if (!Posts[I].IsValid())
        {
            auto* Post=RoadCrew::Base(*M.GetWorld(),At-FVector(0,0,466),Facing);
            Posts[I]=Post;
            RoadCrew::FWorkshop Details;
            if (I==0) Details.RollCall();
            else if (I==1) Details.WireWalk();
            else Details.ShiftClock();
            if (auto* Lamps=Details.Install(*Post))
                Lamps->SetVectorParameterValue(TEXT("Color"),Site.Light);
        }
        if (!Witnesses[I].IsValid())
            // Keep the host on the open side of the display, clear of the
            // player's left shoulder in the normal chase camera.
            Witnesses[I]=RoadCrew::Crew(M,At+Facing.RotateVector({425,I==1?1130.:1390.,0}),
                FRotator(0,Site.Stop.Yaw+202.,0),I,&Site);
    }
}

void FWaystations::Walk(AAshfallMode& M,int32 Route,float Dt)
{
    if (!Sleds[Route].IsValid()) return;
    static const RoadCrew::FRoute Roads[]={RoadCrew::FRoute(0),RoadCrew::FRoute(1)};
    const auto& Road=Roads[Route];
    const double Speed=Route==0 ? 6.75 : 10.5;
    float& Time=Route==0 ? M.Book->RoadTime : M.Book->BypassTime;
    ADrifter* Trader=Pilots[4+Route].Get();
    const FVector Player=M.Pilot->GetActorLocation();
    if (Trader)
    {
        const double Range=FVector::Dist(Player,Trader->GetActorLocation());
        Waiting[Route]=Range<(Waiting[Route]?3100:2500);
        if (!Waiting[Route]) Time+=Dt;
    }
    const float Period=float(Road.Length/Speed);
    Time=FMath::IsFinite(Time) ? FMath::Fmod(FMath::Max(Time,0.f),Period) : 0;
    const double D=Time*Speed;
    const FVector Feet=Road.At(D), Pos=Feet+FVector(0,0,466);
    const FVector Axis=(Road.At(D+.74)-Road.At(D-.74)).GetSafeNormal2D();
    const FRotator Heading=Axis.Rotation();
    if (!Trader)
    {
        Trader=RoadCrew::Crew(M,Pos,Heading,4+Route);
        Pilots[4+Route]=Trader;
    }
    // Let the runners trail the cab on bends; the tow remains rigidly
    // attached at the hitch rather than rotating as one with the torso.
    const FVector Hitch=Feet-Axis*221.;
    const FVector Tow=(Hitch-Road.At(D-11.6)).GetSafeNormal();
    Sleds[Route]->SetActorLocationAndRotation(Hitch-Tow*940.,Tow.Rotation());
    const FVector Delta=Pos-Trader->GetActorLocation();
    Trader->SetActorLocationAndRotation(Pos,Heading);
    const bool Far=FVector::DistSquared(Player,Pos)>FMath::Square(65000.);
    if (Far!=Trader->IsHidden()) Trader->SetActorHiddenInGame(Far);
    if (Far || Dt<=0) return;
    Trader->Stride=Delta.Size2D();
    Trader->Drift=Delta/Dt;
    Trader->Motion.Momentum=Trader->Drift;
    Trader->Look=Waiting[Route]?(Player-Pos).Rotation():Heading;
    Trader->Look.Pitch=-23;
    Trader->Pose(Dt);
}

void FWaystations::Tick(AAshfallMode& M,float Dt)
{
    auto Attend=[&](ADrifter* Host)
    {
        if (!Host) return;
        const FVector ToPilot=M.Pilot->Center()-Host->Center();
        const bool Far=ToPilot.SizeSquared()>FMath::Square(52500.);
        if (Far!=Host->IsHidden()) Host->SetActorHiddenInGame(Far);
        if (Far) return;
        Host->Look=ToPilot.SizeSquared()<FMath::Square(5400.)?ToPilot.Rotation():Host->GetActorRotation();
        Host->Look.Pitch=-23.;
        Host->Pose(Dt);
    };
    for (int I=0;I<4;++I) Attend(Pilots[I].Get());
    for (auto& Pilot:Witnesses) Attend(Pilot.Get());
    for (int I=0;I<2;++I) Walk(M,I,Dt);
}
