#include "WorldLife.h"
#include "Ashfall.h"
#include "Barrage.h"
#include "BasinTerrain.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"

namespace BasinLife
{
constexpr int AmbushSite=13, HunterSite=14;
constexpr int Warrant=60;
constexpr float Restock=150.f;

static FVector Ground(AAshfallMode& M,FVector Center,FVector Towards)
{
    const FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
    FVector Result=Center;
    for (int I=0;I<24;++I)
    {
        FVector P=Center+FRotator(0,137.5*I,0).Vector()*I*219.;
        P.Z=100*BasinTerrain::Height(P.X*.01,P.Y*.01);
        FHitResult Floor;
        if (!M.GetWorld()->LineTraceSingleByObjectType(Floor,P+FVector(0,0,1100),
                P-FVector(0,0,1700),Terrain) || Floor.ImpactNormal.Z<.78) continue;
        P.Z=Floor.ImpactPoint.Z+466;
        if (M.GetWorld()->SweepTestByChannel(P,P+FVector(0,0,1000),FQuat::Identity,ECC_Visibility,
                FCollisionShape::MakeCapsule(276,437))) continue;
        Result=P;
        if (!M.Blocked(P,Towards)) break;
    }
    return Result;
}

static void Pursuer(AAshfallMode& M,FVector Origin,double Angle,int Site,int Kit,bool Leader)
{
    const FVector Axis=FRotator(0,Angle,0).Vector();
    const FVector At=Ground(M,Origin+Axis*(Site==HunterSite?15500.:7300.),Origin);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* R=M.GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),At+FVector(0,0,740),
        FRotator(0,Angle+180.,0),Params);
    R->FinishPaint(true,Leader);
    R->BuildKit(Kit);
    R->Site=Site;
    R->Serial=100+M.Band.Num();
    R->Anchor=At;
    R->HP=R->MaxHP=(Leader?285:128)+18*(M.Book->Cycle-1);
    R->Aggro=true;
    R->Think=1.65f;
    R->Launch=3.4f;
    R->Drift=-Axis*1340;
    M.Band.Add(R);
    M.FX->Missile(R->Center());
}
}

void FWorldLife::Init(AAshfallMode& M)
{
    if (Enabled) return;
    Enabled=true;
    auto& B=*M.Book;
    Poser.Down=B.PoserDefeatedCycle==B.Cycle;
    if (B.Claims.Num()!=4) B.Claims={0,1,0,2};
    for (int32& Owner:B.Claims) Owner=FMath::Clamp(Owner,0,2);
    B.Heat=FMath::Clamp(B.Heat,0,100);
    Stations.Build(M);
    for (int32 I=0;I<4;++I) Stations.SetOwnership(M,I,B.Claims[I]);
    Stations.Tick(M,0);
}

void FWorldLife::Clear(AAshfallMode& M,int32 Site)
{
    M.Rounds.RemoveAll([Site](const FShell& Round){
        return (Round.Source && Round.Source->Site==Site) || (Round.Target && Round.Target->Site==Site);
    });
    for (int I=M.Band.Num()-1;I>=0;--I)
    {
        ADrifter* R=M.Band[I];
        if (R->Site!=Site) continue;
        if (M.Lock==R) M.Lock=nullptr;
        if (M.Pinned==R) M.Pinned=nullptr;
        M.Band.RemoveAtSwap(I);
        R->Destroy();
    }
}

void FWorldLife::Stop(AAshfallMode& M)
{
    War.Stop(M);
    Poser.Stop(M);
    Talking=false;
    LastCue.Reset();
    Clear(M,BasinLife::AmbushSite);
    Clear(M,BasinLife::HunterSite);
    if (Survivor.IsValid()) Survivor->Destroy();
    Survivor.Reset();
    Pursuit=Ambushed=false;
    Beacon=Nearby=Vendor=-1;
    Link=Chase=Mayday=0;
    if (Pin>=6) Pin=-1;
}

