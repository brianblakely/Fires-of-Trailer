#include "Convoy.h"

#include "Foundry.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Scene.h"
#include "Engine/StaticMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Airlift
{
enum EMetal { Soot, Iron, Oxide, Zinc, Bronze, Ochre, Lens, Signal, Tail, Heat, Vapour, Glass, Blur, MetalCount };
enum EShape { Block, Drum, Bulb, ShapeCount };

struct FMount
{
    USceneComponent* Root;
    int32 Number, Side;
};

USceneComponent* Pivot(USceneComponent* Parent, FVector Origin)
{
    auto* Frame = NewObject<USceneComponent>(Parent->GetOwner());
    Frame->SetMobility(EComponentMobility::Movable);
    Frame->SetupAttachment(Parent);
    Frame->SetRelativeLocation(Origin);
    Frame->RegisterComponent();
    return Frame;
}

void Prepare(UStaticMeshComponent* Mesh, USceneComponent* Parent, UStaticMesh* Asset)
{
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(Asset);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetAffectDistanceFieldLighting(false);
    Mesh->SetAffectDynamicIndirectLighting(false);
    Mesh->SetVisibleInRayTracing(false);
    Mesh->SetReceivesDecals(false);
    Mesh->SetupAttachment(Parent);
}

// Each rigid assembly has its own pivot. The geometry below is batched by
// shape and finish so the entire port wing can rotate as a handful of draws.
struct FKit
{
    UStaticMesh* Shapes[ShapeCount];
    UMaterialInstanceDynamic* Coats[MetalCount];
    TArray<FTransform> Transforms[ShapeCount][MetalCount];

    explicit FKit(AConvoy* Owner)
    {
        Shapes[Block] = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        Shapes[Drum] = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        Shapes[Bulb] = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        auto Coat = [&](EMetal Kind,FLinearColor C,float Spec,float Rough,float Glow=0.f,float Opacity=1.f)
        {
            auto* M = Foundry::Surface(Owner,C,Spec,Rough,Glow,Opacity);
            M->SetScalarParameterValue(TEXT("Snow"),0.f);
            if (Kind<Signal) M->SetScalarParameterValue(TEXT("Rig"),1.f);
            if (Kind == Vapour || Kind == Glass) M->SetScalarParameterValue(TEXT("Feather"),1.f);
            Coats[Kind] = M;
        };
        Coat(Soot,{.013f,.016f,.019f},.44f,.49f);
        Coat(Iron,{.044f,.058f,.076f},.71f,.42f);
        Coat(Oxide,{.107f,.083f,.069f},.59f,.55f);
        Coat(Zinc,{.241f,.259f,.268f},.79f,.32f);
        Coat(Bronze,{.233f,.104f,.057f},.81f,.37f);
        Coat(Ochre,{.55f,.202f,.031f},.23f,.52f);
        Coat(Lens,{.018f,.041f,.059f},.78f,.16f);
        Coat(Signal,{1,.003f,.005f},.14f,.28f,64);
        Coat(Tail,{.32f,.68f,1},.1f,.34f,26);
        Coat(Heat,{1,.234f,.063f},.18f,.48f,7);
        Coat(Vapour,{.42f,.69f,1},0,.5f,6,.21f);
        Coat(Glass,{1,.015f,.019f},0,.5f,9,.31f);
        Coat(Blur,{.089f,.11f,.131f},0,.6f,1,.086f);
    }

    void Box(FVector P,FVector D,EMetal M,FRotator R=FRotator::ZeroRotator)
    {
        Transforms[Block][M].Emplace(R.Quaternion(),P,D*.01);
    }

    void Beam(FVector A,FVector B,double W,double H,EMetal M)
    {
        const FVector V = B-A;
        Transforms[Block][M].Emplace(V.ToOrientationQuat(),(A+B)*.5,FVector(V.Size(),W,H)*.01);
    }

    void Pipe(FVector A,FVector B,double D,EMetal M)
    {
        const FVector V = B-A;
        Transforms[Drum][M].Emplace(FRotationMatrix::MakeFromZ(V).ToQuat(),
            (A+B)*.5,FVector(D,D,V.Size())*.01);
    }

    void Ellipse(FVector P,FVector D,EMetal M)
    {
        Transforms[Bulb][M].Emplace(FQuat::Identity,P,D*.01);
    }

    void Flush(USceneComponent* Root,bool Shadows)
    {
        for (int S=0;S<ShapeCount;++S)
        for (int M=0;M<MetalCount;++M)
        {
            TArray<FTransform>& Parts = Transforms[S][M];
            if (Parts.IsEmpty()) continue;
            auto* C = NewObject<UInstancedStaticMeshComponent>(Root->GetOwner());
            Prepare(C,Root,Shapes[S]);
            C->SetCastShadow(Shadows && M < Signal);
            C->SetCullDistances(0, 96000);
            C->SetMaterial(0,Coats[M]);
            C->InstancingRandomSeed = 723 + S*197 + M;
            C->AddInstances(Parts,false,false,false);
            C->RegisterComponent();
            Parts.Reset();
        }
    }

    // Recessed gimballed search optic with an anamorphic red glint.
    void Optic(FVector P,double D,bool Hero)
    {
        const FVector X(D,0,0);
        Pipe(P-X*.22,P,D,Soot);
        Pipe(P,P+X*.08,D*.84,Zinc);
        Pipe(P+X*.08,P+X*.16,D*.68,Lens);
        Pipe(P+X*.16,P+X*.2,D*.42,Signal);
        const FVector Glint = P+X*.24;
        Ellipse(Glint,FVector(1.17,3.8,.91)*D,Glass);
        if (Hero)
        {
            Ellipse(Glint,FVector(.18,13.5,.086)*D,Glass);
            Ellipse(Glint,FVector(.16,6.8,.14)*D,Glass);
        }
    }

    void Airframe(bool Hero)
    {
        // Chamfered central fuselage with a stacked gear deck and enclosed pilot's station.
        Box({-75,0,204},{1660,523,268},Soot);
        Box({-260,0,341},{1310,487,97},Iron);
        Box({-157,0,86},{1490,465,203},Iron);
        Box({731,0,156},{524,412,241},Iron);
        Box({943,0,172},{266,363,156},Soot,{-16,0,0});
        Box({814,0,277},{347,381,130},Lens,{-14,0,0});
        Box({738,0,349},{278,419,53},Oxide,{-9,0,0});
        Box({-949,0,176},{485,392,218},Iron,{9,0,0});
        Box({-1132,0,148},{226,608,79},Soot);
        Box({-1090,0,172},{99,1392,42},Iron);
        Box({619,0,2},{604,404,91},Soot);
        Box({832,0,-38},{304,281,111},Iron);
        Box({952,0,-64},{93,233,63},Soot);
        Box({682,0,-127},{297,195,144},Iron,{7,0,0});
        Optic({1044,0,122},88,Hero);
        Optic({842,0,-116},63,Hero);
        for (double S : {-1.,1.})
        {
            // Twin load-bearing spars, slung hydraulics and a segmented fairing.
            Box({-42,S*681,252},{329,1021,141},Soot);
            Beam({221,206*S,245},{111,1144*S,299},139,97,Iron);
            Beam({-431,202*S,237},{-238,1169*S,299},177,114,Iron);
            Beam({-524,248*S,75},{-157,1056*S,221},63,81,Iron);
            Pipe({78,291*S,149},{78,1139*S,221},61,Zinc);
            Pipe({-106,350*S,158},{-106,1078*S,198},48,Soot);
            Pipe({133,770*S,188},{133,1148*S,202},89,Bronze);
            Box({-721,457*S,216},{194,580,99},Iron,{-3,-6*S,0});
            Box({-1103,636*S,290},{282,42,426},Iron,{24,0,-9*S});
            Box({-1071,641*S,420},{217,55,51},Ochre,{8,0,-9*S});
            Box({-875,241*S,284},{613,96,125},Oxide,{-8,0,0});
            Pipe({-1216,175*S,216},{-728,175*S,216},169,Soot);
            Pipe({-1225,175*S,216},{-1210,175*S,216},117,Heat);
            // Side baffles, clamshell cargo locks and exposed actuators.
            for (int I=0;I<6;++I)
            {
                const double X = -674+I*214.;
                Box({X,275*S,195},{201,46,236},I%2 ? Iron : Oxide);
                Box({X,311*S,166},{134,29,156},Iron,{0,0,S*7});
                Box({X+72,309*S,216},{32,48,226},Soot);
            }
            Box({580,241*S,175},{354,87,238},Oxide,{9,0,0});
            Box({864,184*S,191},{243,62,144},Iron,{-12,0,0});
            Pipe({742,185*S,26},{968,185*S,26},63,Soot);
            Pipe({454,237*S,61},{649,237*S,61},75,Zinc);
            Beam({244,201*S,69},{95,331*S,-115},107,71,Soot);
            Beam({95,331*S,-115},{8,284*S,-276},86,59,Iron);
            Pipe({381,236*S,35},{89,329*S,-187},34,Zinc);
            Box({137,302*S,-180},{143,74,172},Oxide,{14,0,0});
            Box({-188,291*S,-49},{132,86,201},Iron);
            if (!Hero) continue;
            for (int K=0;K<15;++K)
            {
                const double X = -707 + K*81;
                Box({X,203*S,392},{65,88,23},Soot,{13,0,0});
                Box({X,248*S,34},{57,68,32},Zinc);
                Pipe({X,248*S,192},{X,338*S,192},17,Zinc);
                Box({X,334*S,226},{26,9,11},K%5==0 ? Ochre : Soot);
            }
            for (int K=0;K<9;++K)
            {
                const double Y = S*(373+K*73);
                Box({-37,Y,336},{361,62,35},Iron);
                Box({91,Y,127.+K*6},{128,29,43},Soot);
                Box({190,Y,278},{26,44,24},K%3 ? Zinc : Ochre);
                Box({564.+K*16,289*S,157},{9,28,101},Soot,{24,0,0});
            }
            Beam({853,185*S,219},{832,135*S,361},21,16,Zinc);
            Beam({-741,201*S,379},{-1021,187*S,529},15,14,Iron);
            Pipe({-1021,187*S,529},{-1327,163*S,589},7,Soot);
            Box({909,106*S,29},{121,71,67},Soot);
            for (int K=0;K<3;++K) Box({976,(91+K*18)*S,31},{12,9,26},K==1 ? Signal : Lens);
        }
    }

    void Nacelle(double Side,bool Hero)
    {
        // Counter-rotating main lift hub with triangular brackets, exposed
        // sponsons, heat exchangers, insulated pipes and a shock strut.
        const double Y = 1110*Side;
        Box({-61,Y,151},{714,299,253},Soot);
        Box({-210,Y,238},{622,343,143},Iron);
        Box({177,Y,277},{395,316,117},Iron,{-12,0,0});
        Box({348,Y,137},{179,257,183},Oxide,{-21,0,0});
        Box({44,Y,-45},{456,267,245},Iron);
        Box({203,Y,-55},{217,235,311},Soot,{-13,0,0});
        Box({119,Y,-263},{280,222,173},Iron,{22,0,0});
        Box({105,Y,-326},{235,209,142},Oxide);
        Pipe({37,Y,-421},{37,Y,-323},155,Soot);
        Pipe({37,Y,-439},{37,Y,-417},111,Bronze);
        Pipe({12,Y,226},{12,Y,340},264,Soot);
        Pipe({12,Y,340},{12,Y,406},228,Oxide);
        Pipe({12,Y,406},{12,Y,472},151,Zinc);
        Pipe({12,Y,461},{12,Y,523},119,Soot);
        Pipe({-452,Y,211},{-133,Y,211},203,Soot);
        Pipe({-478,Y,211},{-447,Y,211},141,Heat);
        Optic({397,Y,119},51,Hero);
        Box({-206,Y+Side*143,85},{349,39,72},Soot);
        for (int I=0;I<6;++I)
            Box({-345+I*52.,Y+Side*166,108},{21,15,99},Zinc,{15,0,0});
        if (!Hero) return;
        for (double Face : {-1.,1.})
        {
            Pipe({-132,Y+Face*101,79},{-241,Y+Face*137,-217},58,Soot);
            Pipe({-233,Y+Face*135,-197},{-306,Y+Face*151,-416},29,Zinc);
            Pipe({-306,Y+Face*151,-416},{-81,Y+Face*108,-435},65,Iron);
            Beam({-86,Y+Face*111,-446},{117,Y+Face*103,-291},73,91,Iron);
            Beam({-155,Y+Face*137,-91},{-49,Y+Face*129,-311},21,23,Bronze);
            Pipe({-331,Y+Face*91,-414},{-331,Y+Face*194,-414},122,Soot);
            Pipe({-331,Y+Face*191,-414},{-331,Y+Face*204,-414},83,Zinc);
            Pipe({-355,Y+Face*156,269},{143,Y+Face*156,249},27,Bronze);
            for (int K=0;K<5;++K)
            {
                Box({77.+K*36,Y+Face*123,-121},{21,49,163},K==3 ? Ochre : Oxide,{-8,0,0});
                Box({-366.+K*56,Y+Face*158,214},{13,16,76},Iron);
            }
        }
        for (int I=0;I<16;++I)
        {
            const double A = 2.*UE_DOUBLE_PI*I/16;
            Box({12+106*FMath::Cos(A),Y+106*FMath::Sin(A),387},{31,12,58},Soot,
                {0,FMath::RadiansToDegrees(A),0});
        }
    }

    void Rotor(bool Hero)
    {
        Pipe({0,0,-28},{0,0,45},157,Iron);
        Pipe({0,0,46},{0,0,61},113,Zinc);
        const int32 Blades = 5;
        for (int I=0; I<Blades; ++I)
        {
            const FRotator Spin(0,I*360./Blades,0);
            auto Blade = [&](FVector At,FVector Size,EMetal Metal,double Yaw)
            {
                Box(Spin.RotateVector(At),Size,Metal,FRotator(0,Spin.Yaw+Yaw,6.5));
            };
            Blade({127,0,0},{171,42,27},Zinc,0);
            Blade({489,-15,0},{663,87,13},Soot,-3);
            Blade({849,-49,0},{156,72,11},Iron,-12);
            Blade({896,-61,0},{22,77,13},Ochre,-12);
            if (Hero)
            {
                Blade({339,13,7},{284,12,14},Oxide,-3);
                Blade({521,-62,-4},{641,8,8},Zinc,-3);
                for (int K=1;K<4;++K)
                    Blade({530.,-85.-48*K,-7},{783,106,5},Blur,-7.-5*K);
            }
        }
    }

    void Thruster(bool Hero)
    {
        // Local +X is the intake. Its servo pitches the exhaust towards the
        // ground as the flight slows down and enters a bank.
        Pipe({-287,0,0},{183,0,0},198,Soot);
        Pipe({-225,0,0},{97,0,0},231,Iron);
        Pipe({-275,0,0},{-243,0,0},225,Bronze);
        Pipe({193,0,0},{209,0,0},219,Zinc);
        Pipe({208,0,0},{212,0,0},186,Soot);
        Pipe({211,0,0},{229,0,0},76,Iron);
        Pipe({-301,0,0},{-288,0,0},165,Tail);
        Ellipse({-388,0,0},{369,168,168},Vapour);
        if (!Hero) return;
        for (int I=0;I<12;++I)
        {
            const double A = I*UE_TWO_PI/12.;
            const double Y=FMath::Cos(A), Z=FMath::Sin(A);
            Beam({-244,Y*104,Z*104},{-341,Y*81,Z*81},35,21,Iron);
            Beam({213,Y*41,Z*41},{214,Y*97-Z*18,Z*97+Y*18},14,9,Zinc);
        }
    }

    void Cradle(bool Hero)
    {
        for (double S : {-1.,1.})
        {
            Beam({-344,208*S,131},{-194,184*S,-392},71,57,Soot);
            Pipe({-366,200*S,37},{-210,196*S,-396},33,Zinc);
            Pipe({374,241*S,25},{164,209*S,-297},26,Bronze);
            Beam({171,304*S,-224},{141,206*S,-471},47,45,Iron);
            Box({117,231*S,-416},{222,51,81},Iron);
            if (Hero) continue;
            if (S>0) Box({-63,0,-319},{781,391,487},Iron);
            Box({-174,207*S,-231},{633,21,31},Ochre);
            if (S>0) Box({-27,0,-656},{631,311,247},Soot);
            for (int K=-2;K<=2;++K)
                Box({K*135.,217*S,-316},{31,52,512},Soot);
        }
    }

    void LoadWalker(USceneComponent* Harness)
    {
        TArray<FString> Parts;
        FFileHelper::LoadFileToStringArray(Parts,*(FPaths::ProjectContentDir()/TEXT("Kestrel/parts.txt")));
        TMap<FName,UStaticMeshComponent*> Bones;
        for (const FString& Row : Parts)
        {
            TArray<FString> Tokens;
            Row.ParseIntoArrayWS(Tokens);
            if (Tokens.Num()!=5) continue;
            const FName Joint(*Tokens[0]), Parent(*Tokens[1]);
            const bool Top = Parent == TEXT("Root");
            if (!Top && !Bones.Contains(Parent)) continue;
            auto* Mesh = LoadObject<UStaticMesh>(nullptr,
                *FString::Printf(TEXT("/Game/Kestrel/%s.%s"),*Tokens[0],*Tokens[0]));
            if (!Mesh) continue;
            auto* Bone = NewObject<UStaticMeshComponent>(Harness->GetOwner());
            Prepare(Bone, Top ? Harness : Bones.FindChecked(Parent),Mesh);
            Bone->SetRelativeLocation(FVector(FCString::Atod(*Tokens[2]),FCString::Atod(*Tokens[3]),
                FCString::Atod(*Tokens[4])-(Top ? 455 : 0)));
            const double S = Tokens[0].EndsWith(TEXT("R")) ? 1. : -1.;
            if (Tokens[0].StartsWith(TEXT("Thigh"))) Bone->SetRelativeRotation({33.,-3*S,-2*S});
            if (Tokens[0].StartsWith(TEXT("Shin"))) Bone->SetRelativeRotation({-72.,0.,0.});
            if (Tokens[0].StartsWith(TEXT("Foot"))) Bone->SetRelativeRotation({9.,0.,0.});
            if (Tokens[0].StartsWith(TEXT("Arm"))) Bone->SetRelativeRotation({-39.,2*S,-7*S});
            if (Tokens[0].StartsWith(TEXT("Fore"))) Bone->SetRelativeRotation({-31.,0.,0.});
            if (Joint=="Head") Bone->SetRelativeRotation({-21.,12.,0.});
            for (int I=0;I<Mesh->GetStaticMaterials().Num();++I)
            {
                const FName Name = Mesh->GetStaticMaterials()[I].MaterialSlotName;
                const EMetal Paint = Name=="Eye" ? Signal : Name=="Heat" ? Heat :
                    Name=="Metal" ? Zinc : Name=="Yellow" ? Ochre : Name=="Bronze" ? Bronze :
                    Name=="Ivory" ? Iron : Name=="Red" ? Oxide : Soot;
                Bone->SetMaterial(I,Coats[Paint]);
            }
            Bone->SetCastShadow(true);
            Bone->RegisterComponent();
            Bones.Add(Joint,Bone);
        }
    }
};
} // namespace Airlift

