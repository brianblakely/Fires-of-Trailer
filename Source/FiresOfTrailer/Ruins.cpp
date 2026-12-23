#include "Ruins.h"
#include "BasinTerrain.h"
#include "Poser.h"
#include "Foundry.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace Basin
{
// Metric pivots, shared by the fixed bearing blocks and the articulated spans.
static FVector Pier(int Side) { return {1668.+198*Side,341,98}; }
static constexpr double ContactTime=3.8;

// Distances are in metres. All three engine meshes have a one metre bounding box.
enum EForm { Plate, Drum, Drift, FormCount };
enum EFinish
{
    Soot, Iron, Zinc, Alloy, Oxide, Ochre, Cement, Permafrost, Snow, Slush,
    Beacon, Sodium, Arc, Fire, Refractory, Bronze, Blackened, Scuffed, Ember, Core, FinishCount
};
struct FSurface
{
    FLinearColor Tint;
    float Metal, Rough, Light;
};
static const FSurface Surfaces[FinishCount] = {
    {{.023f,.027f,.031f}, .32f, .65f, 0},
    {{.068f,.077f,.085f}, .63f, .54f, 0},
    {{.123f,.141f,.154f}, .47f, .51f, 0},
    {{.255f,.271f,.273f}, .67f, .40f, 0},
    {{.18f,.061f,.032f}, .44f, .74f, 0},
    {{.54f,.215f,.037f}, .19f, .68f, 0},
    {{.175f,.184f,.181f}, .04f, .85f, 0},
    {{.32f,.37f,.43f}, .03f, .67f, 0},
    {{.61f,.68f,.74f}, .01f, .86f, 0},
    {{.127f,.156f,.19f}, .18f, .21f, 0},
    {{1,.008f,.002f}, 0, .25f, 33},
    {{1,.372f,.086f}, 0, .25f, 6},
    {{.53f,.78f,1}, 0, .24f, 9},
    {{1,.097f,.008f}, 0, .25f, 16},
    {{.17f,.126f,.098f}, .02f, .81f, 0},
    {{.265f,.141f,.054f}, .72f, .40f, 0},
    {{.054f,.047f,.044f}, .45f, .36f, 0},
    {{.147f,.142f,.141f}, .51f, .32f, 0},
    {{1,.157f,.018f}, 0, .24f, 3.5f},
    {{1,.41f,.075f}, 0, .2f, 25}
};

struct FWorks
{
    FRandomStream Random{347821};
    FTransform Local = FTransform::Identity;
    FTransform WheelMount = FTransform::Identity;
    bool bEmit=true;
    TArray<FTransform> Groups[FormCount][FinishCount][2];

    double Range(double A, double B) { return A + (B - A) * Random.FRand(); }
    bool Chance(double P) { return Random.FRand() < P; }
    EFinish Scrap() { return Chance(.55) ? Iron : (Chance(.45) ? Soot : (Chance(.4) ? Oxide : Zinc)); }

    FTransform Frame(FVector Position, double Yaw, double Pitch = 0, double Roll = 0) const
    {
        return FTransform(FRotator(Pitch, Yaw, Roll), Position) * Local;
    }

    void Add(EForm Form, EFinish Finish, FVector P, FVector Size, FQuat Q, bool Solid)
    {
        if (!bEmit) return;
        Groups[Form][Finish][Solid].Emplace(Local.GetRotation() * Q, Local.TransformPosition(P) * 100., Size);
    }
    void Box(FVector P, FVector Size, EFinish Finish, bool Solid = false, FRotator R = FRotator::ZeroRotator)
    {
        Add(Plate, Finish, P, Size, R.Quaternion(), Solid);
    }
    void Beam(FVector A, FVector B, double Width, double Depth, EFinish Finish, bool Solid = false)
    {
        const FVector D = B - A;
        Add(Plate, Finish, (A+B)*.5, {D.Size()+.03,Width,Depth}, D.ToOrientationQuat(), Solid);
    }
    void Pipe(FVector A, FVector B, double Diameter, EFinish Finish, bool Solid = false)
    {
        const FVector D = B - A;
        Add(Drum, Finish, (A+B)*.5, {Diameter,Diameter,D.Size()}, FRotationMatrix::MakeFromZ(D).ToQuat(), Solid);
    }
    void Wire(FVector A, FVector B, double Sag, double Gauge = .13)
    {
        FVector Last = A;
        for (int K = 1; K <= 12; ++K)
        {
            const double T = K / 12.;
            const FVector Next = FMath::Lerp(A,B,T) - FVector(0,0,Sag*4*T*(1-T));
            Beam(Last, Next, Gauge, Gauge, Soot);
            Last = Next;
        }
    }

    // Flanged pipe elbows and inspection collars on either side of a joint.
    void Flue(FVector A,FVector B,double D,EFinish Skin,int Seams,bool Solid=false)
    {
        Pipe(A,B,D,Skin,Solid);
        const FVector Offset=(B-A).GetSafeNormal()*D*.051;
        for (int I=0; I<Seams; ++I)
        {
            const FVector C=FMath::Lerp(A,B,(I+.5)/Seams);
            Pipe(C-Offset,C+Offset,D*1.105,Blackened);
            Pipe(C+Offset,C+Offset*1.63,D*1.152,Zinc);
            Pipe(C-Offset*1.63,C-Offset,D*1.152,Zinc);
        }
    }

    // Cross bracing with built-up I sections, return lips and tie plates.
    void Girder(FVector A,FVector B,double Width,double Depth,EFinish Paint,bool Solid=false)
    {
        const FVector Up=(B-A).ToOrientationQuat().GetAxisZ()*Depth*.47;
        Beam(A,B,Width*.42,Depth*.96,Paint,Solid);
        Beam(A+Up,B+Up,Width,Depth*.145,Zinc);
        Beam(A-Up,B-Up,Width,Depth*.145,Iron);
        for (double T : {.07,.93})
        {
            const FVector C=FMath::Lerp(A,B,T), E=(B-A).GetSafeNormal()*.31;
            Beam(C-E,C+E,Width*1.16,Depth*1.15,Blackened);
        }
    }

    // Assemblies with gameplay collision and the small cosmetic fittings are
    // separate batches so Chaos only sees the pieces a walker can stand on.
    void Commit(ARuins& Owner,USceneComponent* Pivot=nullptr)
    {
        UStaticMesh* Meshes[FormCount] = {
            LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")),
            LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder")),
            LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"))
        };
        int32 Total = 0, Colliders = 0;
        for (int F = 0; F < FinishCount; ++F)
        {
            bool bUsed = false;
            for (int M=0; M<FormCount; ++M)
                bUsed |= !Groups[M][F][0].IsEmpty() || !Groups[M][F][1].IsEmpty();
            if (!bUsed) continue;
            const FSurface& S = Surfaces[F];
            auto* Material = Foundry::Surface(&Owner,S.Tint,S.Metal,S.Rough,S.Light);
            if (Material && (S.Light > 0 || F == Slush || F>=Refractory))
                Material->SetScalarParameterValue(TEXT("Snow"),0);
            for (int M = 0; M < FormCount; ++M)
            for (int Solid = 0; Solid <= 1; ++Solid)
            {
                auto& Poses = Groups[M][F][Solid];
                if (Poses.IsEmpty() || !Meshes[M]) continue;
                auto* Batch = NewObject<UHierarchicalInstancedStaticMeshComponent>(&Owner);
                Batch->SetupAttachment(Pivot ? Pivot : Owner.GetRootComponent());
                Batch->SetMobility(Pivot ? EComponentMobility::Movable : EComponentMobility::Static);
                Batch->SetStaticMesh(Meshes[M]);
                Batch->SetCanEverAffectNavigation(false);
                Batch->SetCollisionObjectType(Pivot ? ECC_WorldDynamic : ECC_WorldStatic);
                Batch->SetCollisionResponseToAllChannels(ECR_Block);
                const auto Collision = Pivot ? ECollisionEnabled::QueryOnly : ECollisionEnabled::QueryAndPhysics;
                Batch->SetCollisionEnabled(Solid ? Collision : ECollisionEnabled::NoCollision);
                Batch->SetGenerateOverlapEvents(false);
                Batch->SetCastShadow(S.Light == 0 && F != Slush);
                if (M == Drift) Batch->SetCullDistances(54000,70000);
                if (Material) Batch->SetMaterial(0,Material);
                Batch->InstancingRandomSeed = 121 + F*10 + M*2 + Solid;
                Batch->AddInstances(Poses,false,false,false);
                Batch->RegisterComponent();
                Total += Poses.Num();
                if (Solid) Colliders += Poses.Num();
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Industrial basin: %d instances (%d solid)"), Total, Colliders);
    }

    // Freight scars and maintenance lights run out from the salvage yard.
    void Rails(FVector Origin, double Direction, int Sections)
    {
        TGuardValue<FTransform> Site(Local,Frame(Origin,Direction));
        for (int I = 0; I < Sections; ++I)
        {
            const double X = I * 12.;
            const bool Exposed = Chance(.78);
            if (Exposed)
            {
                Box({X,0,-.45},{11.91,17,1},Chance(.45)?Cement:Zinc);
                for (int J = -2; J <= 2; ++J)
                    Box({X+J*2.3,0,.036},{.47,8,.09},Iron);
            }
            for (double S : {-1.,1.})
            {
                const double Y = S*3.15;
                if (Exposed || Chance(.6))
                {
                    Box({X,Y,.11},{11.98,.39,.19},Soot);
                    Box({X,Y,.22},{11.98,.24,.05},Alloy);
                    Box({X,7.8*S,.061},{11.93,.09,.038},Iron);
                    Box({X-2.6,7.3*S,.072},{4.25,.16,.028},Ochre);
                }
                if (I % 4 != 0) continue;
                Box({X,S*8.35,.15},{2,.56,.5},Soot);
                Box({X,S*8.35,.41},{1.4,.29,.08},Sodium);
            }
        }
    }

    void Freight(FVector Origin, double Direction, EFinish Paint)
    {
        TGuardValue<FTransform> Site(Local,Frame(Origin,Direction));
        Box({0,0,1.45},{12.1,2.52,2.9},Paint,true);
        for (double S : {-1.,1.})
        {
            for (int I = -10; I <= 10; ++I)
                Box({I*.55,1.26*S,1.46},{.115,.13,2.65},Paint);
            for (double Z : {.14,2.8})
                Box({0,1.27*S,Z},{12.26,.14,.18},Iron);
            Box({5.94*S,0,1.45},{.29,2.72,2.94},Iron);
            for (double Y : {-.96,-.26,.26,.96})
                Box({6.1*S,Y,1.43},{.085,.075,2.67},Alloy);
            Box({-4.5,1.34*S,2.19},{1.9,.023,.46},Cement);
        }
    }

    void Bank(FVector P, double Scale)
    {
        // Wind piles spindrift asymmetrically on one side of the wreckage.
        for (int I = 0; I < 6; ++I)
        {
            const double D = Range(.6,1.2)*Scale;
            const FVector Pivot = P + FVector(Range(-8,8),Range(-3,3),-.7)*Scale;
            Add(Drift,Chance(.7)?Snow:Permafrost,Pivot,{(I%2?18:9)*D,(I%3?6:8)*D,(I%2?2.7:3.2)*D},
                FRotator(I%2?3:-4,Range(-28,8),3).Quaternion(),false);
        }
        for (int I = 0; I < 23; ++I)
        {
            const double X = Range(-11,11);
            const double W = Range(.1,1.9)*Scale;
            const FVector Pivot = P + FVector(X*Scale,Range(-4,4)*Scale,Range(-.26,.15)*W);
            Box(Pivot,{W*Range(1,3),W,W*Range(.12,1.08)},Scrap(),W>1.65,
                {Range(-43,37),Range(-45,45),Range(-44,44)});
        }
    }

    // Local salvage clusters mix thrown steel with a lower windward skirt of
    // ice. Axles, reservoirs and sheared conduit are all anchored below grade.
    void Midden(FVector P,double Direction,double Size)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Direction));
        const double S=Size;
        for (int I=0; I<22; ++I)
        {
            const double X=Range(-11,10)*S, Y=Range(-5,6)*S;
            const double H=S*FMath::Max(.7,3.5-FMath::Abs(X)*.12-FMath::Abs(Y)*.24);
            Add(Drift,I%4?Snow:Permafrost,{X,Y,-.65*H},
                {Range(5,15)*S,Range(4,9)*S,H*2.8},FRotator(Range(-6,6),Range(-16,15),Range(-8,8)).Quaternion(),false);
            const FVector Origin(X,Y,-.8);
            Box(Origin,{Range(1,6)*S,Range(1,3)*S,H*1.96},Scrap(),H>2.4,
                {Range(-42,31),Range(-36,36),Range(-40,41)});
            if (I%3==0)
            {
                const FVector Tip=Origin+FVector(Range(-6,6),Range(-3,3),Range(4,9))*S;
                Girder(Origin,Tip,.56*S,.78*S,Scrap());
                Wire(Tip,Origin+FVector(-4,1,0),Range(.2,1.8),.08);
            }
            if (I%4==0)
            {
                const FVector B=Origin+FVector(Range(-4,4),Range(-3,3),Range(3,5))*S;
                Flue(Origin,B,1.48*S,Scrap(),2);
                const FVector Axis=(B-Origin).GetSafeNormal();
                Pipe(B,B+Axis*.16,1.55*S,Zinc);
                Pipe(B+Axis*.15,B+Axis*.18,1.29*S,Soot);
                for (int K=0; K<3; ++K)
                    Wire(B,B+FVector(Range(-4,4),Range(-2,2),-B.Z-.1),2,.086);
            }
        }
        // Impact ejecta fans out from the main body.
        for (int I=0; I<108; ++I)
        {
            const double X=Range(-18,18)*S, Y=Range(-10,10)*S;
            const double R=Range(.056,.74)*S;
            const FVector Center(X,Y,-.06*R);
            const FRotator Twist(Range(-34,47),Range(-44,71),Range(-67,60));
            Box(Center,{R*Range(1.55,4.4),R,R*.72},I%3?Scrap():Permafrost,false,Twist);
            if (I%6==0)
            {
                const FVector V=Twist.Vector()*R;
                Pipe(Center-V,Center+V,R*1.35,Blackened);
                Pipe(Center+V,Center+V*1.24,R*1.7,Zinc);
            }
        }
    }

    void Crawler(FVector P,double Direction)
    {
        TGuardValue<FTransform> Hull(Local,Frame(P,Direction,-3,6));
        // Sunken bucket excavator. Two independent track beds and a seized
        // slew ring carry a folded hydraulic boom and a torn-open engine bay.
        for (double S : {-1.,1.})
        {
            const double Y=4.35*S;
            Box({0,Y,1.4},{17,2.9,3.2},Soot,true);
            for (int I=-4; I<=4; ++I)
            {
                const double X=I*2.;
                Pipe({X,Y,1.31},{X,Y+1.76*S,1.31},2.18,Iron);
                Pipe({X,Y+1.7*S,1.31},{X,Y+1.93*S,1.31},1.48,Zinc);
                Pipe({X,Y+1.93*S,1.31},{X,Y+2.05*S,1.31},.85,Soot);
                for (int K=0; K<6; ++K)
                {
                    const double A=K*UE_DOUBLE_PI/3;
                    Box({X+.57*FMath::Cos(A),Y+1.96*S,1.31+.57*FMath::Sin(A)},
                        {.17,.16,.17},Blackened);
                }
            }
            for (int I=-12; I<=12; ++I)
            {
                const double X=I*.79;
                const double Pitch=I<=-11?40:I>=11?-40:0;
                const double Z=3.17-FMath::Max(0,FMath::Abs(I)-10)*.57;
                Box({X,Y,Z},{.75,3.65,.4},Iron,false,{Pitch,0,0});
                Box({X,Y,Z+.24},{.22,3.37,.19},Zinc,false,{Pitch,0,0});
            }
            Box({-4,Y,5},{10,2.39,3.42},Oxide,true);
            for (int K=0; K<15; ++K)
                Box({-8.+K*.5,Y+1.23*S,5},{.28,.27,2.26},Blackened,false,{11,0,0});
            Box({-4,Y+1.47*S,6.29},{9.7,.26,.33},Ochre);
        }
        Box({0,0,2.8},{16,8,2.76},Zinc,true);
        Pipe({0,0,3.36},{0,0,5.13},9.27,Iron);
        Box({-3,0,5.75},{11,8,4.19},Iron,true);
        for (int I=-2; I<=2; ++I)
        {
            Flue({-8.79,I*1.46,2.5},{-8.79,I*1.46,8},.83,Scrap(),2);
            if (I%2) Flue({-6,I*1.46,7},{-6,I*1.46,11},.73,Soot,2);
        }
        Box({1.3,-3,8.51},{5.25,4.54,4.58},Zinc,true);
        Box({2.15,-3,9.1},{3.51,4.69,2.5},Soot);
        Box({4,-3,9.1},{.29,4.2,2.67},Soot);
        for (double X : {1.,2.,3.,3.98})
            Box({X,-3,9.06},{.145,4.85,2.66},Iron);
        Box({1.3,-3,10.91},{5.7,5.1,.31},Ochre);
        for (int I=-4; I<=4; ++I) Box({I*1.,-5.6,7.07},{.09,.09,1.39},Iron);
        Box({0,-5.6,7.71},{9.3,.11,.11},Zinc);
        const FVector Pivot(1,1,6.35), Elbow(12,1,15), Wrist(22,1,3);
        for (double S : {-1.,1.})
        {
            const FVector D(0,S*1.14,0);
            Girder(Pivot+D,Elbow+D,1,2.65,Oxide,true);
            Girder(Elbow+D,Wrist+D,.94,1.91,Oxide,true);
            const FVector A=Pivot+FVector(2,S*1.89,-1.92);
            const FVector B=Elbow+FVector(-2,S*1.89,-2.43);
            Pipe(A,B,.48,Alloy);
            Flue(A,FMath::Lerp(A,B,.67),.78,Ochre,2);
            Wire(Pivot+D*1.2,Elbow+D*1.2,3.14,.19);
            Wire(Elbow+D,Wrist+D,2.86,.14);
        }
        for (FVector Joint : {Pivot,Elbow,Wrist})
        {
            Pipe(Joint-FVector(0,2.1,0),Joint+FVector(0,2.1,0),2.17,Iron);
            Pipe(Joint-FVector(0,2.26,0),Joint+FVector(0,2.26,0),1.31,Zinc);
        }
        Box({22,1,1},{4.7,6.23,3.73},Iron,true,{28,-5,0});
        for (int J=-3; J<=3; ++J) Box({19.3,1.+J*.86,.29},{3.46,.4,.62},Zinc,false,{16,0,0});
    }

    void ViaductDebris(FVector P,double Heading)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading,23,-17));
        // The deck broke on a kink. Deck plates are gone, leaving hanging bars.
        Girder({-5,-5,-1},{41,-5,-1},2.1,3,Iron,true);
        Girder({-5,5,-1},{36,5,-1},2.1,3,Iron,true);
        for (int I=0; I<9; ++I)
        {
            const double X=I*4.64;
            Girder({X,-5,0},{X,5,0},.82,1.51,Blackened);
            if (I<5 || I==7)
                Box({X+2.15,Range(-2,1),1.08},{4.17,Range(9,12),.86},Cement,true,{Range(-7,7),-3,Range(-9,5)});
            for (int K=0; K<5; ++K)
                Beam({X-1.,K-2.,.71},{X+Range(3,8),K-2.,Range(-1,1)},.21,.24,Scrap());
            for (double S : {-1.,1.})
            {
                const double Y=S*5;
                Beam({X,Y,-2},{X,Y,-7},.61,.53,Zinc);
                if (I<8)
                    Beam({X,Y,-7},{X+4.64,Y,-2},.55,.54,Iron);
                if (I==6 || I==7)
                {
                    const FVector A(X,Y,0);
                    for (int K=0; K<5; ++K)
                        Wire(A,A+FVector(Range(3,8),Range(-1,1),Range(-16,-8)),Range(1,5),.11);
                }
            }
        }
        for (double S : {-1.,1.})
        {
            Flue({0,S*5,-7},{37,S*5,-7},.91,Iron,5);
            Wire({6,S*6,0},{32,S*6,-1},6,.19);
        }
    }

    void Wreck(FVector P, double Heading, double Length)
    {
        Bank(P,1.4);
        TGuardValue<FTransform> Site(Local,Frame(P,Heading,Range(16,46),Range(-28,35)));
        const double L = Length;
        Box({L*.38,0,0},{L*1.1,9,3.5},Iron,true);
        for (double Y : {-4.4,4.4})
        {
            Beam({0,Y,-1.7},{L*Range(.95,1.18),Y,-1.7},.65,1.23,Zinc);
            Pipe({0,Y,1.75},{L*.87,Y,1.75},.85,Soot);
        }
        for (int I = 0; I < 7; ++I)
        {
            const double X = I*L*.13;
            Box({X,0,1.99},{.48,10,.59},Scrap());
            Box({X+.065*L,Range(-1,1),1.81},{.115*L,Range(3,8),.18},Scrap());
            Beam({L*.8,I-3.,0},{L*Range(.99,1.32),I-3.,Range(-2,2)},.24,.23,Soot);
        }
    }

    void Stack(FVector Origin, double Height, double Diameter, bool Hot = false)
    {
        TGuardValue<FTransform> Site(Local,Frame(Origin,Range(0,360)));
        const double H = Height, D = Diameter;
        Pipe({0,0,-2},{0,0,H},D,Zinc,true);
        Pipe({0,0,-1},{0,0,H*.31},D*1.33,Iron,true);
        for (int I = 1; I <= 8; ++I)
        {
            const double Z = H*I/8;
            Pipe({0,0,Z-D*.13},{0,0,Z},D*1.11,I%2?Iron:Soot);
        }
        for (double Z : {.34*H,.84*H,.96*H})
        {
            Pipe({0,0,Z-.57},{0,0,Z},D*1.43,Soot);
            Pipe({0,0,Z},{0,0,Z+.7},D*1.07,Hot?Fire:Oxide);
        }
        for (double S : {-1.,1.})
        {
            Pipe({D*.57*S,0,0},{D*.57*S,0,H*.93},D*.14,Iron);
            Box({D*.5*S,0,H},{.53,.53,1},Beacon);
        }
        Pipe({0,0,H+.04},{0,0,H+.15},D*.87,Hot?Fire:Soot);
    }

    // A refinery is layered around a concrete spine. The upper maintenance
    // floors cantilever over the yard and carry an exposed service gallery.
    void Mill(FVector P, double Heading, int Floors, bool Hot = false)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading));
        const double H = Floors*21.;
        Box({0,0,H*.5-1},{75,49,H+2},Iron,true);
        Box({0,0,7},{80,54,17},Cement,true);
        for (double S : {-1.,1.})
        {
            for (int I = -2; I <= 2; ++I)
            {
                const double X = 17.*I;
                Box({X,26*S,H/2},{4.25,6,H+5},Zinc,true);
                Beam({X,37*S,-2},{X,27*S,26},4.8,4.2,Cement,true);
                Pipe({X-1,29*S,4},{X-1,29*S,H},1.2,Alloy);
                Pipe({X+1,29*S,4},{X+1,29*S,H},1.55,Soot);
                for (int K=0; K<4; ++K)
                    Box({X,29*S,H*(K+.5)/4},{5,2.4,1.2},Iron);
                if (I == 2) continue;
                Box({X+8.5,27*S,8},{12,1.2,16.4},Soot);
                for (int K=1; K<=6; ++K)
                    Box({X+8.5,27.65*S,2.*K},{11.4,.22,.51},Hot?Fire:Zinc);
                Box({X+8.5,28*S,14},{6,.63,.32},Hot?Fire:Sodium);
            }
            for (int J=-1; J<=1; ++J)
            {
                const double Y = J*14.;
                Pipe({40*S,Y,0},{40*S,Y,H*.82},6.4,Iron,true);
                Pipe({44*S,Y,0},{44*S,Y,H*.67},2,Zinc);
                for (int K=0; K<Floors; ++K)
                    Box({41*S,Y,9.+K*16},{9,9,.78},Soot);
            }
        }
        for (int I = 1; I < Floors; ++I)
        {
            const double Z = 21.*I, D = Range(31,39);
            Box({0,0,Z},{Range(80,98),D*2,3.1},Soot,true);
            Box({0,0,Z+2.2},{85,D*2+1,1.3},Zinc);
            for (double S : {-1.,1.})
            {
                for (int J = -3; J <= 3; ++J)
                {
                    const double X = 11.*J;
                    const double Y = Range(25,29);
                    const double W = Range(7,10);
                    if (Chance(.76))
                    {
                        Box({X,S*Y,Z+10},{W,8,13},Scrap());
                        Box({X,S*(Y+4),Z+13},{W-.41,.23,1.61},Soot);
                        if (Chance(.44))
                            for (int K=-2; K<=2; ++K)
                                Box({X+K*1.25,S*(Y+4.2),Z+13},{.95,.19,.84},Hot?Fire:Sodium);
                    }
                    Beam({X,29*S,Z-10},{X,D*S,Z},1.11,1.2,Iron);
                    Box({X,D*S,Z+3.8},{.27,.27,2.1},Iron);
                    if (Chance(.17)) Box({X,D*S,Z+.1},{1.7,.63,.4},Arc);
                }
                for (double Rise : {3.7,4.8})
                    Box({0,D*S,Z+Rise},{84,.15,.15},Iron);
                Pipe({-42,(D-2)*S,Z+4},{42,(D-2)*S,Z+4},1.7,Chance(.6)?Oxide:Iron);
            }
        }
        for (int K = 0; K < 12; ++K)
        {
            const double X = Range(-31,31), Y = Range(-19,19), Z = Range(4,18);
            Box({X,Y,H+Z*.5},{Range(5,21),Range(5,16),Z},Scrap());
        }
        Box({0,0,H},{82,57,3},Zinc,true);
        for (double S : {-1.,1.}) Box({S*38,S*26,H+2},{.8,.8,1.25},Beacon);
        if (Floors > 4) Stack({19,6,H},Range(30,77),11,Hot);
        // One entire face was converted to external services when the floor
        // above it subsided. The gallery piles, ladders and braced pressure
        // lines break up what would otherwise be a stack of uniform slabs.
        for (double S : {-1.,1.})
        {
            for (int J=0; J<4; ++J)
            {
                const double X=-25.5+J*17;
                Box({X,29.3*S,1.96},{13.73,1.14,4.68},Blackened,true);
                for (int B=0; B<5; ++B)
                    Box({X+2.52*(B-2),29.87*S,2.36},{2.12,.23,3.14},
                        J==3?Zinc:Iron);
                Box({X,30.1*S,4.64},{13.77,2.25,.31},Zinc);
                for (int K=0; K<5; ++K)
                    Box({X+2.8*(K-2),30.21*S,4.39},{1.91,.2,.19},Hot?Ember:Arc);
                for (int I=2; I<Floors; ++I)
                {
                    const double Z=21.*I;
                    Box({X,30*S,Z-.27},{14,15,.64},Blackened);
                    if ((J+I)%3==1)
                    {
                        for (int K=0; K<4; ++K)
                            Flue({X-4.8+K*3,36*S,Z-19},{X-4.8+K*3,36*S,Z+1},
                                 K==1?2.62:1.63,K==2?Oxide:Iron,2);
                    }
                    else
                    {
                        for (double Rise : {8.,12.})
                            Box({X,35*S,Z-Rise},{15,.74,.54},Zinc);
                        for (int K=0; K<8; ++K)
                            Box({X-6.8+1.93*K,35.7*S,Z-10},
                                {1.45,.52,6},K%4?Iron:Blackened,false,{0,0,S*10});
                        Beam({X-7,36*S,Z-17},{X+7,36*S,Z-3},.76,.81,Iron);
                    }
                }
            }
            for (int I=1; I<Floors; ++I)
            {
                const double Z=21.*I, X=S*44;
                Box({X,0,Z+1},{4,53,1.33},Iron);
                Pipe({X+2.4*S,-26,Z+2},{X+2.4*S,26,Z+2},1.3,Alloy);
                for (int K=-4; K<=4; ++K)
                {
                    const double Y=K*5.8;
                    Beam({S*38,Y,Z-8},{X,Y,Z},1.13,.92,Zinc);
                    Box({X+2.2*S,Y,Z+1},{.9,1.07,3.64},Soot);
                    if (K%3==1) Box({X+2.68*S,Y,Z+1.8},{.36,.82,.51},Hot?Ember:Sodium);
                }
            }
            for (int J=0; J<6; ++J)
            {
                const double X=-31.+J*3;
                Beam({X,30*S,1},{X,30*S,19},.26,.29,Zinc);
            }
            Wire({-34,S*31,17},{0,S*36,19},5,.15);
            Wire({0,S*36,19},{34,S*31,21},4,.18);
            Box({-17,S*28.5,H+1},{3.84,4.12,15},Iron);
            Pipe({-17,S*28.5,H+3},{-17,S*28.5,H+31},.31,Zinc);
            Box({-17,S*28.5,H+31},{.46,.46,.85},Beacon);
        }
    }

    void Lattice(double Length, double Width, double Height, int Bays, EFinish Paint)
    {
        const double Step = Length/Bays;
        for (double S : {-1.,1.})
        {
            const double Y = S*Width/2;
            for (double Z : {0.,Height}) Box({Length/2,Y,Z},{Length,.65,.77},Paint);
            for (int K=0; K<Bays; ++K)
            {
                const double X = K*Step;
                Beam({X,Y,K%2?Height:0},{X+Step,Y,K%2?0:Height},.44,.49,Paint);
                Box({X,Y,Height/2},{.36,.41,Height},Iron);
            }
        }
        for (int K=0; K<=Bays; ++K) Box({K*Step,0,0},{.64,Width,.66},Iron);
    }

    // The cut end of an elevated line. Sections count full spans running away
    // from the fault. A broken span dangles over the approach.
    void Viaduct(FVector P, double Heading, double H, int Sections, double Fault)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading));
        for (int I=0; I<=Sections; ++I)
        {
            const double X = 132.*I;
            Box({X,0,H*.5-2},{9,13,H},Cement,true);
            Box({X,0,3},{17,21,8},Iron,true);
            Box({X,0,H-9},{11,31,4},Iron,true);
            for (double S : {-1.,1.})
            {
                Beam({X,S*4,H-24},{X,S*13,H-9},5,4,Zinc,true);
                Box({X,S*6,H*.42},{5.7,3,H*.85},Iron);
                Box({X,S*15,H-8},{2.1,1.7,2.9},Zinc);
                Box({X,S*15.9,H-8},{1.6,.22,.42},Sodium);
                Box({X,S*11,H+5},{.68,.68,11},Iron);
                Box({X,S*11,H+10.7},{.63,.63,.91},Beacon);
                if (I<Sections) Wire({X,11*S,H+10},{X+132,11*S,H+10},5.1);
            }
            if (I==Sections) break;
            Box({X+66,0,H},{132,24,4},Zinc,true);
            Box({X+66,0,H-2.3},{132,28,1.3},Iron);
            for (double S : {-1.,1.})
            {
                Pipe({X,12*S,H},{X+132,12*S,H},1.74,Soot);
                Box({X+66,6*S,H+2.4},{132,.85,.84},Iron);
                for (int K=0; K<11; ++K)
                    Box({X+K*12.,13.5*S,H-2},{.8,1.1,1.7},K%4==0?Sodium:Zinc);
            }
            TGuardValue<FTransform> Span(Local,Frame({X,0,H-7},0));
            Lattice(132,19,4.5,16,Iron);
        }
        {
            TGuardValue<FTransform> Remnant(Local,Frame({0,0,H},180,Fault,5));
            Box({19,0,0},{38,23,4.2},Zinc,true);
            for (int J=-4; J<=4; ++J)
            {
                const double L = Range(45,64);
                Box({L*.5,2.6*J,-1.7},{L,1.7,2.4},Scrap());
                Beam({L-2,2.6*J,-2},{L+Range(1,9),2.6*J,Range(-7,1)},.32,.25,Soot);
            }
            for (double S : {-1.,1.})
            {
                Pipe({0,S*9,1},{59,S*9,1},1,Iron);
                Wire({2,S*9,-2},{43,S*9,-2},17,.29);
            }
        }
    }

    void Crane(FVector P, double Heading, double H)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading));
        Box({0,0,5},{29,27,12},Cement,true);
        for (double S : {-1.,1.})
        {
            const double Y = S*6;
            for (double X : {-6.,6.}) Box({X,Y,H/2},{2,2,H},Iron,true);
            for (int I=0; I<9; ++I)
            {
                const double Z = H*I/9;
                Beam({S*6,Y,Z},{-S*6,Y,Z+H/9},1.12,.84,Oxide);
                Beam({S*6,Y,Z},{S*6,-Y,Z+H/9},1.12,.84,Zinc);
                Box({0,Y,Z},{12,1,1},Iron);
            }
        }
        Pipe({0,0,H-4},{0,0,H+2},24,Iron,true);
        Box({-8,0,H+5},{33,19,8},Oxide,true);
        Box({7,0,H+6},{5,20,2.1},Soot);
        Box({9.6,0,H+6},{.3,15,.92},Sodium);
        Box({-45,0,H+5},{19,14,14},Zinc,true);
        for (double S : {-1.,1.})
        {
            const double Y = 4*S;
            Beam({-11,Y,H+8},{-5,Y,H+44},1.9,1.7,Iron);
            Beam({7,Y,H+9},{-5,Y,H+44},1.9,1.7,Oxide);
            Wire({-45,Y,H+12},{-5,Y,H+44},1.2,.35);
            Wire({-5,Y,H+44},{119,Y,H+11},2.5,.32);
            Wire({-5,Y,H+44},{57,Y,H+12},1.2,.32);
            Box({-5,Y,H+45},{.85,.85,1.2},Beacon);
            Box({119,Y,H+12},{1.2,1.2,1.3},Beacon);
            Beam({89,Y,H+4},{87,S*1.4,H*.53},.21,.21,Soot);
        }
        Box({87,0,H*.53},{3,5,4},Ochre);
        Pipe({87,0,H*.53},{87,0,H*.53-6},.64,Iron);
        Box({89,0,H+4},{8,11,3.1},Iron);
        TGuardValue<FTransform> Boom(Local,Frame({-48,0,H+5},0));
        Lattice(168,8,6,23,Oxide);
    }

    // A raised ore transfer road with two continuous, shallow approaches.
    // The space under the central deck clears the top of a nine-metre rig.
    void Crossing(FVector P, double Heading)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading));
        Box({0,0,12.5},{56,22,2},Iron,true);
        for (double S : {-1.,1.})
        {
            const double X = 28*S;
            Beam({X,0,12.5},{94*S,0,-1},22,2,Zinc,true);
            Box({X,0,5.5},{4,18,12},Cement,true);
            Box({54*S,0,2.75},{4,18,7.6},Cement,true);
            Beam({13*S,0,10.5},{X,0,4},4,2,Iron,true);
            Box({0,S*10,13.66},{56,.66,.62},Cement);
            Box({0,S*9,13.53},{55,.22,.08},Ochre);
            for (double Side : {-1.,1.})
            {
                const double Y = 10*Side;
                Beam({X,Y,12.1},{94*S,Y,-1.41},1.5,2.7,Iron);
                Beam({X,Y,13.66},{94*S,Y,.16},.66,.62,Cement);
                Beam({X,Y*.9,13.58},{94*S,Y*.9,.08},.22,.08,Ochre);
                for (int K=0; K<5; ++K)
                {
                    const double U = K/5.;
                    Box({X+66*S*U,Y,14-13.5*U},{1.3,.49,.2},Sodium);
                }
                Box({X,Y,7},{5.1,3.37,13.2},Iron,true);
                for (int K=-2; K<=2; ++K)
                    Box({X+K*.75,Y*1.17,8},{.39,.21,1.45},Ochre,false,FRotator(26,0,0));
                Box({X,Y*1.17,10.1},{3.5,.25,.46},Arc);
            }
        }
        for (int K=-3; K<=3; ++K)
            Box({K*8.,0,13.51},{.24,18,.06},Zinc);
    }

    // A receiver ring with missing segments, coaxial feeder and a guyed mast.
    void Relay(FVector P, double Heading, double Lean)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading,Lean));
        Box({0,0,23},{21,14,66},Iron,true);
        Pipe({0,0,49},{0,0,163},5,Zinc,true);
        for (double S : {-1.,1.})
        {
            Beam({S*18,0,-12},{0,0,64},6,6,Cement,true);
            Wire({0,0,150},{80*S,0,0},3.5,.25);
            Wire({0,0,150},{0,89*S,0},3,.25);
            Pipe({0,S*2,148},{0,S*2,189},.71,Iron);
            Box({0,S*2,190},{.74,.74,2},Beacon);
        }
        auto Radial = [](double Index,double Radius,double Y)
        {
            const double Angle = Index * UE_DOUBLE_PI / 24;
            return FVector(FMath::Cos(Angle)*Radius,Y,84+FMath::Sin(Angle)*Radius);
        };
        Pipe({0,-16,84},{0,16,84},18,Soot);
        for (int I=0; I<48; ++I)
        {
            if (I>=13 && I<=18) continue;
            for (double Y : {-5.,5.})
            {
                Beam(Radial(I,52,Y),Radial(I+1,52,Y),2.8,3,Iron,true);
                Beam(Radial(I,45,Y),Radial(I+1,45,Y),1.1,1.8,Zinc);
                Beam(Radial(I,52,Y),Radial(I+1,45,Y),.82,1.35,Oxide);
                if (I%6==0) Beam(Radial(I,0,Y),Radial(I,53,Y),1.1,1.8,Iron);
            }
            Beam(Radial(I,52,-5),Radial(I,52,5),1.7,1.8,Zinc);
            if (I%4==0) Beam(Radial(I,54,-5),Radial(I,54,5),.55,.5,Beacon);
        }
    }

    void Railhead()
    {
        Rails({-105,-12,0},6.6,42);
        Viaduct({182,112,0},91,49,5,-9);
        Viaduct({185,-92,0},-89,49,6,-37);
        Wire({182,112,59},{185,-92,59},14,.28);
        Wire({185,112,57},{188,-92,57},16,.16);
        Mill({102,118,0},7,5);
        Mill({86,201,0},7,8);
        Mill({293,199,0},4,3);
        Mill({470,13,0},99,4);
        Mill({511,-128,0},94,8);
        Stack({342,170,0},168,14);
        Crane({392,-92,0},112,68);
        Wreck({96,-69,0},218,51);
        Wreck({128,-84,0},215,64);
        Wreck({141,58,0},197,23);
        Wreck({356,-47,0},-37,41);
        Freight({62,22,0},21,Oxide);
        Freight({63,26,0},18,Zinc);
        Freight({66,24,2.9},7,Soot);
        Freight({74,-28,0},-28,Iron);
        for (double S : {-1.,1.})
        {
            for (int K=0; K<16; ++K)
            {
                const double X = 45.+K*13.;
                Bank({X,X*.11+S*Range(16,31),0},Range(.62,K<5?.81:1.04));
            }
            // Floodlight gantries; access doors and insulators imply human scale.
            for (int I=0; I<4; ++I)
            {
                const double X = 57.+I*53, Y = X*.11+S*15.5;
                Box({X,Y,1},{1.4,1.4,2.35},Iron,true);
                Box({X-.73,Y,1},{.1,.85,1.6},Zinc);
                Pipe({X,Y,1},{X,Y,11},.33,Iron);
                Beam({X,Y,9},{X,Y-S*2,11},.32,.32,Iron);
                Box({X,Y-S*1.7,11},{.59,3.8,.54},Soot);
                Box({X,Y,2.44},{.57,.57,.93},Oxide);
                Box({X,Y,8.5},{.61,.61,.31},Zinc);
                Box({X,Y,10.1},{.56,.57,.33},Zinc);
                for (int L=0; L<7; ++L)
                    Box({X-.18,Y+S*.12,3.24+L*.65},{.08,.49,.077},Alloy);
                Beam({X,Y,10.92},{X,Y-3.48*S,11.59},.13,.15,Zinc);
                Wire({X,Y,10.76},{X,Y-3.47*S,11.16},.68,.08);
                for (int L=0; L<3; ++L)
                    Box({X-.19,Y-S*(1.3+L*.8),10.78},{.38,.68,.26},Chance(.72)?Arc:Iron);
                if (I<3) Wire({X,Y,10},{X+53,Y+5.83,10},2,.067);
            }
        }
    }

    // The smelter has eight 45 m bays. All cross-aisle structures sit above
    // the 30 m flight envelope, including the lowest point of each cable.
    static constexpr double BayWidth=45;
    static constexpr double ShopX=470, ShopY=-560;
    static bool IsGate(int I,int Side)
    {
        return I==2 || I==4 || (I==0 && Side==1) || (I==6 && Side==-1);
    }

    void FurnaceLights(ARuins& Owner)
    {
        auto Fit=[&](ULocalLightComponent* Fixture,FVector P,FVector Aim,FLinearColor Light,
                     float Candela,float Radius,float Scatter,bool Shadows)
        {
            Fixture->SetupAttachment(Owner.GetRootComponent());
            Fixture->SetMobility(EComponentMobility::Movable);
            Fixture->SetRelativeLocation((P+FVector(ShopX,ShopY,0))*100.);
            Fixture->SetRelativeRotation(Aim.Rotation());
            Fixture->SetIntensityUnits(ELightUnits::Candelas);
            Fixture->SetIntensity(Candela);
            Fixture->SetLightColor(Light);
            Fixture->SetAttenuationRadius(Radius*100);
            Fixture->SetCastShadows(Shadows);
            Fixture->SetCastVolumetricShadow(Shadows);
            Fixture->SetVolumetricScatteringIntensity(Scatter);
            Fixture->SetMaxDrawDistance(46000);
            Fixture->RegisterComponent();
        };
        auto Heat=[&](FVector Position,FVector Direction,float Output)
        {
            auto* Light=NewObject<URectLightComponent>(&Owner);
            Light->SetSourceWidth(1320);
            Light->SetSourceHeight(490);
            Fit(Light,Position,Direction,{1,.221f,.049f},Output,62.f,.64f,false);
        };
        for (int I=0; I<8; ++I)
        {
            const double X=(I+.5)*BayWidth;
            if (I%2)
            {
                const double S=I%4==1 ? -1. : 1.;
                auto* Light=NewObject<USpotLightComponent>(&Owner);
                Light->SetInnerConeAngle(9);
                Light->SetOuterConeAngle(23);
                Light->SetSourceRadius(87);
                Fit(Light,{X,26*S,48},{-8,-28*S,-46},{.72f,.86f,1},28500,88.f,2.8f,true);
            }
            else for (int S : {-1,1})
                if (IsGate(I,S)) Heat({X,38.*S,7.8},{0,-1.*S,-.1},4200);
        }
        Heat({353,0,10},{-1,0,-.08},8500);
    }

    void BlastDoor()
    {
        // Recessed firebox viewed from the negative Y side. Slotted ceramic
        // shutters leave a ragged line of white-hot refractory brick exposed.
        Box({0,50,10},{27,6,21},Soot,true);
        Box({0,46.9,8},{22,.3,15.5},Ember);
        for (int I=-7; I<=7; ++I)
        {
            const double X=I*1.42;
            const double H=Range(2.7,6.7);
            Box({X,46.41,H*.5},{1.39,.52,H},Fire);
            Box({X,46.07,1.27},{1.41,.17,Range(1.52,2.55)},Core);
            Box({X,44.45,9.4},{.39,3,14},Blackened);
        }
        for (int I=0; I<7; ++I)
        {
            const double Z=5.6+I*1.64;
            Box({0,43.3,Z},{21.2,2.68,1.19},Refractory,false,{0,0,13});
            Box({0,41.93,Z-.16},{21.4,.3,.23},Bronze);
        }
        for (double S : {-1.,1.})
        {
            Box({12*S,44,9},{3.2,5,21},Iron,true);
            Flue({12*S,41,1},{12*S,41,16},2.3,Blackened,3);
            Box({9*S,42,3},{.64,2,6},Iron);
            Box({12*S,39.82,14},{1.4,.2,.33},Beacon);
            for (int I=0; I<6; ++I)
                Box({12*S,39.84,2.5+I*1.6},{1.37,.28,.43},Oxide,false,{22*S,0,0});
        }
        Box({0,42,17},{29,6.2,2.1},Iron,true);
        Box({0,38.66,16.7},{25,.42,.31},Soot);
        for (int K=-5; K<=5; ++K) Box({K*2.26,38.43,16.7},{1.42,.19,.19},Sodium);
    }

    void Turbine(FVector P,double Diameter)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,0));
        const double D=Diameter;
        Pipe({0,-1,0},{0,2,0},D,Zinc);
        Pipe({0,-1.2,0},{0,0,0},D*.91,Soot);
        Pipe({0,-1.4,0},{0,0,0},D*.79,Blackened);
        Pipe({0,-2.5,0},{0,0,0},D*.26,Iron);
        Pipe({0,-2.6,0},{0,-2.45,0},D*.16,Bronze);
        for (int J=0; J<18; ++J)
        {
            const double A=J*20.;
            TGuardValue<FTransform> Vane(Local,Frame({0,0,0},0,A));
            Box({D*.27,-1.84,0},{D*.31,.6,D*.053},Zinc,false,{16,0,19});
            Box({D*.469,-1.21,0},{D*.038,.42,D*.015},Iron);
            if (J%3==0) Box({D*.29,-2.43,0},{D*.32,.24,.37},Iron);
        }
    }

    void ServiceBay(int I,int Side)
    {
        const double X=(I+.5)*BayWidth;
        TGuardValue<FTransform> Site(Local,Frame({X,0,0},Side<0?180:0));
        const bool Passage=I==1 || I==5;
        if (!Passage)
        {
            Box({0,58,12},{44,12,27},Blackened,true);
            if (IsGate(I,Side)) BlastDoor();
            else
            {
                Box({0,50,11},{28,6,22},Iron,true);
                Turbine({0,46.3,10},16);
                for (double S : {-1.,1.})
                    for (int J=0; J<3; ++J)
                    {
                        const double U=S*(10+J*1.7);
                        Flue({U,45,-1},{U,45,21},1.37,J==1?Bronze:Zinc,3);
                    }
                for (int J=-5; J<=5; ++J)
                    Box({J*1.2,43,1},{.22,.36,2.5},Soot);
            }
        }
        else
        {
            // Open service lanes to the outside. No invisible closure at the back.
            Box({0,51,24},{44,17,4},Iron,true);
            for (int K=-4; K<=4; ++K)
                Box({K*3.,42.2,23},{1.8,.7,.42},K%3?Arc:Soot);
        }
        Box({0,55,45},{45,15,47},Iron,true);
        for (double S : {-1.,1.})
        {
            const double A=17*S;
            Box({A,48,29},{5.1,9.4,62},Soot,true);
            Flue({A,41,-2},{A,41,59},3.8,Zinc,8,true);
            Flue({A+2.4,40,4},{A+2.4,40,64},1.13,Bronze,6);
            Box({A,41,2},{7,9,6},Refractory,true);
            Box({A,36.4,2},{5.2,.4,3.6},Blackened);
            for (int K=-3; K<=3; ++K)
                Box({A+K*.59,36.15,2},{.21,.17,3.2},Zinc);
            for (int K=1; K<=3; ++K)
                Girder({A,41,15.*K-7},{A,34,15.*K},1.25,1.12,Iron);
            Beam({A,39,25},{A,34,45},1.7,1.5,Oxide);
        }
        // Ribbed upper ducts, glazed control galleries and handrails.
        Box({0,45,47},{30,6,22},Soot,true);
        for (int J=-12; J<=12; ++J)
        {
            const double U=1.12*J;
            const double H=Range(6,12);
            Box({U,42,45+H*.5},{.61,1.44,H},J%4==0?Iron:Zinc);
            Box({U,41.65,38},{.91,.74,2.21},Chance(.76)?Soot:(I%2?Arc:Sodium));
            Box({U,41.62,35},{.91,.74,1.7},Chance(.83)?Soot:Sodium);
        }
        for (double H : {21.,41.})
        {
            Box({0,39,H},{45,10,1.36},Iron,true);
            Box({0,33.7,H},{45,.74,.53},Zinc);
            Box({0,33.28,H-.15},{45,.22,.17},Blackened);
            for (int J=-9; J<=9; ++J)
                Box({J*2.43,34,H+1.3},{.11,.11,1.45},Zinc);
            for (double Rise : {1.24,1.98})
                Box({0,34,H+Rise},{45,.13,.11},H==21?Oxide:Zinc);
            for (int J=-3; J<=3; ++J)
            {
                const double U=6.*J;
                Box({U,35,H-.88},{2.76,2,.62},Soot);
                if (Chance(.71)) Box({U,34.62,H-1.22},{2.33,.7,.13},I%2?Arc:Sodium);
            }
        }
        for (int J=0; J<4; ++J)
        {
            const double Z=24.2+J*2.49;
            Flue({-22.5,39,Z},{22.5,39,Z},J==1?2.85:1.91,
                 J==1?Oxide:(J==3?Alloy:Blackened),4);
        }
        for (int K=0; K<5; ++K)
        {
            const double Y=33+Range(-.85,.85);
            Wire({-22.5,Y,Range(20,25)},{22.5,Y,Range(18,24)},Range(3,11),Range(.047,.17));
        }
    }

    void Portal(double X)
    {
        TGuardValue<FTransform> Site(Local,Frame({X,0,0},0));
        for (double S : {-1.,1.})
        {
            Box({0,39*S,33},{5.7,6,68},Iron,true);
            Box({0,37*S,4},{8.7,9,9},Blackened,true);
            Box({0,37*S,8.6},{9.24,9.5,.55},Zinc);
            for (double A : {-2.5,2.5})
            {
                Box({A,35*S,35},{1.16,3,65},Zinc);
                Girder({A,36*S,25},{A,15*S,58},2.7,2.6,Iron,true);
                Flue({A,33.8*S,9},{A,33.8*S,31},.88,Blackened,4);
            }
            for (int K=0; K<9; ++K)
            {
                const double H=10.+K*6;
                const double Z=K%2?2.51:-2.51;
                Beam({Z,34*S,H},{-Z,34*S,H+6},1,.79,Iron);
                Box({0,34*S,H},{6,.85,.49},Soot);
                if (K%3==1) Box({0,33.5*S,H},{2.2,.22,.23},Sodium);
            }
            for (int K=0; K<6; ++K)
            {
                const double H=30.+K*4;
                const double Y=S*(36-(H-25)*.636);
                Box({0,Y,H},{6.75,1.25,.9},Blackened);
                Beam({2.5,Y,H},{-2.5,Y-2.54*S,H+4},.46,.63,Zinc);
            }
        }
        Box({0,0,63},{6.5,102,3.1},Soot,true);
        TGuardValue<FTransform> Truss(Local,Frame({0,-43,54},90));
        Lattice(86,5.5,8,11,Iron);
    }

    void RoofBay(int I)
    {
        const double X=(I+.5)*BayWidth;
        TGuardValue<FTransform> Site(Local,Frame({X,0,0},0));
        for (double S : {-1.,1.})
        {
            Box({0,35*S,65},{45,35,2},Blackened,true);
            Girder({-22.5,22*S,60},{22.5,22*S,60},4,4,Iron);
            Flue({-22.5,31*S,52},{22.5,31*S,52},4.3,Zinc,4);
            Flue({-22.5,27*S,56},{22.5,27*S,56},2.4,Oxide,3);
            for (int K=-5; K<=5; ++K)
                Box({K*4.,35*S,63},{1.1,34,.82},Iron);
        }
        if (I%2)
        {
            // A slit between roof sheets casts stripes through the cold air.
            const double S=I%4==1?-1.:1.;
            for (int K=-5; K<=5; ++K)
                Box({K*4.,0,65},{K%3==0?1.3:.46,37,1.61},Zinc);
            Box({0,26*S,51},{11,6,3.2},Iron);
            for (int K=-2; K<=2; ++K)
                Box({K*2.,26*S,49.3},{1.64,4,.41},Arc);
            for (int K=-2; K<=2; ++K)
            {
                const double U=9.*K;
                Wire({U,34,Range(52,61)},{U+Range(-9,9),-34,Range(53,61)},Range(9,18),Range(.11,.32));
            }
        }
        else
        {
            Box({0,0,65.1},{45,35,2.3},Iron,true);
            for (int K=-5; K<=5; ++K)
                Box({K*3.,0,63},{.91,37,2.1},Zinc);
            // Suspended process bridge and battered corrugated sides.
            const double Z=I==4 ? 43. : 37.;
            Box({0,0,Z},{8.6,76,2.3},Blackened,true);
            for (double S : {-1.,1.})
            {
                Box({4.3*S,0,Z+3},{.44,76,4.4},Iron);
                for (int K=-6; K<=6; ++K)
                {
                    const double Y=5.6*K;
                    Box({4.65*S,Y,Z+2.9},{.52,.37,5.7},Zinc);
                    Beam({4.7*S,Y,Z},{4.7*S,Y+5.6,Z+5},.36,.36,Zinc);
                    if (K%3==0) Box({4.6*S,Y+2.4,Z+3.1},{.32,3.6,.94},Sodium);
                }
                for (double Y : {-28.,-12.,12.,28.})
                    Pipe({3.5*S,Y,Z+4},{3.5*S,Y,64},.42,Zinc);
                Box({4.41*S,0,Z+5.4},{1.1,78,.84},Refractory);
            }
            for (int J=-2; J<=2; ++J)
                Flue({J*1.55,-36,Z-1.8},{J*1.55,36,Z-1.8},1.22,J%2?Iron:Oxide,5);
            for (int K=-1; K<=1; ++K)
                Wire({K*1.7,-34,Z-1},{K*1.7,34,Z-1},Range(2.4,4.6),.16);
        }
    }

    void Furnace()
    {
        TGuardValue<FTransform> Site(Local,Frame({ShopX,ShopY,0},0));
        for (int I=0; I<8; ++I)
        {
            Portal(I*BayWidth);
            for (int S : {-1,1}) ServiceBay(I,S);
            RoofBay(I);
        }
        Portal(360);
        // Damaged transfer crane at the mouth of the works. Only the upper
        // stage of the original loading gantry survives on the right side.
        {
            TGuardValue<FTransform> Boom(Local,Frame({-3,-41,40},90,-4));
            Lattice(74,8,9,11,Iron);
            Box({30,0,8.5},{61,9,2.1},Zinc);
            for (int I=0; I<10; ++I)
            {
                const double Y=Range(-4,4);
                Beam({63,Y,8},{Range(72,83),Y,Range(2,10)},.34,.61,Blackened);
            }
            Wire({4,-3,4},{55,-3,5},8,.19);
        }
        for (double S : {-1.,1.})
        {
            for (int J=0; J<3; ++J)
            {
                const double Y=S*(46.+J*6);
                Flue({-32,Y,-2},{-5,Y,31},4.8,J%2?Blackened:Iron,5,true);
                Flue({-5,Y,30},{5,Y,31},4.94,Iron,2);
                Box({-31,Y,1.06},{13,6,3},Cement,true);
            }
            Box({-5,S*44,26},{5,22,5.7},Blackened,true);
            for (int J=-5; J<=5; ++J)
                Box({-7.58,S*(44+J*1.94),26},{.26,.84,3.72},Ochre,false,{0,0,25*S});

            // Debris in the kerbs, clear of the sixty-metre battle lane.
            for (int I=0; I<24; ++I)
            {
                const double X=7.5+I*14.95;
                const FVector A(X,34.6*S,.2);
                for (int K=0; K<15; ++K)
                {
                    const double D=Range(.08,.7);
                    Box(A+FVector(Range(-6,6),Range(-2,2),-.12),{D*2.9,D,D*.57},Scrap(),
                        false,{Range(-16,14),Range(-48,43),Range(-61,58)});
                }
                if (I%3==0)
                {
                    Box(A,{7.8,2.42,1.83},Blackened,true);
                    Box(A+FVector(0,0,1.03),{8,2.73,.33},Zinc);
                    for (int K=-3; K<=3; ++K)
                        Box(A+FVector(K*1.09,-1.236*S,.29),{.54,.14,1.2},Ochre,false,{34,0,0});
                }
            }
        }
        // One seized hoist remains canted above the railbed. Carries a length
        // of perforated charge chute held off the flight path by its safety sling.
        {
            TGuardValue<FTransform> Chute(Local,Frame({145,-29,39},51,18,12));
            Lattice(28,5,4,7,Oxide);
            Box({14,0,3.3},{27,4.6,1.4},Blackened);
            for (int K=0; K<9; ++K)
                Box({2.+K*3,0,.45},{2.21,5.1,1.2},Zinc);
            for (double S : {-1.,1.})
            {
                Pipe({2,S*2,1},{7,S*2,20},.24,Iron);
                Pipe({26,S*2,1},{31,S*2,20},.24,Iron);
                Wire({0,S*2,4},{28,S*2,4},10,.23);
            }
        }
        {
            TGuardValue<FTransform> End(Local,Frame({318,0,0},-90));
            BlastDoor();
            for (double S : {-1.,1.})
            {
                Box({24*S,52,31},{19,17,66},Iron,true);
                for (int K=0; K<3; ++K)
                    Flue({(17+K*6)*S,43,0},{(17+K*6)*S,43,56},5,Zinc,9,true);
            }
            Box({0,51,44},{40,12,51},Blackened,true);
            Turbine({0,43,35},25);
            for (int I=-6; I<=6; ++I)
                Box({2.*I,44,52},{1.75,4,5.16},I%4==0?Soot:Sodium);
        }
        // Wet plate floor with expansion joints, hinge cleats and grated drains.
        Box({180,0,-.64},{360,93,1.32},Blackened);
        for (int I=0; I<60; ++I)
        {
            const double X=3.+I*6;
            Box({X,0,-.21},{5.94,5.52,.56},Chance(.76)?Scuffed:Blackened);
            for (double S : {-1.,1.})
            {
                for (int K=0; K<4; ++K)
                    Box({X,S*(7.5+K*8),-.22},{5.93,7.93,.56},Chance(.71)?Iron:Scuffed);
                Box({X,3.16*S,.053},{5.985,.64,.09},Soot);
                Box({X,3.16*S,.102},{5.995,.28,.069},Alloy);
                for (double T : {-2.73,2.73})
                    Box({X+T,3.16*S,.086},{.31,1.46,.041},Blackened);
                Box({X,12*S,.076},{5.9,1.42,.044},Soot);
                for (int J=0; J<12; ++J)
                    Box({X-2.75+.5*J,12*S,.109},{.13,1.27,.04},Zinc);
                Box({X+1.5,13.46*S,.089},{2.8,.19,.029},Ochre);
                if (I%3==0) Box({X,12*S,.119},{2.17,.31,.09},Ember);
            }
        }
    }

    void Districts()
    {
        // Furnace. The old melt shop still draws power from its backup boilers.
        for (double S : {-1.,1.})
        {
            Mill({682,-560+126*S,0},0,5,true);
            Mill({789,-560+126*S,0},0,4,true);
            for (int I=0; I<3; ++I)
                Stack({632.+I*42,-560+176*S,0},Range(161,225),Range(12,18),true);
        }
        Mill({895,-560,0},90,9,true);
        Rails({251,-560,0},0,18);
        Furnace();

        // Sluice. A collapsed pressure main lies below the dam's spillways.
        for (int I=0; I<7; ++I)
        {
            const double Y = 410.+I*78;
            const double H = Range(77,116);
            Box({661,Y,H/2-2},{57,78,H+4},Cement,true);
            Box({627,Y,H-2},{24,74,16},Iron,true);
            for (double Offset : {-19.,19.})
            {
                FVector Base(570,Y+Offset,-4), Top(619,Y+Offset,H);
                Pipe(Base,Top,22,Iron,true);
                for (int K=1; K<7; ++K)
                    Pipe(FMath::Lerp(Base,Top,K*.14),FMath::Lerp(Base,Top,K*.14+.025),24.5,Zinc);
                Box({612,Y+Offset,H+6},{1,7,1.5},Arc);
            }
        }
        Wreck({469,783,0},160,82);
        Viaduct({355,560,0},-9,62,5,-45);
        Viaduct({219,582,0},171,62,4,-13);
        Mill({291,813,0},-23,5);

        // Drydock. Containers are stacked to the rig's shoulder height.
        Rails({-953,510,0},0,68);
        for (double S : {-1.,1.})
        {
            for (int I=0; I<3; ++I)
            {
                const double X = -685.+I*203;
                Crane({X,510+130*S,0},-90*S+Range(-14,14),Range(78,110));
                for (int J=0; J<4; ++J)
                {
                    const int High = Random.RandRange(1,3);
                    for (int K=0; K<High; ++K)
                        Freight({X+J*13,510+89*S,K*2.94},0,Scrap());
                }
            }
        }
        Mill({-827,535,0},93,5);
        Mill({-810,405,0},93,7);
        Mill({-516,743,0},-7,4);
        Viaduct({-707,257,0},-18,35,4,-22);

        // Relay. One ring stands, the next is listing into the drift.
        Relay({-784,-556,0},65,6);
        Relay({-573,-694,0},22,-33);
        Relay({-520,-358,0},-25,15);
        Wreck({-816,-398,0},37,55);
        Mill({-719,-311,0},14,3);
        Mill({-370,-607,0},-12,4);
        Viaduct({-408,-136,0},-113,48,6,-32);

        Crossing({300,-198,0},-17);
        Crossing({363,363,0},22);
        Crossing({-205,-199,0},35);
        Crossing({-245,312,0},41);
        Crossing({385,-761,0},-54);
        Crossing({-953,-150,0},86);
    }

    void Pylon(FVector P,double Heading,double Lean)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading,Lean));
        for (double S : {-1.,1.})
        {
            for (double T : {-1.,1.})
            {
                Box({7*S,7*T,1},{3.8,3.8,8},Cement,true);
                Beam({7*S,7*T,2},{S,T,76},.83,.82,Iron,true);
                for (int J=0; J<10; ++J)
                {
                    const double R=7.-J*.6, U=R-.6;
                    const double Z=2.+J*7.4;
                    Beam({R*S,R*T,Z},{-U*S,U*T,Z+7.4},.39,.43,Zinc);
                    Beam({R*S,R*T,Z},{U*S,-U*T,Z+7.4},.34,.42,Iron);
                    if (T>0) Box({S*R,0,Z},{.64,2*R,.63},Blackened);
                    if (S>0) Box({0,T*R,Z},{2*R,.64,.51},Zinc);
                }
            }
            for (int J=0; J<3; ++J)
            {
                const double Z=41.+J*12;
                Beam({0,0,Z},{0,S*18,Z},1.24,1.3,Zinc);
                Beam({0,0,Z+8},{0,S*18,Z},.62,.64,Iron);
                Beam({0,0,Z-6},{0,S*12,Z},.42,.46,Blackened);
                for (int K=0; K<5; ++K)
                    Box({0,S*16,Z-.71-K*.58},{.96,.96,.29},Alloy);
                Pipe({0,S*16,Z-4},{0,S*16,Z},.37,Iron);
            }
            Box({S,S,76.16},{.55,.55,1.12},Beacon);
        }
    }

    void GridLine(FVector P,double Heading,int Count,double Step)
    {
        TGuardValue<FTransform> Line(Local,Frame(P,Heading));
        for (int I=0; I<Count; ++I)
        {
            const double X=I*Step, Lean=I==Count-1?19:0;
            Pylon({X,0,0},0,Lean);
            if (I==0) continue;
            for (double S : {-1.,1.})
            for (int J=0; J<3; ++J)
            {
                const double Z=37.+J*12;
                const FVector End=FVector(X,0,0)+FRotator(Lean,0,0).RotateVector({0,16*S,Z});
                const FVector A(X-Step,16*S,Z);
                if (I==Count-1 && (J==2 || S<0))
                {
                    const FVector Fault(X-Step*.42,16*S,-.26);
                    Wire(A,Fault,Range(9,19),.16);
                    Wire(End,Fault+FVector(13,4,0),14,.19);
                }
                else
                    Wire(A,End,Range(11,17),.22);
            }
        }
    }

    // Articulated skyline around the foundry, with progressively larger airborne
    // layers. The exposed girders read in silhouette against the blowing snow.
    void Spire(FVector P,double Direction,int Stages)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Direction));
        const double Top=Stages*47.;
        Box({0,0,Top*.5-1},{56,58,Top+4},Blackened,true);
        for (double S : {-1.,1.})
        {
            for (double D : {-1.,1.})
            {
                const double X=31*S, Y=31*D;
                Box({X,Y,Top*.5},{11,11,Top+11},Zinc,true);
                Flue({X*1.26,Y,0},{X*1.26,Y,Top},6,Iron,Stages*3,true);
                Flue({X,Y*1.18,0},{X,Y*1.18,Top},4.5,Alloy,Stages*3,true);
                Box({X,Y,Top+6},{1.62,1.62,3},Beacon);
                Girder({56*S,52*D,-3},{31*S,31*D,74},9,8,Cement,true);
            }
        }
        for (int J=0; J<Stages; ++J)
        {
            const double Z=J*47.+33;
            const double D=Range(39,54), L=Range(42,76);
            Box({0,0,Z},{2*L,2*D,8},Iron,true);
            Box({0,0,Z+4.86},{2*L+4.2,2*D+3,2.23},Zinc);
            for (double S : {-1.,1.})
            {
                for (int K=-2; K<=2; ++K)
                {
                    const double X=K*17.;
                    Beam({X,S*25,Z-21},{X,S*D,Z},3.2,4,Iron);
                    Box({X,(D-7)*S,Z+13},{15,17,Range(9,22)},Scrap());
                    Box({X,D*S,Z+14},{13,4,2.8},Soot);
                    if (Chance(.63))
                        for (int W=-2; W<=2; ++W)
                            Box({X+W*2.4,(D+2)*S,Z+14},{1.7,.7,1.7},Chance(.5)?Sodium:Iron);
                }
                for (double T : {-1.,1.})
                {
                    const double Y=T*23;
                    Girder({28*S,Y,Z-19},{L*S,Y,Z},4,5,Blackened);
                    Box({(L-6)*S,Y,Z+10},{14,11,11},Iron);
                    Box({(L+1.3)*S,Y,Z+11},{.6,6,1},Sodium);
                    Pipe({-L,Y,Z-4},{L,Y,Z-4},3.2,Zinc);
                }
            }
            if (J%3==1)
            {
                TGuardValue<FTransform> Arm(Local,Frame({0,-24,Z+6},J%2?0:180,Range(-5,6)));
                Lattice(L+61,19,11,14,Iron);
                Wire({16,0,39},{L+57,0,11},1.65,.35);
                Box({L+58,0,11.7},{2,20,1.8},Oxide);
                Box({L+58,0,13},{1.5,1.5,1.5},Beacon);
            }
        }
        Stack({-14,-8,Top},64,14);
        Stack({3,9,Top},43,18);
    }

    void IceShelf(FVector P,double Heading,double Size)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading));
        const double S=Size;
        for (int J=0; J<13; ++J)
        {
            const double X=Range(-30,30)*S, Y=Range(-12,12)*S;
            const double L=Range(12,29)*S, H=Range(2,9)*S;
            const FVector Pivot(X,Y,-H*.29);
            const FRotator R(Range(2,21),Range(-16,16),Range(-16,16));
            Box(Pivot,{L,Range(5,13)*S,H},J%4?Permafrost:Cement,true,R);
            Add(Drift,Snow,{X+L*.15,Y,-H*.67},{L*1.38,18*S,H*2.71},
                FRotator(R.Pitch*.75,R.Yaw,R.Roll*.7).Quaternion(),false);
        }
        for (int J=0; J<38; ++J)
        {
            const double X=Range(-39,39)*S, Y=Range(-23,23)*S;
            const double R=Range(.6,4)*S;
            Box({X,Y,-.3*R},{R*2.7,R,R},Chance(.83)?Permafrost:Zinc,
                R>2.2,{Range(-12,28),Range(-21,41),Range(-41,38)});
        }
    }

    void Exterior()
    {
        // Every large landmark is placed, keeping the launch rail and objective
        // paths clear. Smaller dressing has an independent repeatable seed.
        Random.Initialize(983117);
        Crawler({67,-38,0},169);
        Crawler({339,134,0},-14);
        Crawler({-584,460,0},152);
        Crawler({792,-315,0},-172);
        Crawler({-709,-625,0},23);
        Crawler({389,824,0},31);
        ViaductDebris({136,-101,0},187);
        ViaductDebris({34,76,0},157);
        ViaductDebris({-131,-176,0},32);
        ViaductDebris({-627,610,0},156);
        ViaductDebris({349,-501,0},172);
        ViaductDebris({364,759,0},-155);
        ViaductDebris({-822,-549,0},-111);
        // Near piles and civil machinery are at least thirty metres from spawn.
        Midden({48,37,0},28,1.04);
        Midden({59,-38,0},-10,.91);
        Midden({103,-26,0},8,1.26);
        Midden({83,46,0},4,1.3);
        Midden({147,54,0},11,1.27);
        Midden({152,-31,0},-12,1.1);
        Midden({207,-16,0},0,.94);
        Midden({201,69,0},0,1.4);
        Midden({261,121,0},-13,.92);
        Midden({311,-54,0},24,1.23);
        Midden({339,124,0},16,1.42);
        Midden({-75,-37,0},-53,1.53);
        for (int I=0; I<37; ++I)
        {
            const FVector P(Range(-990,990),Range(-990,990),0);
            if (!NearSite(P,127)) Midden(P,Range(0,360),Range(1.2,1.68));
        }

        // Distant towers appear behind the salvager, instead of blocking the
        // broken viaduct in the forecourt. Leave a bright gap to the south.
        Spire({442,-269,0},-8,6);
        Spire({611,-187,0},7,8);
        Spire({567,147,0},3,7);
        Spire({-276,745,0},-7,6);
        Spire({-831,218,0},9,9);
        Spire({-925,-533,0},-12,7);
        Spire({-187,-833,0},11,6);
        Spire({760,-820,0},8,8);
        Spire({903,369,0},18,6);
        Spire({801,941,0},8,8);

        // Power is distributed in two broken loops around the central yard.
        GridLine({-125,-116,0},-7,4,123);
        GridLine({-129,162,0},30,3,152);
        GridLine({312,-417,0},4,3,118);
        GridLine({-821,-350,0},-161,3,109);
        GridLine({-686,802,0},-3,3,107);
        GridLine({236,469,0},-6,3,153);
        GridLine({752,142,0},88,5,121);

        for (FVector P : {FVector(112,-202,0),FVector(264,-229,0),FVector(16,179,0),
             FVector(-89,-257,0),FVector(-205,-383,0),FVector(-560,-97,0),
             FVector(-297,431,0),FVector(-672,320,0),FVector(97,648,0),FVector(392,927,0),
             FVector(828,549,0),FVector(811,22,0),FVector(232,-716,0),FVector(128,-533,0),
             FVector(-231,-960,0),FVector(-591,-831,0),FVector(-947,-168,0)})
            IceShelf(P,Range(-34,17),Range(.9,1.7));

        for (double S : {-1.,1.})
            for (int I=0; I<7; ++I)
            {
                TGuardValue<bool> KeepApproaches(bEmit,I<2 || I>4);
                IceShelf({-942.+I*301,S*1118,0},Range(-21,22),Range(2.1,3.12));
                IceShelf({S*1110,-952.+I*317,0},Range(70,115),Range(2.13,3.46));
            }
    }

    static FVector AtGrade(double X,double Y)
    {
        return {X,Y,BasinTerrain::Height(X,Y)};
    }

    // A surviving section of long-distance freight rail. The cut faces all
    // point towards the breach. Heights are absolute, so each pier is cut to
    // the ground beneath it rather than following the grade of the valley.
    void HighLine(FVector End,double Heading,int Spans,double Height)
    {
        TGuardValue<FTransform> Site(Local,Frame(End,Heading));
        const double Z=Height-End.Z;
        constexpr double Pitch=126;
        for (int I=0; I<=Spans; ++I)
        {
            const double X=I*Pitch;
            const FVector P=Local.TransformPosition({X,0,0});
            const double Foot=BasinTerrain::Height(P.X,P.Y)-End.Z;
            if (Foot<Z-6 && BasinTerrain::RoadDistance(P.X,P.Y)>35)
            {
                Box({X,0,Foot-2},{20,32,17},Cement,true);
                for (double S : {-1.,1.})
                {
                    const double Y=6*S;
                    Beam({X,Y,Foot-1},{X,Y,Z-3},6.2,8.6,Iron,true);
                    Box({X-4.2,Y,(Foot+Z)*.5},{1.5,4.8,Z-Foot},Zinc);
                    Box({X,6*S,Foot+6},{12,10,3.7},Blackened,true);
                    Beam({X,Y,Z-18},{X,S*17,Z-3},4,4,Iron,true);
                    Pipe({X+4,Y+S*2.9,Foot},{X+4,Y+S*2.9,Z-4},1.2,Zinc);
                }
                Box({X,0,Z-5},{12,37,3.7},Soot,true);
                Box({X,0,Z-3},{8,42,1.2},Zinc);
            }
            if (I>=Spans) break;
            Box({X+63,0,Z},{126,29,3.67},Blackened,true);
            Box({X+63,0,Z+1.89},{126,32,.64},Cement);
            for (double S : {-1.,1.})
            {
                Box({X+63,S*14,Z-1},{126,3.7,5},Iron);
                Box({X+63,S*14,Z-3.3},{126,4.7,.68},Zinc);
                Box({X+63,S*5,Z+2.32},{126,.63,.31},Iron);
                Pipe({X,S*15.7,Z},{X+126,S*15.7,Z},1.72,Soot);
                for (int J=0; J<12; ++J)
                {
                    const double A=X+J*10.5;
                    Box({A,S*15.32,Z},{.89,3,4.72},Zinc);
                    Box({A,S*16.86,Z+.21},{.6,.2,.42},J%5==0?Sodium:Soot);
                    if (J%3==0) Box({A,S*14,Z+4.5},{.64,.64,5},Iron);
                }
                if (I%2==0)
                {
                    Box({X,S*15,Z+5.9},{1.2,1.2,10},Zinc);
                    Box({X,S*15,Z+11},{.71,.71,.81},Beacon);
                    Wire({X,S*15,Z+10},{X+126,S*15,Z+6.6},3.5,.12);
                }
            }
            for (int K=0; K<12; ++K)
                Box({X+K*10.5,0,Z-2.41},{1.34,27,1.75},Iron);
        }
        // Floor channels and reinforcement exposed by the sheared end.
        Box({-13,0,Z},{26,29,3.84},Iron,true);
        for (int J=-6; J<=6; ++J)
        {
            const double Y=J*2.21, L=Range(26,64);
            const FVector A(-21,Y,Z-1), B(-L,Y,Z+Range(-4,2));
            Girder(A,B,1.11,2.16,Scrap());
            Beam(B,B+FVector(Range(-8,-2),Range(-1.5,1.5),Range(-9,1)),.35,.37,Zinc);
            if (J%3==0) Wire(A,B,Range(7,19),.22);
        }
    }

    void ShearedRail(FVector P,double Heading,double Incline,double Twist,double L)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading,Incline,Twist));
        for (double S : {-1.,1.})
        {
            const double Y=8*S, Top=L*Range(.79,.97);
            Girder({-16,Y,0},{Top,Y,0},4.3,4.8,Iron,true);
            Flue({-15,Y,-4},{Top-3,Y,-4},2.6,Blackened,7);
            Beam({0,Y,4},{Top-6,Y,4},1.21,.91,Zinc);
            Beam({Top-6,Y,4},{L,Y+Range(-3,2),2.6},1.3,.91,Iron);
            Wire({L*.23,Y,-2},{Top,Y,-1},L*.17,.38);
            for (int J=0; J<6; ++J)
                Beam({Top-1,Y+Range(-2,2),.1},{Top+Range(2,13),Y+Range(-2,2),Range(-3,2)},
                     .4,.51,Soot);
        }
        for (int J=0; J<10; ++J)
        {
            const double X=J*L*.091;
            Girder({X,-9,1},{X,9,1},2.1,1.95,Zinc);
            if (J<4 || J==7)
                Box({X+.04*L,0,2.45},{.083*L,19,1.7},Cement,true);
            if (J<9)
                Beam({X,-8,-2},{X+.091*L,8,-2},1.13,1.5,Iron);
        }
        Box({L*.76,-1,-5},{9,20,5.27},Blackened,true);
        Girder({L*.76,-1,-5},{L*.86,2,-21},5.44,6.85,Cement,true);
    }

    // Massive trunnions carry the two ends of a transfer conveyor. The intake
    // and spinning impeller are recessed into the face of each plinth.
    void BridgePier(int Side)
    {
        TGuardValue<FTransform> Head(Local,Frame(Pier(Side),0));
        Box({0,0,-96},{43,45,22},Cement,true);
        Box({0,0,-82},{36,43,9},Iron,true);
        Box({0,1,-53},{24,29,54},Soot,true);
        for (double S : {-1.,1.})
        {
            for (double D : {-1.,1.})
            {
                const double X=12*S, Y=14*D;
                Girder({17*S,Y,-87},{X,Y,-11},4.8,6,Iron,true);
                Flue({X*1.16,Y,-81},{X*1.16,Y,-22},2.6,Zinc,8);
                Girder({X,Y,-29},{0,Y,-3},4.1,3.4,Blackened,true);
                Box({X,Y,-26},{6.2,6.2,5},Oxide);
                Box({X,Y,-26.7},{6.34,6.34,.62},Ochre);
                for (int K=0; K<5; ++K)
                    Box({X,Y,-55.+K*5},{4.5,4.6,.74},Alloy);
            }
            const double U=S*15;
            Box({0,U,-7},{16,5,16},Zinc,true);
            Pipe({0,U,0},{0,23*S,0},13,Iron,true);
            Pipe({0,S*22.5,0},{0,24*S,0},9.6,Blackened);
            Pipe({0,24*S,0},{0,24.7*S,0},7.8,Oxide);
            Pipe({0,24.7*S,0},{0,25*S,0},4.2,Iron);
            for (int K=0; K<12; ++K)
            {
                const FVector Axis=FRotator(30.*K,0,0).Vector();
                Pipe(Axis*5.5+FVector(0,S*22,0),Axis*5.5+FVector(0,S*23.45,0),.72,Alloy);
            }
            Box({0,15*S,7},{4,4,14},Blackened);
            Box({0,15*S,15.6},{.66,.66,3.8},Iron);
            Box({0,15*S,17.8},{.73,.73,.64},Beacon);
            for (int J=0; J<3; ++J)
            {
                const double Z=-73.+J*28;
                Box({0,18*S,Z},{38,7,2.8},Iron,true);
                Box({0,18*S,Z+1.4},{38.6,7.2,.42},Zinc);
                for (double T : {2.65,3.35}) Box({0,21*S,Z+T},{38,.12,.12},Blackened);
                for (int K=-8; K<=8; ++K)
                {
                    Box({2.31*K,21*S,Z+2.56},{.12,.12,2.03},Iron);
                    if ((K+1)%4==0) Box({2.31*K,21.6*S,Z},{2.2,.27,.41},Sodium);
                }
            }
            for (int J=0; J<6; ++J)
            {
                const double Z=-35.+J*2.32;
                Box({0,U,Z},{17.5,1.8,1.21},Iron,false,{0,0,S*22});
            }
        }
        // The intake doubles as a maintenance lamp. Backlight shows through
        // the moving blades and through the grille at oblique angles.
        Pipe({0,-13.5,-57},{0,-16,-57},21.7,Soot);
        Pipe({0,-16,-57},{0,-16.16,-57},18.9,Ember);
        for (int I=0; I<36; ++I)
        {
            TGuardValue<FTransform> Rim(Local,Frame({0,0,-57},0,I*10.));
            Box({10,-18,0},{1.42,5.2,1.94},Blackened);
            Box({10,-20.66,0},{1.6,.32,1.95},I%9==0?Ochre:Zinc);
            if (I%6==0) Beam({0,-20.7,0},{9.71,-20.7,0},.37,.33,Soot);
        }
        Pipe({0,-20.2,-57},{0,-21.1,-57},4.26,Zinc);
        Pipe({0,-21.1,-57},{0,-21.45,-57},3.63,Blackened);
    }

    void Impeller()
    {
        Pipe({0,-1.2,0},{0,1.1,0},4.5,Iron);
        for (int J=0; J<11; ++J)
        {
            TGuardValue<FTransform> Vane(Local,Frame(FVector::ZeroVector,0,J*(360./11.)));
            Box({4.1,0,0},{6.65,.49,1.5},Soot,false,{-11,0,27});
            Box({7.11,0,-1.18},{3.7,.49,2.92},Iron,false,{-19,0,17});
            Box({8.42,-.29,-1.64},{.33,.33,2.73},J%4==0?Ochre:Zinc,false,{-19,0,17});
        }
    }

    // Built as a rigid half-span. All railings, pipe bundles, inspection access
    // ways and the suspended motor carriage share the bearing's local transform.
    void ConveyorLeaf(int Side)
    {
        Random.Initialize(45371+Side);
        Box({49.5,0,-.13},{98.9,22,2.26},Blackened,true);
        for (double S : {-1.,1.})
        {
            const double Y=S*9;
            Girder({1,Y,-8},{98,Y,-8},2.14,2.45,Iron,true);
            Box({49.5,Y,1.01},{98.94,2.5,.59},Zinc);
            Flue({0,S*7,-5},{98,S*7,-5},2.7,Iron,8);
            Flue({0,S*4,-3.2},{98,S*4,-3.2},1.77,Zinc,9);
            for (int K=0; K<9; ++K)
            {
                const double X=K*11.;
                Girder({X,Y,-8},{X+11,Y,-1},1.24,1.44,Oxide);
                Beam({X,Y,-1},{X+11,Y,-8},1.09,1.24,Zinc);
                Box({X+5.42,S*10.63,.37},{10.75,2,1.64},Iron);
                Box({X+5.42,S*11.71,.23},{9.41,.21,.94},Soot);
                if (K%2==0) Box({X+5.42,S*11.85,.23},{3.52,.14,.31},Sodium);
                Box({X+5.5,S*4.85,1.2},{10.92,6.13,.77},Scuffed);
                Box({X+5.5,S*4.85,1.68},{11,.62,.34},Alloy);
                for (int N=0; N<4; ++N)
                    Box({X+N*2.75,S*10.86,2.34},{.17,.17,2.18},Zinc);
                for (double Z : {2.56,3.41}) Box({X+5.5,S*10.86,Z},{11,.14,.14},Iron);
                if (K%3==1)
                {
                    Box({X,Y,5.2},{.91,1.2,10},Iron);
                    Box({X,Y,9.4},{1.31,1.6,.91},Zinc);
                    Box({X,Y,10.1},{.64,.64,.77},Beacon);
                    Wire({X,Y,9},{FMath::Min(97.,X+32),Y,2.1},7.1,.21);
                }
                if (K!=8) Wire({X,Y,-8},{X+11,Y,-8},Range(.8,6.1),.17);
            }
            for (int J=0; J<7; ++J)
                Beam({95,S*Range(3,9),-.8},{99+Range(-.9,3),S*Range(3,9),Range(-2.7,1)},.64,.42,Scrap());
        }
        for (int I=0; I<9; ++I)
        {
            const double X=5.5+I*11.;
            Box({X,0,1.44},{10.6,3.32,.88},Iron);
            Beam({X,-9,-7.8},{X,9,-7.8},1.23,1.1,Blackened);
        }
        const double Cab=Side?24:57;
        Box({Cab,0,-10.8},{18,12,4.2},Zinc,true);
        for (double S : {-1.,1.})
        {
            Box({Cab,S*5.5,-13},{14,2,5},Iron);
            for (int K=-2; K<=2; ++K)
                Box({Cab+K*2.7,S*6.61,-13},{2.2,.35,1.7},Chance(.47)?Sodium:Blackened);
            Wire({Cab-8,S*4,-10},{Cab+8,S*4,-10},6,.44);
        }
    }

    // The ore quay is viewed from below. A deep overhang of broken loading
    // rails leaves exposed pipes, hose loops and a silhouette of torn flanges.
    void OreQuay(FVector P,double Heading,int Bays,double Projection)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading));
        for (int I=0; I<Bays; ++I)
        {
            const double X=I*32.;
            const double Roof=Range(123,154);
            Box({X,24,Roof*.5-6},{31.9,56,Roof+18},Soot,true);
            Box({X,3,19},{32,42,49},Iron,true);
            Girder({X-13,-15,-11},{X-13,-3,Roof},5.6,5.3,Zinc,true);
            Flue({X-6,-9,-11},{X-6,-9,Roof+6},6.8,Iron,11);
            Flue({X,-11,-11},{X,-11,Roof+11},3.3,Blackened,8);
            Box({X+8,-6,53},{11,8,51},Zinc);
            for (int K=0; K<12; ++K)
            {
                const double Z=31.+K*3.8;
                Box({X+8,-10.51,Z},{10,1,2.66},Soot);
                Box({X+8,-11,Z+.88},{10,1.7,.27},Iron,false,{0,0,23});
                if ((K+I)%7==0) Box({X+8,-11.1,Z-.84},{7,.16,.36},Sodium);
            }
            for (double Z : {24.,56.,88.,113.})
            {
                const double L=Range(17,29);
                Box({X,-L*.5,Z},{31.99,L,4.2},Iron,true);
                Box({X,-L*.5,Z+2.3},{31.99,L+2.7,1.1},Zinc);
                Box({X,-L,Z-.4},{31.98,1.52,1.46},Soot);
                for (int K=0; K<4; ++K)
                {
                    const double U=X-12.+K*8;
                    Beam({U,-4,Z-18},{U,-L,Z-1.7},1.72,2.32,Blackened);
                    Box({U,-L-1.4,Z-.51},{6.3,.58,.52},Chance(.14)?Sodium:Iron);
                    Box({U,-L,Z+5.1},{.24,.32,4.52},Soot);
                }
                for (double H : {5.,7.}) Box({X,-L,Z+H},{31.97,.16,.21},Iron);
            }
            if (I%3==1) Stack({X,28,Roof-4},Range(24,54),Range(7,16));
            const double Long=Projection*(I==Bays-1?1.:Range(.49,.96));
            for (int J=0; J<3; ++J)
            {
                const double U=X-10.+J*10, L=Long*Range(.77,1.05);
                const double Z=94.+J*1.7;
                Girder({U,2,Z},{U,-L,Z-3.2},3.44,5.12,Blackened,true);
                Girder({U,-2,Z-42},{U,-L*.67,Z-4},2.65,3.53,Iron,true);
                Flue({U+2.4,-5,Z-4.7},{U+2.4,-L*.91,Z-7},1.81,Iron,7);
                for (int K=1; K<=9; ++K)
                {
                    const double V=-L*K*.103;
                    Box({U,V,Z+2.6+V*.04},{10.13,1.18,1.7},Zinc);
                    if (K<7 || Chance(.37))
                        Box({U,V,Z+3.43+V*.04},{9.92,L*.104,1.33},Iron,false,{0,0,-2});
                    Beam({U-3.7,V,Z-6.82},{U+3.7,V-L*.115,Z-3.7},.83,.91,Iron);
                }
                for (int K=0; K<5; ++K)
                {
                    const FVector A(U+Range(-1,1),-L+4,Z-3);
                    Beam(A,A+FVector(Range(-2,2),-Range(5,24),Range(-5,3)),.53,.65,Scrap());
                }
                if (J==1)
                {
                    Wire({U,0,Z-4},{U,-L*.94,Z-4.5},Range(12,26),.21);
                    Wire({U,0,Z-5},{U,-L*.94,Z-5.5},Range(13,28),.44);
                }
            }
        }
    }

    // Flensed hull of a tipped ore elevator. Its box girders taper together
    // towards the broken nose. The diagonal stays are exposed through the skin.
    void RibbedWreck(FVector P,double Heading,double Pitch,double Roll,double Length)
    {
        TGuardValue<FTransform> Hull(Local,Frame(P,Heading,Pitch,Roll));
        auto Strake=[Length](double F,double S,double Z)
        {
            return FVector(F*Length,S*(18.-F*13.),Z*(12.1-F*10)-F*F*4);
        };
        for (double S : {-1.,1.})
        {
            for (double Z : {-1.,1.})
            {
                Girder(Strake(-.13,S,Z),Strake(.99,S,Z),2.73,3.82,Iron,true);
                Flue(Strake(-.11,S*1.09,Z*.68),Strake(.89,S*1.09,Z*.68),1.82,Blackened,11);
                Wire(Strake(.18,S,Z),Strake(.91,S,Z),Length*.139,.26);
            }
            for (int I=0; I<11; ++I)
            {
                const double F=I*.084, G=F+.084;
                Girder(Strake(F,S,-1),Strake(F,S,1),1.5,1.41,Zinc);
                Beam(Strake(F,S,1),Strake(G,S,-1),1.39,1.46,Oxide);
                if (I<5 || Chance(.46))
                    Beam(Strake(F,S,0),Strake(G,S,0),1.21,20-F*15,Scrap(),true);
                for (double Z : {-.64,0.,.64})
                    Beam(Strake(F,S*1.055,Z),Strake(G,S*1.055,Z),1.14,.73,Blackened);
            }
            for (int I=0; I<14; ++I)
            {
                const FVector Joint=Strake(.87,S,Range(-1,1));
                const FVector End=Joint+FVector(Range(9,32),Range(-4,4),Range(-6,6));
                Beam(Joint,End,.43,.56,Scrap());
                if (I%4==0) Wire(End,End+FVector(-15,2,-15),1.6,.19);
            }
        }
        for (int K=0; K<12; ++K)
        {
            const double F=K*.076;
            Girder(Strake(F,-1,1),Strake(F,1,1),1.27,1.83,Iron);
            if (K<5 || Chance(.43))
                Beam(Strake(F,-1,1.07),Strake(F,1,1.07),Length*.073,.92,Scrap(),true);
        }
    }

    // A radial engine casing ripped out of a strip miner. Alternating raised
    // keys retain a split end bell and rows of exposed stator windings.
    void Stator(FVector P,double Heading,double BankAngle,double R)
    {
        TGuardValue<FTransform> Housing(Local,Frame(P,Heading,BankAngle,0));
        Pipe({-R*1.93,0,0},{-.12*R,0,0},1.97*R,Iron,true);
        Pipe({-.17*R,0,0},{0,0,0},1.87*R,Soot);
        Pipe({0,0,0},{R*.1,0,0},1.21*R,Zinc);
        Pipe({R*.1,0,0},{R*.12,0,0},1.03*R,Blackened);
        Pipe({R*.12,0,0},{R*.67,0,0},.65*R,Iron,true);
        Pipe({R*.67,0,0},{R*.72,0,0},.59*R,Soot);
        for (int K=0; K<26; ++K)
        {
            TGuardValue<FTransform> Key(Local,Frame(FVector::ZeroVector,0,0,K*360./26));
            Box({-R,.95*R,0},{1.92*R,.16*R,.15*R},K%3==0?Zinc:Blackened);
            if (K<9 || K>13)
            {
                Box({.15*R,.93*R,0},{.69*R,.23*R,.22*R},Iron);
                Box({.47*R,.88*R,0},{.17*R,.28*R,.18*R},Zinc);
            }
            Box({.1*R,.73*R,0},{.19*R,.24*R,.124*R},Bronze);
            Pipe({0,.536*R,0},{.18*R,.536*R,0},.082*R,Alloy);
            if (K>=9 && K<=13)
                Wire({0,.73*R,0},{R*Range(.83,1.61),.96*R,R*.57},.48*R,.08*R);
        }
    }

    void Shipbreaking()
    {
        Random.Initialize(13211);
        OreQuay({1453,288,0},-3,4,94);
        OreQuay({1686,478,0},2,6,56);
        OreQuay({2206,586,0},-6,7,119);
        RibbedWreck(AtGrade(1698,-35),-78,31,11,125);
        RibbedWreck(AtGrade(1796,-82),-82,24,-17,143);
        RibbedWreck(AtGrade(1881,-130),-63,21,37,112);
        // An uneven horizon of reclaimers and service barges seen through the
        // gap in the elevated rails. Retain the low glacial pass in the centre.
        for (int I=0; I<15; ++I)
        {
            const double Y=-510.+I*77;
            if (Y>6 && Y<291) continue;
            const FVector P=AtGrade(Range(2216,2373),Y);
            const double H=Range(35,89);
            Box(P+FVector(0,0,H*.5-13),{87,73,H+26},Iron,true);
            Box(P+FVector(0,0,H-21),{119,78,11},Blackened,true);
            for (int J=0; J<8; ++J)
                Box(P+FVector(-44,J*8.-29,H-18),{Range(5,29),6.8,Range(21,61)},Scrap());
            if (I%2) Crane(P+FVector(0,0,H-3),Range(68,119),Range(35,84));
            else Stack(P+FVector(0,0,H-11),Range(56,124),12);
        }
        for (int I=0; I<73; ++I)
        {
            const double X=Range(1395,2160);
            const double Y=I%3 ? Range(-169,76) : Range(237,376);
            const FVector P=AtGrade(X,Y);
            if (BasinTerrain::RoadDistance(X,Y)<55 || FVector::Dist2D(P,BasinTerrain::Reach)<170) continue;
            if (I%3==0) Midden(P,Range(-40,33),Range(1.03,1.7));
            else Bank(P,Range(1.1,2.3));
            if (I%4==1) Stator(P,Range(104,199),Range(11,42),Range(3.24,8.61));
            if (I%8==2) ViaductDebris(P,Range(-46,47));
        }
        // Close wreck yard at the foot of the broken hull. Keep one long
        // clean walking lane through the centre of the wreckage.
        for (int K=0; K<7; ++K)
        for (double S : {-1.,1.})
        {
            const double X=1649.+K*15, Y=17.+S*Range(24,29);
            const FVector P=AtGrade(X,Y);
            Midden(P,Range(-18,11),Range(.87,1.26));
            if (K%2==0) Stator(P,Range(120,210),Range(22,45),Range(3.1,6.7));
        }
    }

    void WhiteReach()
    {
        // Layered, transverse spans at the right of the vista. Keep the centre
        // open to the ice divide and arrange the far pair as receding echoes.
        HighLine({1668,255,0},90,4,34);
        HighLine({1888,374,0},90,5,48);
        HighLine({2083,231,0},79,4,65);
        HighLine({2212,-124,0},84,6,43);
        HighLine({2265,-176,0},-80,5,40);
        ShearedRail(AtGrade(1715,-22),-73,32,-9,119);
        ShearedRail(AtGrade(1760,-69),-72,27,13,104);
        ShearedRail(AtGrade(1811,-83),-72,21,11,111);
        ShearedRail(AtGrade(2125,-228),-58,29,-6,106);
        ShearedRail(AtGrade(2176,-250),-71,26,13,93);
        Spire(AtGrade(1657,437),-5,6);
        Mill(AtGrade(1894,490),12,3);
        Mill(AtGrade(1937,638),8,5);
        Crawler(AtGrade(1760,383),25);
        Crane(AtGrade(1865,522),-65,103);
        // Broken rock in the near field is deliberately confined to the sides
        // of the arrival road. Taller fragments carry a white cap on dark shale.
        for (int K=0; K<48; ++K)
        {
            const double X=Range(1460,2130), Y=K%2?Range(-120,55):Range(298,419);
            if (FMath::Abs(X-1600)<70 || FVector::Dist2D({X,Y,0},BasinTerrain::Reach)<172) continue;
            IceShelf(AtGrade(X,Y),Range(-18,26),Range(.32,1.19));
        }
        GridLine(AtGrade(2003,-579),-16,3,142);
    }

    void BucketWheel(FVector P,double Heading)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading));
        // The cutting head is suspended between two independent truss arms.
        // Box section buckets alternate with exposed scraper teeth.
        const double Z=74;
        for (double S : {-1.,1.})
        {
            const double Y=S*13;
            Box({-135,Y,18},{28,17,75},Iron,true);
            Girder({-135,Y,27},{0,Y,Z},9,11,Oxide,true);
            Girder({-134,Y,60},{-101,Y,126},5,6,Iron,true);
            Girder({-80,Y,49},{-101,Y,126},5,6,Iron,true);
            Wire({-101,Y,126},{0,Y,Z},2,.75);
            Wire({-101,Y,126},{-177,Y,42},3,.79);
            Box({-101,Y,130},{1.53,1.52,2.8},Beacon);
            Box({-162,Y,39},{44,18,16},Zinc,true);
            for (int I=0; I<10; ++I)
                Box({I*4.-181,Y+S*9,41},{2.8,.27,4},I%3==0?Sodium:Blackened);
        }
        Pipe({0,-22,Z},{0,22,Z},18,Blackened,true);
        Pipe({0,-24,Z},{0,24,Z},11,Zinc);
        WheelMount=Frame({0,0,Z},0);
        WheelMount.SetTranslation(WheelMount.GetTranslation()*100.);
    }

    void Rotor()
    {
        constexpr double R=49;
        for (int K=0; K<36; ++K)
        {
            TGuardValue<FTransform> Spoke(Local,Frame(FVector::ZeroVector,0,K*10.));
            for (double S : {-1.,1.})
            {
                Box({R,S*7,0},{4,3,9.4},Iron,true);
                Box({R-5,S*7,0},{2,1.83,9.18},Zinc);
                Beam({R-6,S*7,-4},{R,S*7,4},1.3,1.4,Oxide);
                if (K%3==0)
                {
                    Girder({0,S*7,0},{R,S*7,0},1.78,2.39,Zinc);
                    Beam({9,S*7,0},{R-7,S*7,10},1.1,1.81,Blackened);
                }
            }
            if (K%2==0)
            {
                Box({R+4,0,0},{9,17,8},Oxide,true,{21,0,0});
                Box({R+6,0,2.4},{5.8,14,5},Soot,false,{21,0,0});
                for (int T=-2; T<=2; ++T)
                    Box({R+10,T*3.,3},{5,1.21,2.4},Alloy,false,{24,0,0});
            }
        }
    }

    void Cutworks()
    {
        BucketWheel(AtGrade(-481,2012),-13);
        HighLine({-455,2121,0},3,6,106);
        HighLine({149,1806,0},-3,5,118);
        Crawler(AtGrade(-38,1841),185);
        Crawler(AtGrade(-452,1838),28);
        Stack(AtGrade(195,1785),164,18);
        Stack(AtGrade(224,1798),153,21);
        for (int J=0; J<4; ++J)
        {
            const FVector A=AtGrade(327+J*25,2051+J*14.);
            Box(A+FVector(0,0,17),{25,26,44},Iron,true);
            Stack(A+FVector(0,0,34),Range(46,83),18);
        }
        // A line of hoist heads follows the open ledges. Their baskets hang
        // above the haul road. Nacelles face the cut instead of the mountains.
        for (int K=0; K<9; ++K)
        {
            const double A=16.+K*18;
            const FVector XY=BasinTerrain::Quarry+FRotator(0,A,0).Vector()*382;
            const FVector P=AtGrade(XY.X,XY.Y);
            if (BasinTerrain::RoadDistance(P.X,P.Y)<75) continue;
            Crane(P,A+180,Range(52,74));
        }
        for (int K=0; K<64; ++K)
        {
            const double A=K*5.625;
            const FVector XY=BasinTerrain::Quarry+FRotator(0,A,0).Vector()*170;
            if (BasinTerrain::RoadDistance(XY.X,XY.Y)<33 || FMath::Abs(XY.Y-BasinTerrain::Quarry.Y)<38) continue;
            const FVector P=AtGrade(XY.X,XY.Y);
            Box(P+FVector(0,0,-6),{4.5,16,16},Refractory,true,{0,A,0});
            Box(P+FVector(0,0,2.7),{4.91,16.2,2.5},Zinc,false,{0,A,0});
            if (K%2)
            {
                Pipe(P+FVector(0,0,4),P+FVector(0,0,10),.49,Iron);
                Box(P+FVector(0,0,10.25),{1.41,.92,.9},Sodium);
            }
        }
    }

    void CoolingTower(FVector P,double H,double Radius)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,0));
        // Cooling shells flare at the base, pinch in at the throat, then flare
        // back out. Each panel has a separate exposed rib and intake footing.
        static constexpr double Elevation[]={.11,.25,.42,.72,.9,1.};
        static constexpr double Radii[]={1.,.795,.664,.57,.585,.616};
        constexpr int Wedges=32;
        Pipe({0,0,-6},{0,0,H*.22},Radius*1.65,Blackened,true);
        Pipe({0,0,H*.22},{0,0,H*.976},Radius*1.08,Soot,true);
        for (int K=0; K<Wedges; ++K)
        {
            TGuardValue<FTransform> Segment(Local,Frame({0,0,0},K*360./Wedges));
            const double Step=Radius*UE_DOUBLE_PI*2/Wedges;
            for (int J=0; J<5; ++J)
            {
                const FVector A(Radius*Radii[J],0,H*Elevation[J]);
                const FVector B(Radius*Radii[J+1],0,H*Elevation[J+1]);
                const FVector D(1.35,0,0);
                Beam(A,B,Step*FMath::Max(Radii[J],Radii[J+1])*1.05,2.12,Cement);
                Beam(A+D,B+D,.73,1.3,J%2?Iron:Zinc);
            }
            const FVector Joint(Radius,0,H*.11);
            Beam(Joint,{Radius*1.08,-Step,-5},1.95,2.1,Cement,true);
            Beam(Joint,{Radius*1.08,Step,-5},1.95,2.1,Cement,true);
            Box({Radius,0,H*.11},{5.72,Step*1.03,2.74},Iron);
            Box({Radius*.613,0,H},{3.11,Step*.65,2.77},Soot);
            if (K%4==0)
            {
                Box({Radius*.63,0,H+1.76},{1.31,1.32,.81},Beacon);
                Box({Radius*.86,0,H*.065},{1.4,Step*.72,1.16},Ember);
            }
        }
    }

    void KilnDelta()
    {
        CoolingTower(AtGrade(-2112,-113),162,49);
        CoolingTower(AtGrade(-2188,89),224,67);
        CoolingTower(AtGrade(-2143,296),191,53);
        CoolingTower(AtGrade(-2274,-642),237,61);
        Mill(AtGrade(-1996,-467),4,6,true);
        Mill(AtGrade(-1810,-490),-2,4,true);
        Mill(AtGrade(-1790,-67),-11,5,true);
        Mill(AtGrade(-1847,297),6,5,true);
        Spire(AtGrade(-2110,-746),8,6);
        Stack(AtGrade(-1832,-461),214,14,true);
        Stack(AtGrade(-1868,-461),227,16,true);
        HighLine({-1744,221,0},-93,8,91);
        // Oil tanks, valves and overhead distribution headers are connected
        // in pairs. Both service roads pass under the insulated tubing.
        for (int S : {-1,1})
        {
            const double Y=-280.+S*146;
            for (int K=0; K<6; ++K)
            {
                const double X=-2065.+K*63;
                const double Z=Range(32,46);
                Pipe({X,Y,-2},{X,Y,Z},42,Iron,true);
                Pipe({X,Y,Z},{X,Y,Z+.83},44,Alloy);
                for (int I=1; I<=5; ++I)
                    Pipe({X,Y,Z*I/6.-.31},{X,Y,Z*I/6.+.31},43.1,I==4?Oxide:Blackened);
                Pipe({X,Y,Z+.83},{X,Y,Z+3.91},6,Blackened);
                Pipe({X,Y,Z+3},{X,Y,Z+9},1.21,Zinc);
                Pipe({X,Y,Z+9},{X,Y-S*27,Z+9},1.21,Zinc);
                Flue({X,Y-S*27,1},{X,Y-S*27,Z+9},1.42,Soot,5);
                Box({X,Y,Z+9.57},{1.2,1.2,.85},Beacon);
                for (int I=0; I<18; ++I)
                {
                    const FVector D=FRotator(0,I*20.,0).Vector();
                    const FVector A=FVector(X,Y,Z)+D*21.4;
                    Box(A+FVector(0,0,1.46),{.21,.21,1.89},Iron);
                    Beam(A+FVector(0,0,2.41),
                         FVector(X,Y,Z+2.41)+FRotator(0,(I+1)*20.,0).Vector()*21.4,.16,.16,Oxide);
                }
            }
            for (int J=0; J<3; ++J)
            {
                const double U=Y-S*(29+J*4);
                Flue({-2103,U,23},{-1719,U,23},3.6,J==2?Oxide:Zinc,18);
                for (double X : {-2094.,-1726.})
                    Flue({X,U,23},{X,U,43.+J*4},3.61,Iron,2);
            }
            for (int I=0; I<7; ++I)
            {
                const double X=-2095.+I*62;
                Box({X,Y-S*34,10},{3,3,23},Iron,true);
                Box({X,Y-S*34,21},{4,17,3},Zinc);
                Box({X,Y-S*42.56,21},{2.7,.27,.54},Sodium);
            }
        }
        for (double X : {-2094.,-1726.})
            for (int J=0; J<3; ++J)
                Flue({X,-398.+J*4,43.+J*4},{X,-162.-J*4,43.+J*4},3.62,J==1?Oxide:Zinc,13);
    }

    // The remaining launch hoops of a magnetic freight accelerator. Arc
    // segments, radial ties and two offset running surfaces form the cage.
    void Hoop(FVector P,double Heading,double Tilt,double Radius,int First,int Last)
    {
        TGuardValue<FTransform> Site(Local,Frame(P,Heading,0,Tilt));
        auto Point=[Radius](double K,double Offset,double Depth)
        {
            const double A=K*UE_DOUBLE_PI/36;
            return FVector(FMath::Cos(A)*(Radius+Offset),Depth,FMath::Sin(A)*(Radius+Offset));
        };
        for (int I=First; I<Last; ++I)
        {
            for (double S : {-1.,1.})
            {
                const double D=11*S;
                const FVector A=Point(I,0,D), B=Point(I+1,0,D);
                Beam(A,B,4.14,4.67,Zinc,true);
                Beam(Point(I,14,D),Point(I+1,14,D),4.3,4.7,Iron,true);
                Beam(A,Point(I+1,14,D),2.4,2.2,Iron);
                Beam(A,Point(I,14,D),1.46,1.92,Iron);
                Beam(Point(I,-3,D),Point(I+1,-3,D),1.7,1.21,Blackened);
                if (I%3!=0) Beam(Point(I+.02,-4,D),Point(I+.91,-4,D),.94,.45,I%6==1?Arc:Iron);
                if (I%4==0) Box(Point(I,17,D),{1.34,1.39,1.26},Beacon);
            }
            Beam(Point(I,0,-11),Point(I,0,11),2.9,3.51,Blackened);
            Beam(Point(I,14,-11),Point(I,14,11),1.9,2.8,Zinc);
            if (I%3==0)
            {
                const FVector A=Point(I,7,-12), B=Point(I,7,12);
                Pipe(A,B,8.5,Oxide);
                Pipe(A-FVector(0,1,0),B+FVector(0,1,0),6.44,Soot);
            }
        }
        for (int K : {First,Last})
            for (int J=0; J<8; ++J)
            {
                const FVector A=Point(K,Range(0,12),Range(-10,10));
                Beam(A,Point(K+(K==Last?1:-1)*Range(.37,1.82),Range(-3,17),Range(-11,11)),
                     1,.63,Soot);
                if (J%2==0) Wire(A,A+FVector(Range(-23,23),Range(-17,17),Range(-66,-19)),17,.43);
            }
    }

    void Crownfall()
    {
        Hoop({226,-2058,106},4,-8,174,42,98);
        Hoop({237,-2169,93},2,3,175,-8,29);
        Hoop({175,-2284,51},-8,23,171,-6,20);
        Hoop({-155,-1843,23},-36,68,113,-9,16);
        for (double X : {54.,392.})
        {
            Box({X,-2072,21},{31,98,78},Blackened,true);
            Box({X,-2051,54},{48,31,8},Zinc,true);
            for (double S : {-1.,1.})
            {
                const double U=X+S*12;
                Girder({U,-2111,24},{U,-2075,94},4.4,6,Iron,true);
                Flue({U,-2013,0},{U,-2013,55},4.43,Zinc,5,true);
                Wire({U,-2011,46},{U,-2101,103},11,.43);
                for (int I=0; I<6; ++I)
                    Box({U,-2009,7.+I*7},{1.7,.41,2},I%3==0?Beacon:Iron);
            }
        }
        for (int K=0; K<7; ++K)
        {
            const double X=105.+K*36;
            ShearedRail(AtGrade(X,-2146),Range(-119,-67),Range(13,41),Range(-22,27),Range(73,144));
        }
        HighLine({-6,-1810,0},176,6,86);
        HighLine({494,-1832,0},-8,6,97);
        Mill(AtGrade(635,-2042),-12,6);
        Crane(AtGrade(582,-1970),145,104);
    }

    // Roadside range markers sit on the shoulder, never on the running lane.
    void MarkRoute(FVector P,FVector Axis,double Length,int Count)
    {
        const FVector D=Axis.GetSafeNormal2D();
        const FVector Right(-D.Y,D.X,0);
        for (int K=0; K<Count; ++K)
        {
            const FVector At=P+D*(Length*K/Count);
            for (double S : {-1.,1.})
            {
                if (At.X>1330 && At.X<1900 && FMath::Abs(At.Y-155)<125) continue;
                const FVector Foot=At+Right*(14*S);
                const FVector Base=AtGrade(Foot.X,Foot.Y);
                Box(Base+FVector(0,0,.56),{1.8,1.8,2.9},Iron);
                Pipe(Base,Base+FVector(0,0,4),.61,Oxide);
                Box(Base+FVector(0,0,4.17),{.74,.74,.58},K%4?Sodium:Arc);
                if (K%4==0)
                    Box(Base+FVector(0,0,2.5),{.48,1.12,.68},Zinc,false,D.Rotation());
            }
        }
    }

    // Poser has kept one straight stretch of the south ring freshly painted.
    // Only the abandoned container stacks block sight and fire.
    void PaintedRoad()
    {
        const FVector Start=FPoser::Start(), Delta=FPoser::End()-Start;
        const double Length=Delta.Size2D()*.01;
        TGuardValue<FTransform> Road(Local,Frame({Start.X*.01,Start.Y*.01,0},Delta.Rotation().Yaw));
        Box({Length*.5,0,.04},{Length,10,.07},Blackened);
        Box({Length*.5,0,.09},{Length,.64,.045},Ochre);
        for (double S:{-1.,1.})
        {
            Box({Length*.5,4*S,.09},{Length,.19,.035},Ochre);
            for (int I=0;I<=16;++I)
            {
                const double U=Length*I/16.;
                Box({U,3.76*S,.122},{.18,.64,.03},Alloy);
                if (I%2) Beam({U-1,1.64*S,.13},{U,.32*S,.13},.27,.04,Ochre);
                else
                {
                    Box({U,4.4*S,.15},{1,.35,.2},Iron);
                    Box({U,4.4*S,.27},{.74,.14,.08},Sodium);
                }
            }
            for (double X : {0.,Length})
            {
                Box({X,2.1*S,.11},{.65,3.8,.05},Cement);
                Box({X,6*S,1.15},{1.65,1.2,2.3},Iron);
                Pipe({X,6*S,2.3},{X,6*S,6.5},.29,Ochre);
                Box({X,6*S,5.8},{.54,.54,1.3},Sodium);
                for (int I=0;I<4;++I)
                    Box({X,6*S,.45+.47*I},{1.7,1.23,.21},Ochre);
            }
        }
        for (int I=0;I<3;++I)
        {
            Freight({82,19,2.93*I},90,I==1?Ochre:Oxide);
            Freight({124,-20,2.93*I},90,I==1?Iron:Zinc);
        }
    }

    void Outlands()
    {
        using namespace BasinTerrain;
        Random.Initialize(73317);
        WhiteReach();
        Cutworks();
        KilnDelta();
        Crownfall();
        PaintedRoad();
        for (const FVector& Site : {Reach,Quarry,Kilns,Crown})
        {
            const FVector Start=Site*(1130/FMath::Max(FMath::Abs(Site.X),FMath::Abs(Site.Y)));
            MarkRoute(Start,Site,FVector::Dist2D(Start,Site)-118,12);
        }
        for (int I=0; I<4; ++I)
        {
            const FRotator Facing(0,90.*I,0);
            MarkRoute(Facing.RotateVector({-1600,1600,0}),Facing.Vector(),3200,40);
        }
        // Distribute satellite salvage clusters over stable low slopes, not
        // over the shelf edges, launch lanes or marked contract clearings.
        for (int K=0; K<1130; ++K)
        {
            const double X=Range(-2360,2360),Y=Range(-2360,2360);
            if (FMath::Max(FMath::Abs(X),FMath::Abs(Y))<1425 || RoadDistance(X,Y)<66) continue;
            const FVector P=AtGrade(X,Y);
            const double Dist=FMath::Min(FMath::Min(FVector::Dist2D(P,Reach),FVector::Dist2D(P,Quarry)),
                                         FMath::Min(FVector::Dist2D(P,Kilns),FVector::Dist2D(P,Crown)));
            if (Dist<177) continue;
            if (K%27==0 && Dist>470 && RoadDistance(X,Y)>131)
                Wreck(P,Range(-119,114),Range(36,92));
            else if (K%13==0 && Dist>368)
                IceShelf(P,Range(-33,77),Range(.84,1.26));
            else Bank(P,Range(.66,1.33));
        }
        // Outlying heavy structures, buried deeply enough to follow the slope.
        for (FVector P : {FVector(-2150,1320,0),FVector(-1260,-1934,0),FVector(2156,-1186,0),
                          FVector(1260,2122,0),FVector(-933,2072,0),FVector(-2241,-964,0)})
        {
            P.Z=Height(P.X,P.Y)-7;
            Spire(P,Range(-25,25),Random.RandRange(5,8));
        }
    }

    bool NearSite(const FVector& P, double Radius) const
    {
        if (P.X>367 && P.X<927 && FMath::Abs(P.Y-ShopY)<158) return true;
        static const FVector Sites[] = {
            {0,0,0},{310,40,0},{730,-560,0},{470,680,0},{-450,510,0},{-660,-520,0}
        };
        for (FVector Site : Sites)
            if (FVector::DistSquared2D(P,Site)<Radius*Radius) return true;
        return P.X > -100 && P.X < 410 && FMath::Abs(P.Y-P.X*.11)<64;
    }

    void BasinFloor()
    {
        Box({0,0,-6},{2400,2400,12},Permafrost,true);
        // The inner flood barrier is torn open on all four sides. Consume the
        // original random sequence even in the gaps to preserve the city layout.
        for (int I=0; I<4; ++I)
        {
            TGuardValue<FTransform> Site(Local,Frame({0,0,0},90.*I));
            for (int K=-10; K<10; ++K)
            {
                const double X = 60.+120*K;
                TGuardValue<bool> KeepApproaches(bEmit,FMath::Abs(X)>470);
                const double H = Range(65,123);
                Box({X,1237,H*.5-5},{121,74,H+10},Cement,true);
                for (int J=-2; J<=2; ++J)
                {
                    const double U = X+J*23;
                    const double Z = Range(52,127);
                    Beam({U,1171,-4},{U,1205,Z},9,14,Iron,true);
                    Box({U,1214,Z*.5},{16,33,Z},Zinc);
                    if (Chance(.21)) Box({U,1197,34},{6,.74,1.1},Sodium);
                }
                if (Chance(.61))
                {
                    const double Z = Range(151,516);
                    Box({X,1370,Z*.5},{93,161,Z},Iron,true);
                    for (int J=1; J<=7; ++J)
                        Box({X,1370,J*Z*.14},{Range(97,158),Range(165,230),Range(7,18)},Soot);
                    Stack({X,1340,Z},Range(38,103),24);
                }
            }
        }
        for (int I=0; I<64; ++I)
        {
            const FVector P(Range(-1110,1110),Range(-1110,1110),0);
            if (!NearSite(P,173) && P.Size2D()>487)
            {
                TGuardValue<bool> KeepApproaches(bEmit,BasinTerrain::RoadDistance(P.X,P.Y)>121);
                if (Chance(.32)) Mill(P,Range(-19,19),Random.RandRange(3,7));
                else if (Chance(.38)) Stack(P,Range(29,119),Range(12,23));
                else Wreck(P,Range(0,360),Range(37,87));
            }
        }
        for (int I=0; I<850; ++I)
        {
            const FVector P(Range(-1160,1160),Range(-1160,1160),0);
            if (NearSite(P,98)) continue;
            TGuardValue<bool> KeepApproaches(bEmit,P.Size2D()<370 || BasinTerrain::RoadDistance(P.X,P.Y)>53);
            if (I<65) Wreck(P,Range(-45,45),Range(14,25));
            else Bank(P,Range(.76,1.55));
        }
        // Ragged, shallow melt pools. The drifts have no hard edges to snag feet.
        for (int I=0; I<714; ++I)
        {
            const double R = I<115 ? 201 : 1180;
            const FVector P(Range(-R,R),Range(-R,R),-.41);
            if (P.X>445 && P.X<855 && FMath::Abs(P.Y-ShopY)<76) continue;
            for (int J=0; J<3; ++J)
                Add(Drift,Slush,P+FVector(Range(-7,7),Range(-4,4),0),
                    {Range(9,37),Range(6,17),Range(.84,.95)},FRotator(0,Range(-27,5),0).Quaternion(),false);
        }
    }
};
}