bool FWorldLife::Visible(int32 I) const
{
    return Enabled && ((I>=0 && I<6) || (I==6 && Mayday>0) ||
        (I==7 && War.District>=0) || (I==8 && Pursuit) || (I==9 && !Poser.Down) ||
        (I>=10 && I<ContactCount));
}

FVector FWorldLife::Point(const AAshfallMode& M,int32 I) const
{
    if (I>=0 && I<6) return Stations.Location(I);
    if (I==6) return Crash;
    if (I==7) return War.Target(M);
    if (I==9)
    {
        if ((Poser.Passed || Poser.Hostile) && Poser.Rig.IsValid()) return Poser.Rig->Center();
        if (Poser.Watching && M.Pilot->GetActorLocation().Y<=FPoser::Start().Y) return FPoser::End();
        return FPoser::Start()+FVector(0,2500,0);
    }
    if (I>=10 && I<ContactCount) return Stations.Witness(I-10);
    if (I==8)
    {
        double Best=DBL_MAX;
        FVector Target=M.Pilot->Center();
        for (auto& R:M.Band)
            if (R->Site==BasinLife::HunterSite && R->HP>0)
            {
                const double D=FVector::DistSquared(R->Center(),M.Pilot->Center());
                if (D<Best) {Best=D;Target=R->Center();}
            }
        return Target;
    }
    return FVector::ZeroVector;
}

FString FWorldLife::Name(int32 I) const
{
    if (I>=0 && I<6) return Stations.Place(I);
    static const TCHAR* Names[]={TEXT("Poser"),TEXT("Roll Call"),TEXT("Wire Walk"),TEXT("Shift Clock")};
    if (I>=9 && I<ContactCount) return Names[I-9];
    return I==6?TEXT("Distress call"):I==7?TEXT("Front line"):I==8?TEXT("Bounty hunters"):TEXT("");
}

FString FWorldLife::Detail(const AAshfallMode& M,int32 I) const
{
    if (I>=0 && I<6)
    {
        static const TCHAR* Info[]={TEXT("Salvage winch"),TEXT("Frost coil"),TEXT("Patch press"),
            TEXT("Flux return"),TEXT("East road dealer"),TEXT("Bypass dealer")};
        return FString(Info[I])+TEXT("  /  Talk within 28 m");
    }
    if (I==6)
    {
        if (Mayday<=0) return TEXT("Monitoring rescue channel");
        if (M.Remaining(BasinLife::AmbushSite)) return TEXT("Destroy the ambush before linking");
        return FString::Printf(TEXT("Shield within 23 m  /  %ds left"),FMath::CeilToInt(Mayday));
    }
    if (I==7) return War.District>=0?War.Order(M):FString(TEXT("No active assault"));
    if (I==8) return Pursuit?TEXT("Defeat hunters or break away 450 m"):TEXT("Bounty issued at 60 heat");
    if (I==9)
    {
        if (Poser.Down) return TEXT("South ring road  /  Patrol down");
        if (Poser.Hostile) return TEXT("Break contact or take Poser down");
        if (Poser.Passed) return TEXT("Crossing clear  /  Talk within 28 m");
        return TEXT("South ring  /  Walk west along the paint");
    }
    if (I==10) return TEXT("The register of missing men  /  Talk within 28 m");
    if (I==11) return TEXT("The last working phone line  /  Talk within 28 m");
    if (I==12) return TEXT("The clock stopped at 10:08  /  Talk within 28 m");
    return {};
}

void FWorldLife::Claim(AAshfallMode& M,int32 District,int32 Owner)
{
    if (!M.Book->Claims.IsValidIndex(District) || Owner<0 || Owner>2) return;
    M.Book->Claims[District]=Owner;
    Stations.SetOwnership(M,District,Owner);
}

