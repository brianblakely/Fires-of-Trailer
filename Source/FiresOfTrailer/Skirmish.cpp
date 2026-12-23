#include "Skirmish.h"
#include "Ashfall.h"
#include "Barrage.h"
#include "Foundry.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

namespace BasinWar
{
constexpr float Duration=120.f;
constexpr float Cooldown=75.f;
constexpr float SupportRequired=40.f;
constexpr int32 Escort=-12;

// Fight on the causeway beyond the settlement, clear of its trading apron.
// The three outlying fronts use the road toward the next district. The
// western approach to Rivet Yard leaves the depot open for evacuation.
static FVector Axis(int32 District)
{
    switch (District)
    {
    case 1: return FVector(186,18,0).GetSafeNormal();
    case 2: return FVector(-24,184,0).GetSafeNormal();
    default: return FVector(-189,-28,0).GetSafeNormal();
    }
}

static FVector Front(const AAshfallMode& M,int32 District)
{
    const FVector Road=Axis(District);
    const FVector Gate=M.WorldLife.Stations.Location(District);
    return Road*((Road|Gate)+(District==0?16900.:9700.))+FVector(0,0,466);
}

// Choose a clear pad within sight of the line. Each pair enters in staggered
// formation. Avoid occupied spaces even if the player is already on the road.
static FVector Landing(AAshfallMode& M,FVector At,FVector Direction,int32 Slot)
{
    const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
    const FVector Right(-Direction.Y,Direction.X,0);
    const double Lane=Slot%2 ? 1. : -1.;
    const FVector Fallback=At+Direction*(Slot%2?9050.:6700.)+Right*Lane*665.;
    for (int I=0;I<12;++I)
    {
        const FVector P=Fallback+Direction*(I%4)*1120.+Right*Lane*(I/4)*1140.;
        FHitResult Base;
        if (!M.GetWorld()->LineTraceSingleByObjectType(Base,P+FVector(0,0,520),P-FVector(0,0,1260),Walls) ||
            Base.ImpactNormal.Z<.85) continue;
        const FVector Foot=Base.ImpactPoint+FVector(0,0,466);
        if (M.Blocked(At,Foot)) continue;
        if (!M.GetWorld()->SweepTestByChannel(Foot,Foot+FVector(0,0,1490),FQuat::Identity,
                ECC_Visibility,FCollisionShape::MakeCapsule(295,445))) return Foot;
    }
    return Fallback;
}

static void UnionLivery(ADrifter& Rig)
{
    auto* Sea=Foundry::Surface(&Rig,{.024f,.29f,.31f},.46f,.42f);
    Sea->SetScalarParameterValue(TEXT("Rig"),1);
    Sea->SetScalarParameterValue(TEXT("Snow"),0);
    const FLinearColor Cyan(.05f,.83f,1.f);
    auto* Light=Foundry::Surface(&Rig,Cyan,.1f,.21f,6);
    for (const auto& Pair:Rig.Bones)
    {
        auto* Bone=Pair.Value.Get();
        for (FName Name:{FName("Ivory"),FName("Red"),FName("Yellow"),FName("Eye")})
        {
            const int32 Slot=Bone->GetMaterialIndex(Name);
            if (Slot>=0) Bone->SetMaterial(Slot,Name=="Eye" || Name=="Yellow" ? Light : Sea);
        }
    }
    if (Rig.Beacon) Rig.Beacon->SetLightColor(Cyan);
}

static float Armor(const AAshfallMode& M,int32 Slot)
{
    // A friendly workshop on either adjoining stretch of the bypass sends
    // spare plates. Changing ownership affects the next two fronts as well.
    const int32 Side=Slot<2?2:1;
    const int32 Place=M.Book->Assault;
    const auto& Flags=M.Book->Claims;
    const bool Garrison=Flags[Place]==Side;
    const int32 Supply=int(Flags[(Place+3)%4]==Side)+int(Flags[(Place+1)%4]==Side);
    return (Slot%2?126.f:166.f)+(Garrison?16.f:0.f)+12.f*(Supply+M.Book->Cycle-1);
}

// Outside simulation range both sides exchange fire at the same time.
// Reinforcements alternate between sectors. A weakened force remains weak
// after a trip to another district, loading a save, or a player rebuild.
static void AdvanceFront(URigLog& Book,float Dt)
{
    auto& HP=Book.BattleHP;
    const bool UnionPush=((Book.WarTurn/4+Book.Assault)%2)==1;
    const int Red=int(HP[0]>0)+int(HP[1]>0);
    const int Blue=int(HP[2]>0)+int(HP[3]>0);
    for (int I=0;I<4;++I)
    {
        const bool Defending=I>=2;
        const float Strength=Defending?Red:Blue;
        // A fully supplied garrison can resist a probing attack. Heavy
        // waves on every third front require intervention to turn back.
        const float Fire=(UnionPush==Defending ? .28f : .4f+.075f*(Book.WarTurn%3))*Strength;
        HP[I]=FMath::Max(0.f,HP[I]-Fire*Dt*(I%2?1.16f:.84f));
    }
}
}

