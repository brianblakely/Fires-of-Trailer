#include "Ashfall.h"
#include "Barrage.h"
#include "Foundry.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"

void AAshfallMode::Equip(int32 Style)
{
    if (Style==Book->Fit || Style<0 || Style>3) return;
    if (!Pilot->Ground || Pilot->Drift.Size2D()>180 || Pilot->Knee>0 || Pilot->Pulse>0 || Pilot->Evade>0)
    {
        Notice(TEXT("Stop on level ground to change equipment"),false);
        return;
    }
    Book->Fit=Style;
    Pilot->Capacitor=Pilot->Discharge=0;
    Pilot->BuildKit(Style);
    Pilot->LoadRack(Book->Parts);
    Notice(Style==1 ? TEXT("Shrike  /  faster running and short dodge cooldown") :
           Style==3 ? TEXT("Bastion  /  hold fire to charge  /  boost to hover") :
           Style==2 ? TEXT("Siege  /  plated hull and heavy cannon") :
                      TEXT("Kestrel  /  salvage rack and autocannon"));
    Save();
}

FVector AAshfallMode::TargetPoint(int32 I) const
{
    const FVector Offsets[]={{-7800,2750,0},{-1840,-5220,0},{6660,2430,0}};
    return Jobs[5].At+Offsets[I];
}

void AAshfallMode::PopulateFrontier()
{
    for (auto& Tank:Tanks) if (Tank) Tank->Destroy();
    for (auto& Beacon:Beacons) if (Beacon) Beacon->Destroy();
    Tanks.Reset();
    Beacons.Reset();
    Cracked=0;
    Integrity.Reset();
    auto* Cylinder=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    for (int J=5; J<=8; ++J)
    {
        const FVector Goal=Jobs[J].At;
        const FVector Axis=Goal.GetSafeNormal2D();
        const FVector Side(-Axis.Y,Axis.X,0);
        for (int K=0;K<3;++K)
            Drop(Goal-Axis*(K==2?84000.:K?5510.:1180.)+Side*(K?1050.:-2300.),14+(J-5)*3+K);
    }
    for (int I=0;I<6;++I)
    {
        const bool Fuel=I>=3;
        const int Site=Fuel ? 7 : 5;
        if (Book->SignedOff&(1<<Site)) continue;
        auto* Body=GetWorld()->SpawnActor<AStaticMeshActor>();
        auto* Root=Body->GetStaticMeshComponent();
        Root->SetMobility(EComponentMobility::Movable);
        Root->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Root->SetVisibility(false);
        auto* Metal=Foundry::Surface(Body,{.19,.22,.24},.83,.32);
        auto* Black=Foundry::Surface(Body,{.019,.023,.029},.66,.3);
        auto* Paint=Foundry::Surface(Body,Fuel ? FLinearColor(.52,.078,.019) : FLinearColor(.65,.57,.42),.43,.48);
        auto* Light=Foundry::Surface(Body,Fuel ? FLinearColor(1,.108,.012) : FLinearColor(.05,.67,1),.1,.2,7);
        auto Attach=[&](bool Round,FVector Point,FVector Size,UMaterialInterface* Surface,
                        bool Solid=false,FRotator Angle=FRotator::ZeroRotator)
        {
            auto* M=NewObject<UStaticMeshComponent>(Body);
            M->SetupAttachment(Root);
            M->SetMobility(EComponentMobility::Movable);
            M->SetStaticMesh(Round?Cylinder:Cube);
            M->SetRelativeLocationAndRotation(Point,Angle);
            M->SetRelativeScale3D(Size*.01);
            M->SetMaterial(0,Surface);
            M->SetCollisionEnabled(Solid?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
            M->SetCollisionObjectType(ECC_WorldStatic);
            M->RegisterComponent();
        };
        if (Fuel)
        {
            const FVector Offset=FRotator(0,120*I-6,0).Vector()*5790;
            Body->SetActorLocation(Jobs[Site].At+Offset+FVector(0,0,106));
            Attach(true,{0,0,-10},{734,734,1100},Paint,true);
            for (int K=0;K<7;++K)
            {
                const double Z=K*162.-482.;
                Attach(true,{0,0,Z},{786,786,38},Black);
                Attach(true,{0,0,Z+21},{796,796,9},K%3==0?Light:Metal);
            }
            for (int K=0;K<12;++K)
            {
                const FRotator Angle(0,K*30,0);
                Attach(false,Angle.Vector()*391,{20,36,1083},Metal,false,Angle);
                if (K%3==0) Attach(true,Angle.Vector()*415,{50,50,1121},Black);
            }
            Attach(true,{0,0,550},{726,726,53},Metal);
            Attach(true,{0,0,605},{162,162,104},Black);
            Attach(true,{0,0,661},{93,93,32},Light);
            Tanks.Add(Body);
            Integrity.Add(60);
        }
        else
        {
            Body->SetActorLocation(TargetPoint(I));
            Attach(true,{0,0,-265},{360,360,380},Black,true);
            Attach(true,{0,0,401},{36,36,1100},Metal,true);
            for (int K=0;K<4;++K)
            {
                FRotator Angle(0,90*K,0);
                Attach(false,Angle.Vector()*77+FVector(0,0,488),{57,83,415},Paint,false,Angle);
                Attach(false,Angle.Vector()*109+FVector(0,0,490),{12,19,317},Light,false,Angle);
                Attach(true,Angle.Vector()*36+FVector(0,0,1080),{8,8,550+K*128.},Metal);
            }
            Attach(true,{0,0,854},{102,102,74},Light);
            Beacons.Add(Body);
        }
    }
}

void AAshfallMode::HitTank(AActor* Tank,float Damage)
{
    if (!Tank) return;
    const int I=Tanks.IndexOfByKey(Tank);
    if (I<0 || Integrity[I]<=0) return;
    Integrity[I]-=Damage;
    FocusHit=.18f;
    if (Integrity[I]>0) return;
    ++Cracked;
    const FVector Point=Tank->GetActorLocation();
    Tank->Destroy();
    Tanks[I]=nullptr;
    FX->Blast(Point,3.42f);
    auto Shock=[&](ADrifter* R)
    {
        const float D=FVector::Dist(R->Center(),Point);
        if (D<4130 && R->HP>0 && !Blocked(Point,R->Center())) this->Damage(R,121.f*(1.f-D/4130.f),Point);
    };
    Shock(Pilot);
    for (auto& R:Band) Shock(R);
}

void AAshfallMode::BlastTank(FVector Origin,float Damage)
{
    for (auto& Tank:Tanks)
        if (Tank && FVector::DistSquared(Tank->GetActorLocation(),Origin)<FMath::Square(1650.))
            HitTank(Tank,Damage);
}

bool AAshfallMode::Expedition(float Dt)
{
    switch (Active)
    {
    case 5:
        if (FVector::Dist(Pilot->GetActorLocation(),TargetPoint(Stage))<1770)
        {
            Progress+=Dt;
            if (Progress>=2)
            {
                FX->Shield(TargetPoint(Stage),1250);
                Progress=0;
                if (++Stage==1) SplitBridge();
                if (Stage==3) return true;
                Notice(TEXT("Carrier acquired  /  follow the next beacon"));
            }
        }
        else Progress=FMath::Max(0.f,Progress-Dt*.7f);
        break;
    case 6: return (Book->Recovered&0x3000)==0x3000;
    case 7: return Cracked==3;
    case 8: return Remaining(8)==0;
    case 9: return Crossing(Dt);
    }
    return false;
}