void FWorldLife::Wanted(AAshfallMode& M,int32 Amount)
{
    auto& B=*M.Book;
    const bool Posted=B.Heat>=BasinLife::Warrant;
    B.Heat=FMath::Clamp(B.Heat+Amount,0,100);
    if (B.Heat<BasinLife::Warrant) B.PursuitClock=12;
    else if (!Posted) B.PursuitClock=15;
}

void FWorldLife::StartCall(AAshfallMode& M)
{
    if (Mayday>0) return;
    auto& B=*M.Book;
    const FVector Roads[]={{-14800,-1900,466},{89200,8700,466},{-12300,94000,466},{-90000,-13400,466}};
    Beacon=B.RescueTurn%4;
    Crash=BasinLife::Ground(M,Roads[Beacon],Stations.Location(Beacon));
    Link=0;
    Ambushed=false;
    Mayday=B.SignalClock<0 ? -B.SignalClock : 150.f;
    const bool Resume=B.SignalClock<0;
    B.SignalClock=-Mayday;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* R=M.GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),Crash,FRotator(0,139,0),Params);
    Survivor=R;
    R->FinishPaint(false,false);
    R->SetActorEnableCollision(false);
    R->HP=12;
    R->Ground=true;
    R->Look=FRotator(-32,139,0);
    R->Stun=6;
    R->Pose(.033f);
    if (R->Beacon) R->Beacon->SetLightColor({.01f,.55f,1.f});
    if (!Resume)
    {
        if (M.LineLeft<=0) M.Speak(FString::Printf(TEXT("SOS%d"),B.RescueTurn%3));
        M.Notice(TEXT("Mayday  /  ")+Name(Beacon)+TEXT("    M  track signal"),false);
        M.Save();
    }
}

void FWorldLife::EndCall(AAshfallMode& M,bool Saved)
{
    if (Beacon<0) return;
    auto& B=*M.Book;
    if (Saved)
    {
        ++B.Rescues;
        B.Credits+=240;
        ++B.Scrap;
        if (War.District==Beacon) B.Support+=40;
        else Claim(M,Beacon,B.Claims[Beacon]==2?0:1);
        Wanted(M,10);
        M.FX->Shield(Crash,1480);
        M.Speak(TEXT("Rescue"));
        M.ContinueWith(TEXT("AirOut"));
        M.ContinueWith(TEXT("AirBack"));
        M.Notice(TEXT("Pilot recovered  /  +240 CR   +1 alloy"));
    }
    else
    {
        if (War.District!=Beacon && B.Claims[Beacon]==0) Claim(M,Beacon,2);
        if (M.LineLeft<=0)
        {
            M.Speak(TEXT("LostSignal"));
            M.ContinueWith(TEXT("Hush"));
        }
        M.Notice(TEXT("Mayday expired  /  signal lost"),false);
    }
    Clear(M,BasinLife::AmbushSite);
    if (Survivor.IsValid()) Survivor->Destroy();
    Survivor.Reset();
    Beacon=-1;
    Mayday=Link=0;
    if (Pin==6) Pin=-1;
    ++B.RescueTurn;
    B.SignalClock=95;
    M.Save();
}

int32 FWorldLife::HunterCount(const AAshfallMode& M) const
{
    return M.Remaining(BasinLife::HunterSite);
}

void FWorldLife::StartHunt(AAshfallMode& M)
{
    if (Pursuit) return;
    Pursuit=true;
    Chase=0;
    const double Bearing=M.Pilot->Look.Yaw+125;
    const FVector Here=M.Pilot->GetActorLocation();
    BasinLife::Pursuer(M,Here,Bearing,BasinLife::HunterSite,M.Book->Hunters%2?2:1,true);
    if (M.Book->Heat>=80) BasinLife::Pursuer(M,Here,Bearing+128,BasinLife::HunterSite,0,false);
    M.Speak(TEXT("Hunt"));
    M.ContinueWith(TEXT("Debt"));
    M.ContinueWith(TEXT("Bounty"));
    M.Notice(TEXT("Warrant active  /  escape 450 m or destroy hunters"),false);
    M.Save();
}