bool FSkirmish::Friendly(ADrifter* Rig) const
{
    return Rig && Rig->Site==BasinWar::Escort;
}

ADrifter* FSkirmish::Prey(AAshfallMode& M,ADrifter& Enemy) const
{
    // A player firing from cover draws the patrol off its ordinary target.
    ADrifter* Best=M.Pilot;
    const double Distance=FVector::Dist(Enemy.Center(),Best->Center());
    double Score=Distance*(Enemy.Hit>.1f?.65:1.5);
    if (M.Blocked(Enemy.Center(),Best->Center())) Score+=24000;
    for (auto& Ally:Allies)
    {
        ADrifter* Pilot=Ally.Get();
        if (!Pilot || Pilot->HP<=0) continue;
        double Cost=FVector::Dist(Enemy.Center(),Pilot->Center());
        if (M.Blocked(Enemy.Center(),Pilot->Center())) Cost+=24000;
        if (Cost<Score) { Score=Cost; Best=Pilot; }
    }
    return Best;
}

void FSkirmish::Begin(AAshfallMode& M,int32 Index)
{
    if (District>=0 || Index<0 || Index>=4 || M.Book->Claims.Num()!=4) return;
    auto& Book=*M.Book;
    District=Index;
    Muster=BasinWar::Front(M,District);
    const bool Resume=Book.Assault==District && Book.BattleHP.Num()==4 && Book.WarClock<0;
    if (!Resume)
    {
        Book.Assault=District;
        Book.Support=0;
        Book.WarClock=-BasinWar::Duration;
        Book.BattleHP.SetNum(4);
        for (int I=0;I<4;++I) Book.BattleHP[I]=BasinWar::Armor(M,I);
    }
    Seconds=FMath::Clamp(-Book.WarClock,0.f,BasinWar::Duration);
    if (FVector::Dist2D(M.Pilot->Center(),Muster)<55000) Deploy(M);
    if (Resume) return;
    if (M.LineLeft<=0) M.Speak(TEXT("War"));
    if (M.Toast<=0 || M.Active<0)
        M.Notice(M.WorldLife.Stations.Place(District)+TEXT("  /  Union requests fire support"),false);
    M.Save();
}

void FSkirmish::Deploy(AAshfallMode& M)
{
    Deployed=true;
    for (int I=0;I<4;++I)
    {
        if (M.Book->BattleHP[I]<=0) continue;
        const bool Red=I<2;
        const FVector Direction=BasinWar::Axis(District)*(Red?1.:-1.);
        const FVector At=BasinWar::Landing(M,Muster,Direction,I);
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Rig=M.GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),At+FVector(0,0,1210),(-Direction).Rotation(),Spawn);
        Rig->Site=Red?Site:BasinWar::Escort;
        Rig->Serial=120+I;
        Rig->FinishPaint(Red,false);
        const int32 Heavy=M.Book->WarTurn%3==2?3:2;
        Rig->BuildKit(Red?(I==0?Heavy:0):(I==2?1:0));
        Rig->MaxHP=BasinWar::Armor(M,I);
        Rig->HP=FMath::Min(M.Book->BattleHP[I],Rig->MaxHP);
        Rig->Launch=3.1f+I;
        Rig->Think=1.1f+I*.45f;
        Rig->Anchor=At;
        Rig->Look=Rig->GetActorRotation();
        Rig->Drift=Direction*-1240.;
        Rig->Aggro=true;
        Units[I]=Rig;
        if (Red) M.Band.Add(Rig);
        else
        {
            BasinWar::UnionLivery(*Rig);
            Allies.Add(Rig);
        }
        Rig->Pose(.016f);
        M.FX->Jet(Rig->Center(),FVector::DownVector,1.f);
    }
}

