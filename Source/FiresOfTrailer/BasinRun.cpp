#include "Ashfall.h"
#include "Barrage.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

// An isolated pilot visits Roll Call, follows a lead, then takes both routes
// through the checkpoint. Cuts skip travel. All crossings use normal movement,
// line-of-sight detection and weapons with an unmodified starting machine.
void AAshfallMode::PilotsRun(float Dt)
{
    auto& L=WorldLife;
    auto& P=*Pilot;
    RunKeys.Reset();
    RunForward=RunSide=0;
    const float T=DemoTime;
    auto At=[&](float S){return Frame==1+FMath::RoundToInt(S*FilmRate);};
    auto Cut=[&](int I,double Yaw,double Back)
    {
        PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        P.Look=FRotator(-6,Yaw,0);
        FRotator Heading(0,Yaw,0);
        P.SetActorLocationAndRotation(L.Point(*this,I)-Heading.Vector()*Back,Heading);
        P.Drift=FVector::ZeroVector;
        P.Motion={};
        P.Vertical=0;
        Pinned=Lock=nullptr;
        L.Pin=I;
        L.Vendor=-1;
        L.Talking=false;
        State=EPhase::Pilot;
        Toast=0;
        Elapsed=90;
        Silence();
    };
    auto Meet=[&](int32 Who)
    {
        if (L.Nearby!=Who) {UE_LOG(LogTemp,Error,TEXT("Missed pilot %d"),Who); return;}
        L.OpenContact(*this,Who);
    };
    if (At(0))
    {
        ReleaseJob();
        Book->WarClock=Book->SignalClock=180;
        Cut(10,-100,5350);
    }
    if (T<3.5f && FVector::Dist2D(L.Point(*this,10),P.GetActorLocation())>2070) RunForward=.82f;
    if (At(3.5f)) Meet(10);
    if (At(8.5f)) L.Buy(*this);
    if (At(16.5f)) L.Choice=1;
    if (At(16.9f)) L.Buy(*this);
    if (At(28.5f))
    {
        State=EPhase::Basin;
        L.Row=12;
        Toast=0;
        FX->Chime();
    }
    if (At(29.4f)) L.Row=9;
    if (At(30.4f)) Cut(9,-90,0);
    if (T>=30.4f && T<44.5f)
    {
        if (!L.Poser.Passed) RunForward=1;
        else if (L.Poser.Rig.IsValid())
        {
            const FRotator Head=(L.Poser.Rig->Center()-P.Center()).Rotation();
            P.Look=FMath::RInterpTo(P.Look,FRotator(-6,Head.Yaw-16,0),Dt,3);
        }
    }
    if (At(44.5f)) Meet(9);
    if (At(48.9f)) L.Buy(*this);
    if (At(57))
    {
        L.Poser.Stop(*this);
        Cut(9,-90,0);
    }
    if (T>=57 && T<65) RunForward=1;
    if (T>=62.55f && T<63.35f) RunSide=-1;
    if (L.Poser.Hostile && L.Poser.Rig.IsValid())
    {
        Pinned=L.Poser.Rig.Get();
        if (T>=65.2f && Lock==Pinned) RunKeys.Add(EKeys::LeftMouseButton);
    }
    if (Frame%FilmRate==1)
        UE_LOG(LogTemp,Display,TEXT("Pilots %.0f | %s | %.1fm | pass %d | hostile %d | down %d"),
            T,*CurrentCue,(FPoser::Start().Y-P.GetActorLocation().Y)*.01,L.Poser.Passed,L.Poser.Hostile,L.Poser.Down);
}