struct FConvoyFlight
{
    TArray<Airlift::FMount> Airframes, Rotors, Engines;
    USceneComponent* Harness = nullptr;
    UMaterialInstanceDynamic* Strobes = nullptr;

    void Assemble(AConvoy* Owner)
    {
        using namespace Airlift;
        FKit Kit(Owner);
        Strobes = Kit.Coats[Signal];
        constexpr double Drop = 219;
        const FVector Stations[] = {
            {0,0,Drop}, {-6040,-8210,Drop+3810}, {-8210,2970,Drop+1870},
            {-14270,-2810,Drop+9720}, {-16060,-12170,Drop+9630}
        };
        for (int32 I=0;I<int32(UE_ARRAY_COUNT(Stations));++I)
        {
            const bool Hero = I == 0;
            auto* Frame = Pivot(Owner->GetRootComponent(),Stations[I]);
            Airframes.Add(FMount{Frame,I,0});
            Kit.Airframe(Hero);
            Kit.Cradle(Hero);
            for (int32 Side : {-1,1})
            {
                Kit.Nacelle(Side,Hero);
                Kit.Pipe({-741,512.*Side,176},{-741,714.*Side,176},119,Iron);
                Kit.Box({-766,631.*Side,264},{217,207,71},Iron);
            }
            Kit.Flush(Frame,Hero);
            for (int32 Side : {-1,1})
            {
                auto* Rotor = Pivot(Frame,{12,1110.*Side,523});
                Rotors.Add(FMount{Rotor,I,Side});
                Kit.Rotor(Hero);
                Kit.Flush(Rotor,false);
                auto* Engine = Pivot(Frame,{-741,668.*Side,130});
                Engines.Add(FMount{Engine,I,Side});
                Kit.Thruster(Hero);
                Kit.Flush(Engine,Hero);
            }
            if (!Hero) continue;
            Harness = Pivot(Frame,{173,0,-774});
            Kit.LoadWalker(Harness);
            // Work lights under the loading deck catch the edges of the load
            // against the sky. They travel with the carrier, never the camera.
            for (int32 Side : {-1,1})
            {
                auto* Lamp = NewObject<UPointLightComponent>(Owner);
                Lamp->SetMobility(EComponentMobility::Movable);
                Lamp->SetupAttachment(Frame);
                Lamp->SetRelativeLocation({Side > 0 ? 271. : -438.,439.*Side,-493});
                Lamp->SetIntensityUnits(ELightUnits::Candelas);
                Lamp->SetLightColor(Side>0 ? FLinearColor(.53f,.73f,1) : FLinearColor(1,.19f,.052f));
                Lamp->SetIntensity(Side>0 ? 279.f : 145.f);
                Lamp->SetAttenuationRadius(825);
                Lamp->SetSourceRadius(64);
                Lamp->SetCastShadows(false);
                Lamp->SetVolumetricScatteringIntensity(.27f);
                Lamp->RegisterComponent();
            }
        }
    }