void FSkirmish::Remember(AAshfallMode& M) const
{
    if (!Deployed || M.Book->BattleHP.Num()!=4) return;
    for (int I=0;I<4;++I)
        M.Book->BattleHP[I]=Units[I].IsValid()?Units[I]->HP:0.f;
}

void FSkirmish::Withdraw(AAshfallMode& M,bool FlyOut)
{
    if (!Deployed) return;
    Remember(M);
    // Projectiles retain raw pointers to both the firing mech and its target.
    M.Rounds.RemoveAll([](const FShell& Shell){
        auto PartOfWar=[](ADrifter* R){ return R && (R->Site==Site || R->Site==BasinWar::Escort); };
        return PartOfWar(Shell.Source) || PartOfWar(Shell.Target);
    });
    for (TWeakObjectPtr<ADrifter>& Slot:Units)
    {
        if (ADrifter* R=Slot.Get())
        {
            if (M.Lock==R) M.Lock=nullptr;
            if (M.Pinned==R) M.Pinned=nullptr;
            M.Band.RemoveSingleSwap(R);
            if (FlyOut)
            {
                R->SetActorEnableCollision(false);
                R->Guard=false;
                Departing.Add(R);
                DepartTime=0;
            }
            else R->Destroy();
        }
        Slot.Reset();
    }
    Allies.Reset();
    Deployed=false;
}

void FSkirmish::Stop(AAshfallMode& M)
{
    Withdraw(M);
    for (auto& Unit:Departing) if (Unit.IsValid()) Unit->Destroy();
    Departing.Reset();
    District=-1;
    Seconds=0;
    Muster=FVector::ZeroVector;
}

void FSkirmish::Hit(AAshfallMode& M,ADrifter& Enemy,float Damage)
{
    if (District<0 || UnionFiring || Enemy.Site!=Site || Enemy.HP<=0) return;
    M.Book->Support+=FMath::Min(Enemy.HP,Damage);
}

void FSkirmish::Depart(AAshfallMode& M,float Dt)
{
    // Remove combat references as soon as the front closes. Keep the last
    // wreck animation and let the survivors leave under their own power.
    DepartTime+=Dt;
    for (int I=Departing.Num()-1;I>=0;--I)
    {
        ADrifter* R=Departing[I].Get();
        if (!R || DepartTime>8)
        {
            if (R) R->Destroy();
            Departing.RemoveAtSwap(I);
            continue;
        }
        if (R->HP<=0)
        {
            R->Pose(Dt);
            M.FX->WreckFire(R->GetActorLocation()-FVector(0,0,228),R->Collapse);
        }
        else
        {
            const FVector Exit=(R->Center()-M.Pilot->Center()).GetSafeNormal2D();
            R->Look=Exit.Rotation();
            R->SetActorRotation(FMath::RInterpTo(R->GetActorRotation(),R->Look,Dt,4));
            R->MoveRig(Dt,Exit*(DepartTime<.8f?780.:5680.),true,true);
        }
    }
}

