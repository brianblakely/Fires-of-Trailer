#include "Ashfall.h"
#include "Barrage.h"
#include "Ruins.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
constexpr int32 Interceptors=10;
const FVector North=FVector(186.,18.,0.).GetSafeNormal();
const FVector Verge(-North.Y,North.X,0.);
constexpr double FinishLine=49300.;
}

void AAshfallMode::SplitBridge()
{
    if (BridgeTime>=0) return;
    Ruins->Fracture();
    BridgeTime=0;
    FX->Blast({176700,34100,9800},1.9f);
}

void AAshfallMode::BeginCrossing()
{
    EndCrossing();
    for (int I=0;I<3;++I)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FVector At=Jobs[9].At-North*(I*1530)+Verge*((I%2?1.:-1.)*548.);
        auto* Carrier=GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),At,North.Rotation(),Params);
        Carrier->FinishPaint(false,false);
        Carrier->HP=Carrier->MaxHP=184;
        Carrier->Site=-2;
        Carrier->LoadRack(5+I);
        Carrier->Serial=I+1;
        Carrier->Gun=1+I*.69;
        Carrier->Pose(.016f);
        Haulers.Add(Carrier);
    }
}

void AAshfallMode::EndCrossing()
{
    Ambush=0;
    Rounds.RemoveAll([](const FShell& S)
    {
        return (S.Target && (S.Target->Site==Interceptors || S.Target->Site==-2)) ||
               (S.Source && (S.Source->Site==Interceptors || S.Source->Site==-2));
    });
    for (auto& H:Haulers) H->Destroy();
    Haulers.Reset();
    for (int I=Band.Num()-1;I>=0;--I)
    {
        auto& R=Band[I];
        if (R->Site!=Interceptors) continue;
        if (Pinned==R) Pinned=nullptr;
        if (Lock==R) Lock=nullptr;
        R->Destroy();
        Band.RemoveAt(I);
    }
}

bool AAshfallMode::Crossing(float Dt)
{
    ADrifter* Lead=nullptr;
    double Distance=-1.e9;
    for (auto& H:Haulers)
    {
        if (H->HP<=0) { H->Pose(Dt);continue; }
        const double Along=(H->GetActorLocation()-Jobs[9].At)|North;
        if (Along>Distance) { Lead=H; Distance=Along; }
    }
    if (!Lead)
    {
        EndCrossing();
        Active=-1;
        Progress=0;
        Stage=0;
        Notice(TEXT("All cargo lost  /  dispatch can assemble another crew"),false);
        return false;
    }
    const double Range=FVector::Distance(Pilot->GetActorLocation(),Lead->GetActorLocation());
    if (!Stage && Range<4600)
    {
        Stage=1;
        Notice(TEXT("Lifters moving  /  cover the column"));
    }
    if (!Stage) return false;
    if (Ambush<2 && !Remaining(Interceptors) && Distance>(Ambush?32800.:7000.))
    {
        const int Count=2+Ambush;
        for (int I=0;I<Count;++I)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            const FVector At=Jobs[9].At+North*(Distance+9300+I*2650)+Verge*(I%2?1100:-1100)+FVector(0,0,2600+420*I);
            auto* R=GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),At,(-North).Rotation(),Params);
            R->FinishPaint(true,false);
            R->BuildKit(I==2?3:I==1?1:2);
            R->HP=R->MaxHP=(I==2?275.f:154.f)+20*(Book->Cycle-1);
            R->Anchor=At;
            R->Anchor.Z=466;
            R->Site=Interceptors;
            R->Serial=Band.Num()+1;
            R->Aggro=true;
            R->Launch=2.4f+I*.73f;
            R->Think=.91f+I*.48f;
            R->Drift=-North*1470;
            Band.Add(R);
            FX->Missile(At);
        }
        ++Ambush;
        Notice(Ambush==1?TEXT("Raiders inbound  /  protect the cargo"):TEXT("Bastion on the ridge  /  watch for the beam"),false);
    }
    const bool PinnedDown=Remaining(Interceptors)>0;
    const bool Moving=!PinnedDown && Range<12000;
    Progress=FMath::Clamp(float(Distance/FinishLine),0.f,1.f);
    for (int I=0;I<Haulers.Num();++I)
    {
        auto& Carrier=*Haulers[I];
        if (Carrier.HP<=0) continue;
        ADrifter* Enemy=nullptr;
        double Best=19400.;
        for (auto& R:Band)
        {
            if (R->HP<=0 || R->Site!=Interceptors) continue;
            const double D=FVector::Distance(R->Center(),Carrier.Center());
            if (D>=Best || Blocked(Carrier.Center(),R->Center())) continue;
            Best=D;
            Enemy=R;
        }
        const double Side=(Carrier.GetActorLocation()-Jobs[9].At)|Verge;
        const double Offset=(I%2?548.:-548.)-Side;
        const FVector Desired=Moving ? North*1170.+Verge*FMath::Clamp(Offset*3.,-710.,710.):FVector::ZeroVector;
        Carrier.Look=Enemy?(Enemy->Center()-Carrier.Center()).Rotation():North.Rotation();
        Carrier.SetActorRotation(FMath::RInterpTo(Carrier.GetActorRotation(),FRotator(0,Carrier.Look.Yaw,0),Dt,5));
        Carrier.MoveRig(Dt,Desired,false,false);
        Carrier.Gun-=Dt;
        if (Enemy && Carrier.Gun<=0)
        {
            Carrier.Gun=2.24f;
            Carrier.Kick=1;
            const FVector Gun=Carrier.Muzzle();
            FCollisionQueryParams Query;
            Query.AddIgnoredActor(&Carrier);
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByChannel(Hit,Gun,Enemy->Center(),ECC_Visibility,Query))
            {
                FX->Trace(Gun,Hit.ImpactPoint);
                if (Hit.GetActor()==Enemy) Damage(Enemy,8,Gun);
            }
        }
    }
    if (Moving && Distance>=FinishLine && Ambush==2)
    {
        int Saved=0;
        for (auto& H:Haulers) if (H->HP>0) ++Saved;
        Book->Parts+=Saved*2;
        return true;
    }
    return false;
}