    void Fly(AConvoy* Owner,double T)
    {
        // Constant-distance racetrack. The line and semicircle tangents agree
        // at each join, so tracking the lead is continuous through a full lap.
        constexpr double Radius = 29000, Half = 79800, Run = Half*2, Turn = UE_DOUBLE_PI*Radius;
        const double D = FMath::Fmod(18800 + 2140*T, 2*(Run+Turn));
        const double Local = FMath::Fmod(D,Run+Turn);
        const double Sign = D>=Run+Turn ? -1 : 1;
        const double A = FMath::Max(0.,Local-Run)/Radius;
        const double X = Local<Run ? Local-Half : Half + Radius*FMath::Sin(A);
        const double Y = -Radius*FMath::Cos(A);
        const double Bank = FMath::Sin(A);
        const double Yaw = FMath::RadiansToDegrees(A) + (Sign<0 ? 180 : 0);
        Owner->SetActorLocationAndRotation(FVector(X*Sign, 22000 + Y*Sign, 26320+296*FMath::Sin(T*.41)),
            FRotator(-1.5+1.4*FMath::Sin(T*.83),Yaw,9.3*Bank + 2.6*FMath::Cos(T*.37)));

        for (auto& Craft : Airframes)
        {
            const double J = Craft.Number;
            Craft.Root->SetRelativeRotation(FRotator(1.4*FMath::Cos(T*.86 + J), 1.5*FMath::Sin(.48*T+J),
                3.2*FMath::Sin(T*.72 + 2.19*J)));
        }
        for (auto& Hub : Rotors)
            Hub.Root->SetRelativeRotation(FRotator(0,Hub.Side*FMath::Fmod(T*(901. + Hub.Number*17.),360.),0));
        for (auto& Nozzle : Engines)
        {
            const double Cycle = .5 + .5*FMath::Cos(T*.84 + Nozzle.Number*2.7);
            const double Throttle = .73*FMath::SmoothStep(.22,.87,Cycle) + .27*Bank;
            Nozzle.Root->SetRelativeRotation(FRotator(14+65*Throttle, Nozzle.Side*3.,0));
        }
        Harness->SetRelativeRotation(FRotator(-2.6*FMath::Cos(1.37*T),0,-3.7*FMath::Sin(T*.97)));
        const float Pulse = FMath::Pow(FMath::Max(0.,FMath::Cos(T*4.14)),16.);
        Strobes->SetScalarParameterValue(TEXT("Glow"),37+130*Pulse);
    }
};

AConvoy::AConvoy()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Flight")));
    SetActorEnableCollision(false);
}

void AConvoy::BeginPlay()
{
    Super::BeginPlay();
    Flight = MakeShared<FConvoyFlight>();
    Flight->Assemble(this);
    Flight->Fly(this,Time);
}

void AConvoy::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Time += DeltaSeconds;
    if (Flight) Flight->Fly(this,Time);
}