void FSkirmish::UnionPilot(AAshfallMode& M,ADrifter& Ally,float Dt)
{
    if (Ally.HP<=0)
    {
        Ally.Pose(Dt);
        M.FX->WreckFire(Ally.GetActorLocation()-FVector(0,0,228),Ally.Collapse);
        return;
    }

    ADrifter* Enemy=nullptr;
    double Best=DBL_MAX;
    bool Visible=false;
    for (int I=0;I<2;++I)
    {
        ADrifter* R=Units[I].Get();
        if (!R || R->HP<=0) continue;
        const bool Cover=M.Blocked(Ally.Center(),R->Center());
        const double Cost=FVector::Dist(Ally.Center(),R->Center())+(Cover?27000.:0.);
        if (Cost<Best) { Best=Cost; Enemy=R; Visible=!Cover; }
    }
    if (!Enemy) return;

    const FVector To=Enemy->Center()-Ally.Center();
    const FVector Forward=To.GetSafeNormal2D();
    const FVector Right(-Forward.Y,Forward.X,0);
    const bool Scout=Ally.Fit==1;
    const float Phase=FMath::Fmod(M.Clock+Ally.Serial*1.72f,6.9f);
    const bool Guard=Ally.HP<Ally.MaxHP && Phase<1.18f;
    const bool Dash=Scout && Phase>6.32f && !Guard;
    if (Guard && !Ally.Guard) M.FX->Shield(Ally.Center());
    Ally.Guard=Guard;
    if (Guard) M.FX->Guard(Ally.Center());

    const double Standoff=Scout?4150.:8050.;
    const double Advance=FMath::Clamp((To.Size2D()-Standoff)/2450.,-1.,1.);
    const FVector Back=(Muster-Ally.GetActorLocation()).GetSafeNormal2D();
    FVector Drive=Forward*(Visible?Advance:1.)+Right*(Scout?.91:-.62)*FMath::Cos(Phase*.91f);
    if (FVector::Dist2D(Ally.Center(),Muster)>12800) Drive+=Back*1.85;
    Ally.Look=To.Rotation();
    Ally.SetActorRotation(FMath::RInterpTo(Ally.GetActorRotation(),FRotator(0,Ally.Look.Yaw,0),Dt,6));
    Ally.MoveRig(Dt,Drive.GetClampedToMaxSize(1.)*(Dash?3350.:Guard?540.:1120.),!Visible && Phase<1.1f,Dash);
    Ally.Think-=Dt;
    if (Guard || !Visible || Ally.Think>0 || Best>23200) return;

    // Fire short line-of-sight bursts. A player or the other Union rig can
    // block the shot. A shot may instead strike the other enemy in the line.
    const FVector Gun=Ally.Muzzle();
    const FVector Aim=Enemy->Center()-Gun;
    const FVector End=Gun+FMath::VRandCone(Aim.GetSafeNormal(),.019)*(Aim.Size()+280.);
    FHitResult Hit;
    FCollisionQueryParams Query;
    Query.AddIgnoredActor(&Ally);
    const bool Contact=M.GetWorld()->LineTraceSingleByChannel(Hit,Gun,End,ECC_Visibility,Query);
    M.FX->Trace(Gun,Contact?Hit.ImpactPoint:End,false);
    Ally.Kick=1;
    Ally.Think=.15f;
    if (++Ally.Burst>=3)
    {
        Ally.Think=Scout?2.26f:2.84f;
        Ally.Burst=0;
    }
    if (!Contact) return;
    auto* Victim=Cast<ADrifter>(Hit.GetActor());
    if (!Victim || Victim->Site!=Site) return;
    M.FX->Impact(Hit.ImpactPoint,Hit.ImpactNormal,Victim->Guard);
    TGuardValue<bool> FriendlyFire(UnionFiring,true);
    TGuardValue<float> KeepHUD(M.FocusHit,M.FocusHit);
    M.Damage(Victim,Scout?5.f:7.f,Gun);
}

FVector FSkirmish::Target(const AAshfallMode& M) const
{
    // Keep the assistance waypoint fixed while the player can still earn
    // the support credit with a shield. Then point to surviving raiders.
    if (M.Book->Support<BasinWar::SupportRequired) return Muster;
    FVector Result=Muster;
    double Distance=DBL_MAX;
    for (int I=0;I<2;++I)
    {
        auto* R=Units[I].Get();
        if (!R || R->HP<=0) continue;
        const double D=FVector::DistSquared(R->Center(),M.Pilot->Center());
        if (D<Distance) {Result=R->Center(); Distance=D;}
    }
    return Result;
}