void FWorldLife::Tick(AAshfallMode& M,float Dt)
{
    auto& B=*M.Book;
    auto& P=*M.Pilot;
    const FVector Here=P.GetActorLocation();
    Stations.Tick(M,Dt);
    Poser.Tick(M,Dt);
    Nearby=-1;
    double Best=2800;
    for (int32 I=0;I<ContactCount;++I)
    {
        if ((I>=6 && I<9) || (I==9 && !Poser.Passed)) continue;
        const double D=FVector::Dist(Here,Point(M,I));
        if (D<=Best) {Best=D; Nearby=I;}
    }
    War.Tick(M,Dt);
    B.SupplyClock-=Dt;
    if (B.SupplyClock<=0)
    {
        B.SupplyClock=BasinLife::Restock;
        B.Purchases=B.Traded=0;
    }
    if (Beacon<0)
    {
        if (B.SignalClock<0) StartCall(M);
        else
        {
            B.SignalClock=FMath::Max(0.f,B.SignalClock-Dt);
            if (B.SignalClock<=0 && M.LineLeft<=0 && M.Toast<=0) StartCall(M);
        }
    }
    else
    {
        Mayday-=Dt;
        B.SignalClock=-Mayday;
        const double D=FVector::Dist(Here,Crash);
        if (Survivor.IsValid() && D<44000)
        {
            Survivor->Pose(Dt);
            M.FX->WreckFire(Crash-FVector(0,0,440),-1.f);
        }
        if (!Ambushed && D<10500)
        {
            Ambushed=true;
            const int Hazard=B.RescueTurn%3;
            if (Hazard!=1)
            {
                BasinLife::Pursuer(M,Crash,160,BasinLife::AmbushSite,0,false);
                if (Hazard==2) BasinLife::Pursuer(M,Crash,85,BasinLife::AmbushSite,1,false);
                if (M.LineLeft<=0) M.Speak(TEXT("Raid"));
            }
        }
        const bool Connecting=D<=2300 && P.Guard && M.Remaining(BasinLife::AmbushSite)==0;
        Link=Connecting?Link+Dt:0;
        if (Link>=3.f || Mayday<=0) EndCall(M,Link>=3.f);
    }

    if (!Pursuit && B.Heat>=BasinLife::Warrant && M.Active<0)
    {
        const float Before=B.PursuitClock;
        B.PursuitClock-=Dt;
        if (Before>10 && B.PursuitClock<=10)
        {
            M.Notice(TEXT("Bounty posted  /  a trader can scrub your ID"),false);
            if (M.LineLeft<=0) M.Speak(TEXT("Tracked"));
        }
        if (B.PursuitClock<=0 && M.LineLeft<=0) StartHunt(M);
    }
    else if (Pursuit)
    {
        const bool Defeated=HunterCount(M)==0;
        Chase=FVector::Dist(Here,Point(M,8))>=45000?Chase+Dt:0.f;
        if (Defeated || Chase>=3.f)
        {
            if (M.Speaker==TEXT("Holt") || M.CurrentCue==TEXT("Bounty")) M.Silence();
            Clear(M,BasinLife::HunterSite);
            if (Defeated)
            {
                ++B.Hunters;
                B.Credits+=500;
                B.Scrap+=2;
                M.Notice(TEXT("Hunters down  /  +500 CR   +2 alloy"));
            }
            else M.Notice(TEXT("Bounty trail broken  /  stay mobile"));
            B.Heat=Defeated?0:40;
            B.PursuitClock=12;
            Pursuit=false;
            if (Pin==8) Pin=-1;
            if (M.LineLeft<=0) M.Speak(TEXT("Escaped"));
            M.Save();
        }
    }
    Autosave+=Dt;
    if (Autosave>=20.f) {Autosave=0;M.Save();}
}
