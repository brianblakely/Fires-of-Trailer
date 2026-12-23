#include "Poser.h"
#include "Ashfall.h"
#include "Foundry.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

namespace
{
const FVector Post=FPoser::End()+FVector(-900,-1400,0);

ADrifter* SpawnPoser(AAshfallMode& M)
{
    FActorSpawnParameters Args;
    Args.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FRotator Facing(0,90,0);
    auto* R=M.GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),Post,Facing,Args);
    if (!R) return nullptr;
    R->Site=FPoser::Site;
    R->Serial=115;
    R->FinishPaint(false,false);
    R->HP=R->MaxHP=36;
    R->Ground=true;
    R->Look=Facing;
    // The observer is outside the hostile roster and cannot absorb stray fire.
    R->SetActorEnableCollision(false);
    auto* Paint=Foundry::Surface(R,{.95f,.51f,.012f},.38f,.45f);
    Paint->SetScalarParameterValue(TEXT("Rig"),1);
    Paint->SetScalarParameterValue(TEXT("Snow"),0);
    const FLinearColor Amber(1,.48f,.02f);
    auto* Lamps=Foundry::Surface(R,Amber,.12f,.23f,6);
    for (const auto& Pair:R->Bones)
    {
        auto* Bone=Pair.Value.Get();
        Bone->SetMaterialByName(TEXT("Ivory"),Paint);
        Bone->SetMaterialByName(TEXT("Red"),Paint);
        Bone->SetMaterialByName(TEXT("Eye"),Lamps);
    }
    if (R->Beacon) R->Beacon->SetLightColor(Amber);
    return R;
}
}

void FPoser::Stop(AAshfallMode& M)
{
    M.WorldLife.Clear(M,Site);
    if (Rig.IsValid()) Rig->Destroy();
    *this=FPoser{};
    Down=M.Book->PoserDefeatedCycle==M.Book->Cycle;
}

void FPoser::Defeat(AAshfallMode& M)
{
    Hostile=Watching=Passed=false;
    Down=true;
    M.Book->PoserDefeatedCycle=M.Book->Cycle;
    if (M.WorldLife.Pin==9) M.WorldLife.Pin=-1;
    M.Speak(TEXT("PoserDown"));
    M.Save();
}

void FPoser::Tick(AAshfallMode& M,float Dt)
{
    if (Down) return;
    const auto& P=*M.Pilot;
    const FVector Here=P.GetActorLocation();
    if (FVector::DistSquared(Here,Post)>FMath::Square(33000.))
    {
        if (Rig.IsValid()) Stop(M);
        return;
    }
    if (Hostile) return; // Raiders now owns his movement and weapons.
    if (!Rig.IsValid()) Rig=SpawnPoser(M);
    ADrifter* R=Rig.Get();
    if (!R) return;
    R->Pose(Dt);

    // West is decreasing Y. Test displacement along the paint, never camera yaw.
    const double Along=Start().Y-Here.Y, Side=FMath::Abs(Here.X-Start().X);
    const double Length=Start().Y-End().Y;
    if (Side>8000 || Along < -8000 || Along>Length+8000)
        Passed=Ordered=false;
    if (Passed) return;

    const FVector To=P.Center()-R->Center();
    const bool OnRoad=Along>=0 && Along<=Length;
    // Allow one walking step beyond the stripe when crossing between frames.
    const bool Finish=Entered && Along>=Length && Along<=Length+120;
    const bool Visible=Side<=5500 && Along>=-5000 && (Along<=Length || Finish) &&
        To.SizeSquared()<=FMath::Square(23500.) &&
        (R->GetActorForwardVector()|To.GetSafeNormal())>=.45 && !M.Blocked(R->Center(),P.Center());
    if (!Visible)
    {
        Watching=Entered=false;
        Furthest=0;
        return;
    }

    Watching=true;
    const bool Walking=Side<=400 && !P.Boost && Here.Z<=Start().Z+65;
    if (OnRoad && (!Walking || Along<Furthest-300))
    {
        Watching=Entered=false;
        Hostile=true;
        R->Aggro=true;
        R->Think=.4f;
        R->SetActorEnableCollision(true);
        if (R->Beacon) R->Beacon->SetLightColor(FLinearColor::Red);
        M.Band.Add(R);
        M.Speak(TEXT("PoserFire"));
        return;
    }
    if (!Ordered)
    {
        Ordered=true;
        M.Speak(TEXT("PoserOrder"));
    }
    if (OnRoad)
    {
        if (Along<=120) Entered=true;
        Furthest=FMath::Max(Furthest,Along);
    }
    else Furthest=0;
    if (Finish && Walking)
    {
        Passed=true;
        Watching=Entered=false;
        M.Speak(TEXT("PoserClear"));
    }
}