// -AshBasinRun uses an isolated pilot and a short encounter schedule. Edits
// reposition the pilot at the yard, the moving caravan, and the west road.
// Combat and shield pickups use the ordinary Drive / Simulate path.
void AAshfallMode::BasinRun(float Dt)
{
    auto& L=WorldLife;
    auto& P=*Pilot;
    RunKeys.Reset();
    RunForward=RunSide=0;
    const float T=DemoTime;
    auto At=[&](float S){return Frame==1+FMath::RoundToInt(S*FilmRate);};
    auto Cut=[&](FVector Spot,double Bearing)
    {
        PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        P.SetActorLocationAndRotation(Spot,FRotator(0,Bearing,0));
        P.Look=FRotator(-6,Bearing,0);
        P.Drift=FVector::ZeroVector;
        P.Vertical=0;
        Pinned=Lock=nullptr;
        Toast=0;
        Elapsed=90;
        L.Vendor=-1;
        State=EPhase::Pilot;
    };
    auto Open=[&](int Vendor)
    {
        if (L.Nearby!=Vendor) {UE_LOG(LogTemp,Error,TEXT("Missed meeting %d"),Vendor);return;}
        L.Vendor=Vendor;
        L.Choice=0;
        State=EPhase::Contact;
        FX->Chime();
        FX->Engine(0,0);
        Toast=0;
        Speak(FString::Printf(TEXT("Greet%d"),Vendor),false);
    };
    if (At(0))
    {
        ReleaseJob();
        Book->Tier=2;
        Book->SignedOff=31;
        Book->Credits=1940;
        Book->Parts=13;
        Book->Heat=34;
        Book->WarClock=180;
        Book->SignalClock=180;
        ResetRig();
        Populate();
    }
    if (At(1.6f))
    {
        L.Pin=0;
        Cut({0,0,466},149);
        Speak(TEXT("Pilot"));
    }
    if (At(5.8f)) Open(0);
    if (At(7.3f)) L.Choice=2;
    if (At(8.4f)||At(9.3f)||At(10.9f)) L.Buy(*this);
    if (At(10)) L.Choice=3;
    if (At(12.5f))
    {
        L.Row=0;
        Toast=0;
        State=EPhase::Basin;
        FX->Chime();
    }
    if (At(13.7f)) L.Row=4;
    if (At(16))
    {
        L.Pin=4;
        Cut(L.Point(*this,4)-FVector(9250,1350,0),8);
    }
    if (At(21)) Open(4);
    if (At(23.4f)) L.Choice=2;
    if (At(24.5f)) L.Buy(*this);
    if (At(26))
    {
        Cut({0,0,466},-173);
        L.StartCall(*this);
        L.Pin=6;
    }
    if (At(42))
    {
        L.War.Begin(*this,0);
        L.Pin=7;
        Cut(L.War.Muster+FVector(15000,3500,0),-166);
    }
    if (At(55))
    {
        Cut({4600,520,466},62);
        L.Wanted(*this,30);
        Book->PursuitClock=1;
    }
    if (T>56 && L.Pursuit) L.Pin=8;
    if (Frame%FilmRate==1)
        UE_LOG(LogTemp,Display,TEXT("Road %.0f | %s | %d m | %d hostiles | %d hp | %d heat | %d rescues | %d hunts | %d mods"),
               T,*L.Name(L.Pin),int(FVector::Distance(L.Point(*this,L.Pin),P.GetActorLocation())*.01),
               Remaining(12)+Remaining(13)+Remaining(14),int(P.HP),Book->Heat,Book->Rescues,Book->Hunters,Book->Mods);
    if (State!=EPhase::Pilot) return;
    const FVector Here=P.GetActorLocation();
    const int Site=T<42?13:T<55?12:14;
    ADrifter* Target=nullptr;
    double Best=40000;
    for (auto& R:Band)
    {
        if (R->Site!=Site || R->HP<=0) continue;
        const double Range=FVector::Dist(Here,R->Center())+(Blocked(P.Center(),R->Center())?16000.:0.);
        if (Range<Best) {Target=R; Best=Range;}
    }
    if (Target)
    {
        Pinned=Target;
        RunSide=FMath::Sin(T*1.7f)*.5f;
        RunForward=Best>4100?.92f:.04f;
        if (Blocked(P.Center(),Target->Center())) RunKeys.Add(EKeys::SpaceBar);
        if (Lock && Lock->Site==Site)
        {
            RunKeys.Add(EKeys::LeftMouseButton);
            if (P.Launch<=0) RunKeys.Add(EKeys::Q);
        }
        if (P.HP<P.MaxHP-33) RunKeys.Add(EKeys::R);
        return;
    }
    if (L.Visible(L.Pin) && (L.Pin==0 || L.Pin==4 || L.Pin==6))
    {
        const FVector Delta=L.Point(*this,L.Pin)-Here;
        const double Range=Delta.Size2D();
        const FVector Direction=FRotator(0,P.Look.Yaw,0).UnrotateVector(Delta.GetSafeNormal2D());
        if (Range>1590)
        {
            RunForward=Direction.X;
            RunSide=Direction.Y;
            if (Range>4000) RunKeys.Add(EKeys::LeftShift);
        }
        if (Range>1200) P.Look=FMath::RInterpTo(P.Look,FRotator(-6,Delta.Rotation().Yaw-4,0),Dt,5);
        if (L.Pin==6 && Range<2200) RunKeys.Add(EKeys::RightMouseButton);
    }
    else if (T>=26)
    {
        P.Look.Yaw+=Dt*(T<42?9:17);
        if (T>62) {RunForward=1;RunKeys.Add(EKeys::LeftShift);RunKeys.Add(EKeys::SpaceBar);}
    }
}