FString FSkirmish::Order(const AAshfallMode& M) const
{
    if (District<0) return {};
    const int32 Left=FMath::CeilToInt(Seconds);
    if (!Deployed) return FString::Printf(TEXT("Reach the front  /  %ds"),Left);
    const int32 Need=FMath::Max(0,FMath::CeilToInt(BasinWar::SupportRequired-M.Book->Support));
    if (FVector::Dist2D(M.Pilot->Center(),Muster)<=5500 && M.Pilot->Guard)
        return FString::Printf(TEXT("Union support  /  %d%%  /  %ds"),
            FMath::Min(100,int(M.Book->Support*100/BasinWar::SupportRequired)),Left);
    if (Need>0)
        return FString::Printf(TEXT("Deal %d or shield <55 m  /  %ds"),Need,Left);
    return FString::Printf(TEXT("Break Directorate line  /  %d left  /  %ds"),M.Remaining(Site),Left);
}

void FSkirmish::Resolve(AAshfallMode& M,bool Secured)
{
    auto& Book=*M.Book;
    const int32 Sector=District;
    const bool Assisted=Secured && Book.Support>=BasinWar::SupportRequired;
    Withdraw(M,true);
    District=-1;
    Seconds=0;
    Book.Assault=-1;
    Book.WarClock=BasinWar::Cooldown;
    Book.BattleHP.Reset();
    Book.Support=0;
    ++Book.WarTurn;
    if (M.WorldLife.Pin==7) M.WorldLife.Pin=-1;
    if (Assisted)
    {
        Book.Credits+=360;
        M.WorldLife.Wanted(M,20);
        if (M.LineLeft<=0)
        {
            M.Speak(TEXT("Victory"));
            M.ContinueWith(TEXT("Beds"));
        }
    }
    else if (!Secured && M.LineLeft<=0 && M.Active<0) M.Speak(TEXT("Tax"));
    M.WorldLife.Claim(M,Sector,Secured?1:2);
    if (Assisted || M.Active<0 || M.Toast<=0)
    {
        const TCHAR* Report=Assisted?TEXT("  /  Union secured  +360 CR"):
                             Secured?TEXT("  /  Union secured"):TEXT("  /  Directorate control");
        M.Notice(M.WorldLife.Stations.Place(Sector)+Report,Secured);
    }
    M.Save();
}

void FSkirmish::Tick(AAshfallMode& M,float Dt)
{
    if (Departing.Num()) Depart(M,Dt);
    auto& Book=*M.Book;
    if (District<0)
    {
        if (Book.Assault>=0 && Book.Assault<4)
            Begin(M,Book.Assault);
        else
        {
            Book.WarClock-=Dt;
            if (Book.WarClock>0) return;
            // All four districts see action each round. The second round
            // opens on the opposite road from the first.
            const int32 Turn=Book.WarTurn%8;
            Begin(M,(3*Turn+(Turn>=4?2:0))%4);
        }
        return;
    }
    const double Range=FVector::Dist2D(M.Pilot->Center(),Muster);
    if (Deployed && Range>68000) Withdraw(M);
    if (!Deployed && Range<55000) Deploy(M);
    Dt=FMath::Min(Dt,Seconds);
    Seconds-=Dt;
    Book.WarClock=-Seconds;
    if (Deployed)
    {
        const bool Cover=Range<=5500 && M.Pilot->Guard && M.Pilot->HP>0;
        if (Cover) Book.Support+=5.f*Dt;
        for (auto& Unit:Allies)
        {
            ADrifter* R=Unit.Get();
            if (!R) continue;
            if (Cover && R->HP>0 && R->HP<R->MaxHP &&
                FVector::Dist(M.Pilot->Center(),R->Center())<9000 && !M.Blocked(M.Pilot->Center(),R->Center()))
            {
                R->HP=FMath::Min(R->MaxHP,R->HP+3.f*Dt);
                M.FX->Tracer(M.Pilot->Center(),R->Center(),false);
            }
            UnionPilot(M,*R,Dt);
        }
        Remember(M);
    }
    else BasinWar::AdvanceFront(Book,Dt);

    const auto& HP=Book.BattleHP;
    const float Red=HP[0]+HP[1], Blue=HP[2]+HP[3];
    if (Red<=0) Resolve(M,true);
    else if (Blue<=0 && Range>30000) Resolve(M,false);
    else if (Seconds<=0)
    {
        // A covering pilot can hold a contested line during extraction.
        const float Reserve=Range<=5500 ? FMath::Min(Book.Support,80.f):0.f;
        Resolve(M,Blue+Reserve>Red);
    }
}