ARuins::ARuins()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Basin"));
    RootComponent->SetMobility(EComponentMobility::Static);
    PrimaryActorTick.bCanEverTick = true;
}

void ARuins::BeginPlay()
{
    Super::BeginPlay();
    Basin::FWorks Works;
    Works.Railhead();
    Works.Districts();
    Works.BasinFloor();
    Works.Exterior();
    Works.Outlands();
    Works.Shipbreaking();
    for (int I=0; I<2; ++I) Works.BridgePier(I);
    Works.Commit(*this);
    Works.FurnaceLights(*this);
    BasinTerrain::Build(*this);

    // The bucket wheel moves about a single axle. Its fittings stay batched
    // in local space and never need instance updates.
    Cutter=NewObject<USceneComponent>(this);
    Cutter->SetupAttachment(RootComponent);
    Cutter->SetMobility(EComponentMobility::Movable);
    Cutter->SetRelativeTransform(Works.WheelMount);
    Cutter->RegisterComponent();
    Basin::FWorks Wheel;
    Wheel.Rotor();
    Wheel.Commit(*this,Cutter);

    for (int I=0; I<2; ++I)
    {
        const FVector Axis=Basin::Pier(I);
        auto Pivot=[this](FVector At, double Yaw)
        {
            auto* Mount=NewObject<USceneComponent>(this);
            Mount->SetupAttachment(RootComponent);
            Mount->SetMobility(EComponentMobility::Movable);
            Mount->SetRelativeLocationAndRotation(At*100.,FRotator(0,Yaw,0));
            Mount->RegisterComponent();
            return Mount;
        };
        auto* Fan=Pivot(Axis+FVector(0,-18,-57),0);
        Fans.Add(Fan);
        Basin::FWorks Air;
        Air.Impeller();
        Air.Commit(*this,Fan);
        auto* Mount=Pivot(Axis,I*180.);
        Leaves.Add(Mount);
        Basin::FWorks Deck;
        Deck.ConveyorLeaf(I);
        Deck.Commit(*this,Mount);

        // Find the first contact of the lower chord with the local terrain.
        // The second truss lands on a different bank to the first.
        double Low=38, High=81;
        for (int J=0; J<10; ++J)
        {
            const double Tilt=(Low+High)*.5;
            const FVector Tip=Axis+FRotator(-Tilt,I*180.,0).RotateVector({98,0,-9});
            double Surface=0;
            for (double Side : {-9.,0.,9.})
                Surface=FMath::Max(Surface,BasinTerrain::Height(Tip.X,Tip.Y+Side));
            if (Tip.Z>Surface-.25) Low=Tilt;
            else High=Tilt;
        }
        LandingPitch[I]=High;
    }
}

