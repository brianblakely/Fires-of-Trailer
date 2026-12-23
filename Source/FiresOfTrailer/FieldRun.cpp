#include "Ashfall.h"
#include "Barrage.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

// A continuous traversal test of Dead Circuit. Start with a pilot who has
// cleared Railhead and bought a refit. No cuts or objective skips.
void AAshfallMode::LifelineRun(float Dt)
{
    ADrifter& P=*Pilot;
    RunForward=RunSide=0;
    RunKeys.Reset();
    if (Frame==1)
    {
        SetPaid(0);
        Book->Tier=1;
        Book->Parts=3;
        Book->Credits=100;
        ReleaseJob();
        ResetRig();
        Populate();
        Chapter=1;
        State=EPhase::Board;
    }
    if (Frame==FilmRate/2)
    {
        Previewed=10;
        Speak(TEXT("Job10"),false);
    }
    if (Frame==FilmRate*6) Select(10);
    if (State!=EPhase::Pilot) return;
    if (Paid(10)) { HoldTime+=Dt; return; }
    const FVector To=Destination()-P.GetActorLocation();
    const double Range=To.Size2D();
    if (Frame%FilmRate==0)
        UE_LOG(LogTemp,Display,TEXT("Lifeline %.1f | %s | %.1f m | %.1f HP"),DemoTime,*Objective(),Range*.01,P.HP);
    if (Ops.Kind()==EOpAction::Fight && Remaining(FOperations::Site))
    {
        for (auto& Unit:Band)
            if (Unit->Site==FOperations::Site && Unit->HP>0 && Unit->Center().Equals(Destination()))
                Pinned=Unit;
        const bool Blind=Blocked(P.Center(),Destination());
        if (Blind || (DemoTime>23 && DemoTime<24.3f)) RunKeys.Add(EKeys::SpaceBar);
        RunForward=Range>(Blind?1250:4800) ? .95f : .04f;
        RunSide=Blind?.5f:FMath::Sin(DemoTime*2.1f)*.6f;
        if (Frame%FilmRate==0)
            UE_LOG(LogTemp,Display,TEXT("Approach %s vs %s | behind cover %d"),*P.Center().ToString(),*Destination().ToString(),int(Blind));
        if (Lock && Lock->Site==FOperations::Site)
        {
            RunKeys.Add(EKeys::LeftMouseButton);
            if (P.Launch<=0) RunKeys.Add(EKeys::Q);
        }
        if (P.HP<75 && Book->Parts) RunKeys.Add(EKeys::R);
        return;
    }
    Pinned=nullptr;
    if (Range>2100)
        P.Look=FMath::RInterpTo(P.Look,FRotator(-6.,To.Rotation().Yaw,0),Dt,4);
    const FVector Move=FRotator(0,P.Look.Yaw,0).UnrotateVector(To.GetSafeNormal2D());
    if (Range>1220)
    {
        RunForward=Move.X;
        RunSide=Move.Y;
        if (Range>3200 && P.Energy>37) RunKeys.Add(EKeys::LeftShift);
    }
    if (Ops.Kind()==EOpAction::Guard && Range<1810) RunKeys.Add(EKeys::RightMouseButton);
    if (Ops.Kind()==EOpAction::Shelling)
    {
        if (Objective().Contains(TEXT("Dodge")) || Objective().Contains(TEXT("Shield"))) RunKeys.Add(EKeys::RightMouseButton);
        if (Range<1850)
        {
            P.Look.Yaw+=Dt*16;
            P.Look.Pitch=FMath::FInterpTo(P.Look.Pitch,-16.f,Dt,.7f);
        }
    }
}