void ARuins::Fracture()
{
    if (BreakTime>=0) return;
    BreakTime=0;
    // Cross members and freight containers separate at the central joint.
    // Their trajectories are evaluated in local metres, without spawning
    // individual physics actors or extra blockers in the mission area.
    Fragments=NewObject<UInstancedStaticMeshComponent>(this);
    Fragments->SetupAttachment(RootComponent);
    Fragments->SetMobility(EComponentMobility::Movable);
    Fragments->SetRelativeLocation(FVector(176700,34100,0));
    Fragments->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Fragments->SetMaterial(0,Foundry::Surface(this,{.082f,.061f,.046f},.72f,.57f));
    Fragments->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Fragments->SetCanEverAffectNavigation(false);
    Debris.Init(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(.001)),96);
    Fragments->AddInstances(Debris,false,false,false);
    Fragments->RegisterComponent();
}

void ARuins::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Cutter) Cutter->AddLocalRotation(FRotator(5.5*DeltaSeconds,0,0));
    for (int I=0; I<Fans.Num(); ++I)
        Fans[I]->AddLocalRotation(FRotator((I?-66.:79.)*DeltaSeconds,0,0));
    if (BreakTime<0 || BreakTime>7) return;
    BreakTime+=DeltaSeconds;
    for (int I=0; I<Leaves.Num(); ++I)
    {
        const double T=FMath::Max(0.,BreakTime-.45*I);
        const double A=FMath::Min(1.,T/Basin::ContactTime);
        const double B=FMath::Max(0.,T-Basin::ContactTime);
        // Approximate the reduction in torque at the bottom of the swing. A
        // shallow rebound dies away as the leading edge digs into the snow.
        const double Swing=A*A*(1.08-.08*A*A);
        const double Recoil=FMath::Abs(FMath::Sin(B*7.1))*FMath::Exp(-4.*B);
        Leaves[I]->SetRelativeRotation(FRotator(-LandingPitch[I]*Swing+4.2*Recoil,
            I*180.,(I?-1.:1.)*(Swing*1.47+Recoil*3.6)));
    }
    if (!Fragments) return;
    FRandomStream Scatter(185419);
    for (int I=0; I<Debris.Num(); ++I)
    {
        auto R=[&Scatter]() { return double(Scatter.FRand()); };
        const double T=FMath::Max(0.,BreakTime-R()*.69);
        const double S=.14+1.36*R()*R();
        const FVector Scale((I%3?2.3:7.7)*S,S,S*(I%4?.54:1.74));
        const double V=R()*14-7;
        const FVector P(R()*14-7,R()*22-11,89+R()*9);
        const FVector Speed(R()*22-11,R()*31-15,V);
        const double End=(V+FMath::Sqrt(V*V+19.62*(P.Z-S)))/9.81;
        const double U=FMath::Min(T,End);
        const double Bounce=FMath::Clamp(T-End,0.,1.02);
        FVector Now=P+Speed*U-FVector(0,0,4.905*U*U);
        Now+=FVector(Speed.X*.38,Speed.Y*.38,4.905*(1.02-Bounce))*Bounce;
        const FRotator Twist((R()-.5)*U*185,(R()-.5)*U*336,(R()-.5)*U*148);
        Debris[I]=FTransform(Twist,Now*100,Scale);
    }
    Fragments->BatchUpdateInstancesTransforms(0,Debris,false,true,true);
}