// A two-minute sequence of playable encounters. Between edits only the gamepad
// axes, button presses and tracking selection drive the pilot. Use the ordinary
// camera so aim, damage, cover and HUD agree with manual play.
void AAshfallMode::FieldRun(float Dt)
{
    ADrifter& P=*Pilot;
    const float T=DemoTime;
    auto At=[this](float A){return Frame==1+FMath::RoundToInt(A*FilmRate);};
    auto Between=[T](float A,float B){return T>=A && T<B;};
    RunForward=RunSide=0;
    RunKeys.Reset();
    auto Key=[this](FKey Button,bool Down){if (Down) RunKeys.Add(Button);};
    auto Cut=[this]()
    {
        if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    };
    auto Start=[&](FVector Spot,double Yaw,int Job,int Kit)
    {
        Cut();
        if (Active==9) EndCrossing();
        ResetRig();
        P.Look=FRotator(-6,Yaw,0);
        P.SetActorLocationAndRotation(Spot,FRotator(0,Yaw,0));
        Book->Fit=Kit;
        P.BuildKit(Kit);
        P.Pose(Dt);
        Elapsed=46;
        State=EPhase::Pilot;
        Select(Job);
        Clean=false;
    };
    if (At(0)) Start({0,0,466},6.5,0,0);
    if (At(17))
    {
        Cut();
        FX->Engine(0,0);
        FX->Chime();
        Toast=0;
        State=EPhase::Board;
        Page=Row=0;
    }
    if (At(17.7f)) Upgrade();
    if (At(18.6f)) {Page=1;Row=0;Equip(1);}
    if (At(20)) Start({152000,15500,466},8,5,1);
    if (At(36)) Start({47500,-56000,466},0,1,3);
    if (At(55)) Start({-169000,-25600,466},187,7,2);
    if (At(70)) Start({120840,10560,466},5.53,9,0);
    if (At(90)) Start({19900,-168600,466},-83,8,1);
    if (At(104))
    {
        Start({60460,-56000,466},0,3,0);
        // Stage the Drydock command rig on the Furnace floor for a close duel.
        for (auto& R:Band) if (R->Site==3 && R->Ace)
        {
            R->Anchor={67100,-56000,466};
            R->SetActorLocationAndRotation(R->Anchor,FRotator(0,180,0));
            R->PlantL=R->PlantR=R->Drift=FVector::ZeroVector;
            R->Think=1.25;
            R->Launch=2.5;
        }
    }
    if (State!=EPhase::Pilot)
    {
        if (State==EPhase::Lost && Frame%FilmRate==0)
            UE_LOG(LogTemp,Warning,TEXT("Field Run lost at %.2f"),T);
        return;
    }
    const FVector Here=P.GetActorLocation();
    auto Find=[&](int Site)->ADrifter*
    {
        ADrifter* Best=nullptr;
        double Range=42000;
        for (auto& R:Band)
        {
            if (R->Site!=Site || R->HP<=0 || (Site==3 && !R->Ace) ||
                (Site==8 && R->Ace && Remaining(8)>1)) continue;
            double D=FVector::Distance(Here,R->Center());
            if (Blocked(P.Center(),R->Center())) D+=22000;
            if (R==Pinned) D*=.65;
            if (D<Range) {Best=R;Range=D;}
        }
        return Best;
    };
    auto Look=[&](FVector Spot,float Rate=5.f)
    {
        Pinned=nullptr;
        const FVector Dir=Spot-P.Center();
        const double Dist=FMath::Max(1400.,Dir.Size2D());
        FRotator Goal=Dir.Rotation();
        Goal.Yaw-=FMath::RadiansToDegrees(FMath::Atan2(P.Cockpit?0.:536.,Dist));
        Goal.Pitch=FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Dir.Z-(P.Cockpit?96.:357.),Dist)),-41.,31.);
        P.Look=FMath::RInterpTo(P.Look,Goal,Dt,Rate);
    };
    auto Track=[&](ADrifter* R)
    {
        if (Pinned!=R) Occluded=0;
        Pinned=R;
    };
    auto To=[&](FVector Point,float Pace=1.f)
    {
        const FVector D=Point-Here;
        const FVector Axis=FRotator(0,P.Look.Yaw,0).UnrotateVector(D.GetSafeNormal2D());
        const float Amount=FMath::Clamp(float(D.Size2D()/920.),0.f,Pace);
        RunForward=Axis.X*Amount;
        RunSide=Axis.Y*Amount;
    };
    auto SwitchView=[&](float A,float B)
    {
        if (At(A)||At(B)) {Key(EKeys::C,true);Cut();}
    };
    auto Fire=[&](bool On){Key(EKeys::LeftMouseButton,On);};
    auto Guard=[&](bool On){Key(EKeys::RightMouseButton,On);};
    auto Boost=[&](bool On){Key(EKeys::LeftShift,On);};
    auto Rise=[&](bool On){Key(EKeys::SpaceBar,On);};
    auto Rockets=[&](bool On){Key(EKeys::Q,On);};
    auto Dodge=[&](bool On){Key(EKeys::LeftControl,On);};
    auto Patch=[&](bool On){Key(EKeys::R,On && P.HP<P.MaxHP-27 && Book->Parts>0);};
    Clean=Between(0,1.35f) || Between(20,22) || Between(36,37.25f) || Between(90,92) || T>=118.5;
    if (T<17)
    {
        ADrifter* Target=Find(0);
        if (T<4.6 || !Target)
        {
            Look({36500,3890,285},4);
            To({32700,3230,466});
            Boost(Between(1.35,4.6));
        }
        else
        {
            Track(Target);
            const float Range=FVector::Dist(Here,Target->GetActorLocation());
            RunForward=Range>6400?.94f:.08f;
            RunSide=Between(6.8,8.28)?1:Between(10,13)?-.89f:0;
            Rockets(At(5.52f) || At(12.4f));
            Dodge(At(7.04f) || At(10.43f));
            Guard(Between(7.9,8.78));
            Fire(Between(6.06,7.47) || T>9.28);
        }
        Patch(At(14.3f));
    }
    else if (T<36)
    {
        const FVector Tower=TargetPoint(0);
        if (Stage==0)
        {
            To(Tower+FVector(-760,0,0));
            Look(Tower+FVector(0,0,340),4);
            Boost(FVector::Dist2D(Here,Tower)>3000);
            Rise(Between(21.8,22.46));
            if (T>25) Guard(true);
        }
        else if (T<31)
        {
            Look({176700,34100,4230},3.3f);
            Guard(T<29);
            RunSide=-.31;
        }
        else
        {
            ADrifter* Target=Find(5);
            if (Target) Track(Target);
            RunSide=.8;
            Dodge(At(31.85f));
            Rockets(At(31.55f));
            Fire(T>=31.8 && Target);
            Patch(At(32.1f));
        }
    }
    else if (T<55)
    {
        ADrifter* Target=Find(1);
        if (Cargo)
        {
            // Use the lateral service passage on the trip back with the recorder.
            const FVector Escape(72500,-45100,466);
            Look(Escape+FVector(0,0,445),3.5f);
            To(Escape+FVector(0,-1280,0),T<50?.34f:.9f);
            Boost(T>=51.33 && Here.Y<-49000);
            Guard(T>52.5);
        }
        else if (T<39.25 || !Target || T>=47)
        {
            const FVector Goal(73000,-56000,466);
            Look(Goal+FVector(8800,0,580),3);
            To(Goal);
            Boost(T<39.25 || (T>=47 && Here.X<70500));
            Rise(Between(37.1,37.8));
        }
        else
        {
            Track(Target);
            RunSide=Between(43,44.85)?-.83f:Between(45,46.5)?.88f:0;
            Guard(Between(39.25,42.35));
            Fire(T>=42.42);
            Rockets(At(44.53f));
            Dodge(At(45.36f));
        }
        SwitchView(46.93f,51.87f);
        Patch(At(47.2f));
    }
    else if (T<70)
    {
        if (Active==7 && Cracked<3)
        {
            const FVector Tank=Destination();
            Look(Tank);
            const double Range=FVector::Dist(Here,Tank);
            RunForward=Range>12600?1:Range<6000?-.5:0;
            RunSide=T>59?.58f:0;
            Boost(T<56.55 && Range>11000);
            Rise(Between(56.65,57.68));
            Fire(T>=57.5);
            Dodge(At(60.9f));
        }
        else if (auto* R=Find(7))
        {
            Track(R);
            Fire(true);
            Rockets(P.Launch<=0);
            RunSide=-.9;
            Dodge(At(64.4f));
        }
        if (T>66.4)
        {
            Look({-199500,-27500,1180},3);
            To({-195000,-26300,466});
            Boost(true);
            Rise(T<67.23);
        }
        Patch(At(63.8f) || At(67.4f));
    }
    else if (T<90)
    {
        auto* Hostile=Find(10);
        if (Hostile)
        {
            Track(Hostile);
            Rockets(P.Launch<=0);
            Fire(T>77.5 && P.Guard==false);
            RunSide=FMath::Sin(T*1.7)*.79;
            Guard(Between(78.5,79.19));
            Dodge(At(80.55f));
        }
        else
        {
            Look({167000,16500,550},4);
            To(Destination()-FVector(1500,1830,0),.8f);
        }
        if (T>=85.5)
        {
            Look({151600,14900,100},4);
            To({145000,12400,466});
            Boost(T<88);
            Rise(T<86.76);
        }
        Patch(At(82));
    }
    else if (T<104)
    {
        ADrifter* Target=Find(8);
        if (T<92.8 || !Target) Look({22000,-188000,570});
        else Track(Target);
        RunForward=T<93.2?1:0;
        RunSide=T<93.2?0:T<96.8?.84:-.91;
        Boost(T<92.83);
        Rise(T<91.24 || Between(97.3,97.95));
        Rockets(At(93.26f) || At(98.9f));
        Dodge(At(94.9f) || At(99.3f));
        Guard(Between(96.1,97.1) || Between(101.4,102.33));
        Fire(T>93.18 && Target);
        Patch(At(93.4f)||At(95.6f)||At(96.2f)||At(98.8f)||At(101.76f)||At(103.4f));
    }
    else
    {
        ADrifter* Target=Find(3);
        if (Target)
        {
            if (T<105.45)
            {
                const FVector D=Target->Center()-P.Center();
                P.Look=FMath::RInterpTo(P.Look,D.Rotation(),Dt,8.f);
            }
            else Track(Target);
            RunForward=T<105.18?1:T>110 && T<111.2?.8:0;
            Boost(T<105.18);
            Key(EKeys::X,At(105.37f));
            Key(EKeys::F,At(106.18f) || At(111.67f));
            Guard(Between(107.45,108.47));
            RunSide=Between(108.48,109.93)?-.78f:0;
            Dodge(At(108.79f));
            Fire(Between(109.3,110.07) || T>=112.21);
            Rockets(At(112.85f));
            Patch(At(109.55f));
        }
        else
        {
            Look({82700,-56000,805},4);
            To({78900,-56000,466});
            Boost(T>116.8 && Here.X<77000);
            Guard(T>117.72);
        }
    }
    if (Frame%FilmRate==0)
        UE_LOG(LogTemp,Display,TEXT("Run %3d at %6d %7d %4d | HP %3d EN %3d | job %2d %d left | %d parts %4d cr | T%d C%d R%d | %s"),
            Frame/FilmRate,int(Here.X),int(Here.Y),int(Here.Z),int(P.HP),int(P.Energy),Active,Remaining(Active),
            Book->Parts,Book->Credits,Stage,Cracked,int(Cargo),*Message);
}
