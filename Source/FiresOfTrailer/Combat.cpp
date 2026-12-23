#include "Ashfall.h"
#include "Barrage.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraTypes.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

bool AAshfallMode::Blocked(FVector A,FVector B) const
{
    return GetWorld()->LineTraceTestByObjectType(A,B,FCollisionObjectQueryParams(ECC_WorldStatic));
}

ADrifter* AAshfallMode::Acquire(FVector Origin,FVector Axis,float Cone) const
{
    ADrifter* Best=nullptr;
    double Rating=Cone;
    for (const auto& Rig : Band)
    {
        if (Rig->HP<=0) continue;
        const FVector D=Rig->Center()-Origin;
        const double Aim=D.GetSafeNormal()|Axis;
        if (D.SizeSquared()>FMath::Square(45000.) || Aim<Rating || Blocked(Origin,Rig->Center())) continue;
        Rating=Aim;
        Best=Rig;
    }
    return Best;
}

void AAshfallMode::Drive(float Dt)
{
    ADrifter& P=*Pilot;
    auto Held=[this](FKey Key) {return GameplayReel?RunKeys.Contains(Key):PC->IsInputKeyDown(Key);};
    auto Tap=[this](FKey Key) {return GameplayReel?RunKeys.Contains(Key):PC->WasInputKeyJustPressed(Key);};
    float DX=0,DY=0;
    if (!GameplayReel) PC->GetInputMouseDelta(DX,DY);
    bool Lift=Held(EKeys::SpaceBar),Slide=Held(EKeys::LeftShift),Guard=Held(EKeys::RightMouseButton);
    bool Fire=Held(EKeys::LeftMouseButton),Rockets=Tap(EKeys::Q),Punch=Tap(EKeys::F);
    bool Dodge=Tap(EKeys::LeftControl) || Tap(EKeys::LeftAlt);
    bool Kick=Tap(EKeys::MiddleMouseButton) || Tap(EKeys::X);
    float X=int(Held(EKeys::W))-int(Held(EKeys::S)),Y=int(Held(EKeys::D))-int(Held(EKeys::A));
    if (Automated)
    {
        // Attract mode uses exactly the same damage, weapon, movement and resource systems.
        const float T=DemoTime;
X=((T>=47 && T<48.65) || (T>=49.55 && T<55.3) || (T>=55.33 && T<59.32) ||
           (T>=65 && T<66.2) || (T>=81.3 && T<83.54) || (T>=87 && T<89.5) ||
           (T>=89.5 && T<90.68)) ? 1.f : 0.f;
        Y=T>=69.5 && T<70.42 ? -1.f : T>=71 && T<72.15 ? 1.f : 0.f;
        Slide=(T>=55.85 && T<59.32) || (T>=65.15 && T<65.81) ||
              (T>=81.3 && T<83.54) || (T>=89.5 && T<90.68);
        Lift=(T>=56.95 && T<57.78) || (T>=74.4 && T<74.99) || (T>=81.72 && T<82.4);
        Guard=(T>=61.33 && T<63.62) || (T>=70.5 && T<71.6);
        Fire=(T>=63.68 && T<64.95) || (T>=66.72 && T<68.29) ||
             (T>69.44 && T<70.38) || (T>=84.9 && T<86.32) || (T>93.85 && T<95.35);
        Rockets=(T>=71.8 && T<71.98) || (T>=86.3 && T<86.48) || (T>=96.65 && T<96.8);
        Dodge=Cue()==2088 || Cue()==2131;
        Kick=Cue()==2727;
        Punch=T>=91.64 && T<91.74;
    }
    else
    {
        auto Axis=[this](FKey Key)
        {
            if (GameplayReel) return Key==EKeys::Gamepad_LeftY?RunForward:Key==EKeys::Gamepad_LeftX?RunSide:0.f;
            const float Value=PC->GetInputAnalogKeyState(Key);
            return FMath::Sign(Value)*FMath::Clamp((FMath::Abs(Value)-.16f)/.84f,0.f,1.f);
        };
        X+=Axis(EKeys::Gamepad_LeftY);
        Y+=Axis(EKeys::Gamepad_LeftX);
        const float Sense=Book->Sensitivity, VerticalSense=Sense*(Book->InvertY?-1.f:1.f);
        P.Look.Yaw+=Axis(EKeys::Gamepad_RightX)*Dt*193.f*Sense;
        P.Look.Pitch+=Axis(EKeys::Gamepad_RightY)*Dt*124.f*VerticalSense;
        Fire|=Held(EKeys::Gamepad_RightTrigger) || Axis(EKeys::Gamepad_RightTriggerAxis)>.08f;
        Guard|=Held(EKeys::Gamepad_LeftTrigger) || Axis(EKeys::Gamepad_LeftTriggerAxis)>.08f;
        Slide|=Held(EKeys::Gamepad_LeftShoulder);
        Lift|=Held(EKeys::Gamepad_FaceButton_Bottom);
        Dodge|=Tap(EKeys::Gamepad_FaceButton_Right);
        Punch|=Tap(EKeys::Gamepad_FaceButton_Left);
        Kick|=Tap(EKeys::Gamepad_FaceButton_Top);
        Rockets|=Tap(EKeys::Gamepad_RightShoulder);
        P.Look.Yaw=FRotator::NormalizeAxis(P.Look.Yaw+DX*1.65*Sense);
        P.Look.Pitch=FMath::Clamp(P.Look.Pitch+DY*1.65*VerticalSense,-67.,70.);
        if (Tap(EKeys::T) || Tap(EKeys::Gamepad_RightThumbstick))
        {
            if (Pinned) Pinned=nullptr;
            else
            {
                Pinned=Acquire(P.Center(),P.Look.Vector(),.52f);
                Occluded=0;
                if (!Pinned) Notice(TEXT("No visible target in range"),false);
            }
        }
        if (Pinned)
        {
            const FVector D=Pinned->Center()-P.Center();
            Occluded=Blocked(P.Center(),Pinned->Center()) ? Occluded+Dt:0.f;
            if (Pinned->HP<=0 || D.Size()>46000. || Occluded>.65f) Pinned=nullptr;
            else
            {
                const double Range=FMath::Max(870.,D.Size2D());
                FRotator Desired=D.Rotation();
                Desired.Yaw-=FMath::RadiansToDegrees(FMath::Atan2(P.Cockpit?0.:430.,Range));
                Desired.Pitch=FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(D.Z-(P.Cockpit?96.:357.),Range)),-60.,60.);
                P.Look=FMath::RInterpTo(P.Look,Desired,Dt,D.Size()<5000 ? 17.f:9.f);
            }
        }
        if (Tap(EKeys::H)) Clean=!Clean;
        if (Tap(EKeys::C) || Tap(EKeys::Gamepad_LeftThumbstick))
        {
            P.Cockpit=!P.Cockpit;
            P.SetActorHiddenInGame(P.Cockpit);
        }
        if (Tap(EKeys::R) || Tap(EKeys::Gamepad_DPad_Down))
        {
            if (Book->Parts>0 && P.HP<P.MaxHP)
            {
                --Book->Parts;
                P.HP=FMath::Min(P.MaxHP,P.HP+((Book->Mods&4) ? 55.f:35.f));
                Notice(TEXT("Armor patched  /  -1 part"));
                Save();
            }
            else Notice(P.HP>=P.MaxHP?TEXT("Armor intact"):TEXT("Repair requires 1 part"),false);
        }
    }
    const FRotator Facing(0,P.Look.Yaw,0);
    P.SetActorRotation(FMath::RInterpTo(P.GetActorRotation(),Facing,Dt,P.Evade>0 ? 15.f : 12.f));
    FMinimalViewInfo View;
    Camera(View);
    Sight=View.Location;
    Ray=View.Rotation.Vector();
    if (Automated && Clean) { Sight=P.Center(); Ray=P.Look.Vector(); }
    Lock=Acquire(Sight,Ray,.9915);
    if (Pinned && Occluded<=0 && ((Pinned->Center()-Sight).GetSafeNormal()|Ray)>.93)
        Lock=Pinned;
    if (P.Energy<=.2f) P.Dash=.95f;
    P.Dash-=Dt;
    if (P.Dash>0) Lift=Slide=Guard=false;
    if (Slide && X==0 && Y==0) X=1;
    const FVector Direction=Facing.RotateVector(FVector(X,Y,0).GetClampedToMaxSize(1.));
    P.EvadeCool=FMath::Max(0.f,P.EvadeCool-Dt);
    P.KneeLock=FMath::Max(0.f,P.KneeLock-Dt);
    P.Chain=FMath::Max(0.f,P.Chain-Dt);
    P.Parry=FMath::Max(0.f,P.Parry-Dt);
    if (Dodge && P.Energy>=13 && P.EvadeCool<=0 && P.Pulse<.36f && P.Knee<.37f)
        BeginEvade(P,Direction.IsNearlyZero() ? -Facing.Vector() : Direction);
    if (P.Evade>0 || P.Pulse>.31f || P.Knee>.35f) Guard=false;
    if (Guard && !P.Guard)
    {
        FX->Shield(P.Center());
        if (P.DodgeWindow<=0) { P.Parry=.19f; P.DodgeWindow=1.2f; }
    }
    P.DodgeWindow-=Dt;
    P.Guard=Guard;
    float Draw=(Lift?21:0)+(Slide?11:0)+(Guard?(P.Fit==2?13:18):0);
    const float Recharge=(Book->Mods&8)?32.f:24.f;
    P.Energy=FMath::Clamp(P.Energy+Dt*(Draw>0 ? -Draw : P.Evade>0 ? 0.f:Recharge),0.f,100.f);
    if (Kick && P.KneeLock<=0 && P.Energy>=15 && P.Pulse<.25f && P.Evade<.2f)
    {
        P.Knee=.8f;
        P.KneeLock=1.64f;
        P.Energy-=15;
        P.Guard=Guard=false;
    }
    MeleeBuffer=Punch ? .28f : FMath::Max(0.f,MeleeBuffer-Dt);
    if (MeleeBuffer>0 && P.Pile<=0 && P.Energy>=20 && P.Knee<.34f && P.Evade<.18f)
    {
        MeleeBuffer=0;
        P.Pulse=.68f;
        P.Pile=3;
        P.Energy-=20;
        P.Guard=Guard=false;
    }
    const float Was=P.Pulse, Leg=P.Knee;
    P.Pulse=FMath::Max(0.f,P.Pulse-Dt);
    P.Knee=FMath::Max(0.f,P.Knee-Dt);
    P.Evade=FMath::Max(0.f,P.Evade-Dt);
    const bool Ram=P.Pulse>.455f && P.Pulse<.61f;
    const bool Spring=P.Knee>.51f && P.Knee<.74f;
    const float Gear=P.Fit==1 ? 1.17f : P.Fit==2 ? .87f : P.Fit==3 ? (Slide?1.05f:.79f):1.f;
    FVector Wish=Direction*(Slide?4200.:Guard?860.:1700.)*Gear;
    if (P.Evade>0)
    {
        Slide=P.Evade<.39f && P.Evade>.155f;
        Wish=P.Juke*(Slide?6200.:P.Evade>=.39f?140.:330.);
    }
    if (Ram || Spring)
    {
        Slide=true;
        Wish=Facing.Vector()*(Ram?4100.:5350.);
    }
    P.MoveRig(Dt,Wish,Lift,Slide);
    if (P.Ground && (Slide || P.Brake>.1f)) FX->GroundRush(P.GetActorLocation()-FVector(0,0,427),P.Drift);
    FX->Engine(FMath::Min(1.,P.Drift.Size2D()/1600),P.Boost?1:0);
    if (Guard) FX->Guard(P.Center(),P.Fit==3?975.f:650.f);
    P.Gun-=Dt;
    P.Launch=FMath::Max(0.f,P.Launch-Dt);
    P.Pile=FMath::Max(0.f,P.Pile-Dt);
    P.Heat=FMath::Max(0.f,P.Heat-Dt*((!Fire||P.Jammed||Guard)?36.f:6.f)*((Book->Mods&2)?1.3f:1.f));
    if (P.Heat<=18) P.Jammed=false;
    if (P.Fit==3)
        Lance(P,Lock,Fire && !P.Jammed && !Guard && P.Gun<=0 && P.Pulse<=0 && P.Knee<.35f,Dt);
    else if (Fire && !P.Jammed && !Guard && P.Gun<=0 && P.Pulse<=0 && P.Knee<.35f)
    {
        Combat(&P,Lock,false);
        P.Gun=P.Fit==2 ? .205f:.108f;
        P.Heat=FMath::Min(100.f,P.Heat+(P.Fit==2 ? 10.f:6.2f));
        P.Jammed=P.Heat>=100;
    }
    if (Rockets && P.Launch<=0)
    {
        P.Launch=5;
        Volley=P.Fit==2?6:4;
        FireTime=0;
    }
    FireTime-=Dt;
    if (Volley && FireTime<=0)
    {
        Combat(&P,Acquire(Sight,Ray,.93),true);
        --Volley;
        FireTime=.13;
    }
    if (Was>.455f && P.Pulse<=.455f) Strike(P,true);
    if (Leg>.51f && P.Knee<=.51f) Strike(P,false);
}

void AAshfallMode::Lance(ADrifter& Rig,ADrifter* Target,bool Fire,float Dt)
{
    const bool Hostile=&Rig!=Pilot;
    Rig.Discharge=FMath::Max(0.f,Rig.Discharge-Dt);
    if (!Fire || Rig.Discharge>0 || Rig.Stun>0)
    {
        Rig.Capacitor=0;
        return;
    }
    const FVector Start=Rig.Muzzle();
    FVector End=Target ? Target->Center() : Sight+Ray*54500;
    FCollisionQueryParams Filter;
    Filter.AddIgnoredActor(&Rig);
    FHitResult Hit;
    if (!Target && GetWorld()->LineTraceSingleByChannel(Hit,Sight,End,ECC_Visibility,Filter))
        End=Hit.ImpactPoint;
    const FVector Axis=(End-Start).GetSafeNormal();
    Rig.Capacitor+=Dt/(Hostile?1.72f:.87f);
    if (Rig.Capacitor<1)
    {
        FX->BeamCharge(Start,End,Rig.Capacitor);
        return;
    }
    End=Start+Axis*55000.;
    const bool Contact=GetWorld()->SweepSingleByChannel(Hit,Start,End,FQuat::Identity,ECC_Visibility,
        FCollisionShape::MakeSphere(59.),Filter);
    auto* Victim=Contact?Cast<ADrifter>(Hit.GetActor()):nullptr;
    if (Contact) End=Hit.ImpactPoint;
    if (Victim && Victim->Guard) End=Victim->Center()-Axis*(Victim->Fit==3?975.:650.);
    FX->BeamFire(Start,End,Victim && Victim->Guard);
    Rig.Capacitor=0;
    Rig.Discharge=Hostile?4.1f:1.06f;
    Rig.Kick=1.64f;
    Rig.Shake=1.15f;
    Rig.Drift-=Axis.GetSafeNormal2D()*(Rig.Ground?780.:1560.);
    if (!Hostile)
    {
        Rig.Heat=FMath::Min(100.f,Rig.Heat+53);
        Rig.Jammed=Rig.Heat>=100;
        if (Contact) HitTank(Hit.GetActor(),110);
    }
    if (Victim && (Hostile ? Victim==Pilot || Haulers.Contains(Victim) || WorldLife.War.Friendly(Victim) : Band.Contains(Victim)))
    {
        if (!Victim->Guard && !(Victim->Ace && Victim->Site==8 && Remaining(8)>1))
        {
            Victim->Stun=Hostile?.24f:1.21f;
            Victim->Drift+=Axis.GetSafeNormal2D()*2100.;
        }
        Damage(Victim,Hostile?29.f:173.f*(1.f+.25f*Book->Tier),Start);
    }
}

void AAshfallMode::BeginEvade(ADrifter& Unit,FVector Direction)
{
    Unit.Juke=Direction.GetSafeNormal2D();
    Unit.Evade=.46f;
    Unit.EvadeSign=(Unit.Juke|Unit.GetActorRightVector())<0 ? -1.f:1.f;
    Unit.EvadeCool=Unit.Fit==1?.63f:.88f;
    Unit.Energy=FMath::Max(0.f,Unit.Energy-13);
    Unit.Shake=.34f;
    FX->Burst(Unit.Center(),Unit.Juke);
}

void AAshfallMode::Strike(ADrifter& Unit,bool Electric)
{
    const bool Friend=&Unit==Pilot;
    const FVector Forward=Unit.GetActorForwardVector();
    FVector End=Unit.Center()+Forward*(Electric ? 690.:553.)+Unit.GetActorRightVector()*(Electric ? -165.:113.);
    Unit.Shake=Electric?1.35f:.97f;
    Unit.Drift*=.21;
    bool Contact=false;
    auto Check=[&](ADrifter* Enemy)
    {
        if (Enemy->HP<=0 || FVector::Distance(Enemy->Center(),End)>(Electric ? 1550:1270) ||
            Blocked(Unit.Center(),Enemy->Center()) || ((Enemy->Center()-Unit.Center())|Forward)<0) return;
        Contact=true;
        if (!Friend)
        {
            if (Enemy->Guard && Enemy->Parry>0)
            {
                Unit.Stun=1.85f;
                Unit.Drift=-Forward*4100;
                Unit.Knee=0;
                Damage(&Unit,48,Enemy->Center());
                Enemy->Energy=FMath::Min(100.f,Enemy->Energy+20);
                FX->Shield(Enemy->Center(),1100);
                Notice(TEXT("Counter  /  guard broken"));
            }
            else Damage(Enemy,21,Unit.Center());
            return;
        }
        Enemy->Stun=Electric ? 2.15f:.97f;
        Enemy->Guard=false;
        Enemy->Knee=Enemy->Evade=0;
        Enemy->Drift=Forward*(Electric ? 3740.:1630.);
        if (!Electric) Enemy->Vertical=860;
        Damage(Enemy,Electric?(Unit.Chain>0 ? 159.f:98.f):54.f,Unit.Center());
    };
    if (Friend) {for (auto& Enemy:Band) Check(Enemy); BlastTank(End,99);}
    else Check(Pilot);
    FX->Crush(End,Forward,Electric);
    if (!Contact) return;
    HitStop=Electric ? .079f:.053f;
    if (!Electric && Friend) Unit.Chain=1.38f;
    else Unit.Chain=0;
}

void AAshfallMode::Combat(ADrifter* Rig, ADrifter* Target, bool Rocket)
{
    const bool Enemy=Rig!=Pilot;
    FVector Start=Rocket?Rig->Pod():Rig->Muzzle();
    if (!Rocket && Rig->Fit==2)
    {
        Rig->CannonSide=-Rig->CannonSide;
        Start=Rig->Bones["Torso"]->GetComponentTransform().TransformPosition({518.,Rig->CannonSide*259.,488.});
        Rig->Shake=.75f;
    }
    FVector Aim=Sight+Ray*54000;
    FHitResult Hit;
    FCollisionQueryParams Query;
    Query.AddIgnoredActor(Rig);
    if (Target)
    {
        Aim=Target->Center();
        if (Enemy) Aim+=Target->Drift*(FVector::Distance(Start,Aim)/32700.);
    }
    else if (GetWorld()->LineTraceSingleByChannel(Hit,Sight,Aim,ECC_Visibility,Query)) Aim=Hit.ImpactPoint;
    Rig->Kick=1;
    FVector Axis=(Aim-Start).GetSafeNormal();
    if (Rocket)
    {
        const FVector Right=Rig->GetActorRightVector();
        FVector Dir=(Axis+Right*((Volley%2?1:-1)*.49)+FVector(0,0,Target?.67:.015)).GetSafeNormal();
        if (!Target) Dir=Axis;
        Rounds.Add({Start,Dir*12800,Rig,Target,4.3f,true});
        FX->Missile(Start);
    }
    else if (Enemy)
    {
        Axis=FMath::VRandCone(Axis,Rig->Ace?.009:.021);
        Rounds.Add({Start,Axis*24400,Rig,Target,2.2f,false});
        FX->Trace(Start,Start+Axis*670,true);
    }
    else
    {
        const FVector Far=Start+Axis*55000;
        const bool Found=GetWorld()->SweepSingleByChannel(Hit,Start,Far,FQuat::Identity,ECC_Visibility,
                                                             FCollisionShape::MakeSphere(36),Query);
        FX->Trace(Start,Found ? Hit.ImpactPoint : Far,false);
        if (Found)
        {
            ADrifter* Victim=Cast<ADrifter>(Hit.GetActor());
            FX->Impact(Hit.ImpactPoint,Hit.ImpactNormal,Victim&&Victim->Guard);
            if (!Victim) HitTank(Hit.GetActor(),Rig->Fit==2?29:15);
            if (Victim && !WorldLife.War.Friendly(Victim)) Damage(Victim,(Rig->Fit==2 ? 31.f:12.f)*(1.f+.25f*Book->Tier),Start);
        }
    }
}

void AAshfallMode::Fly(float Dt)
{
    for (int32 I=Rounds.Num()-1;I>=0;--I)
    {
        FShell& S=Rounds[I];
        S.Life-=Dt;
        if (S.Missile && S.Target && S.Target->HP>0)
        {
            const FVector Aim=(S.Target->Center()-S.Pos).GetSafeNormal();
            S.Velocity=FMath::VInterpTo(S.Velocity.GetSafeNormal(),Aim,Dt,6.f).GetSafeNormal()*12800;
        }
        FVector End=S.Pos+S.Velocity*Dt;
        FHitResult Hit;
        FCollisionQueryParams Query;
        Query.AddIgnoredActor(S.Source);
        bool Found=GetWorld()->SweepSingleByChannel(Hit,S.Pos,End,FQuat::Identity,ECC_Visibility,
                      FCollisionShape::MakeSphere(S.Missile?108:65),Query);
        if (Found) End=Hit.ImpactPoint;
        if (S.Missile) FX->Trail(S.Pos,S.Velocity);
        else FX->Tracer(S.Pos,End,true);
        S.Pos=End;
        if (Found || S.Life<=0)
        {
            auto* Victim=Cast<ADrifter>(Hit.GetActor());
            if (S.Missile)
            {
                FX->Blast(End,.98f);
                if (S.Source==Pilot) BlastTank(End,52);
                auto Splash=[&](ADrifter* Unit)
                {
                    if (Unit==S.Source || Unit->HP<=0) return;
                    float D=FVector::Distance(Unit->Center(),End);
                    if (D<1250 && (Unit==Victim||!Blocked(End,Unit->Center())))
                        Damage(Unit,(Unit==Pilot ? 18.f:48.f)*FMath::Min(1.f,(1250.f-D)/750.f),End);
                };
                if (S.Source==Pilot) for (const auto& R:Band) Splash(R);
                else
                {
                    Splash(Pilot);
                    for (auto& H:Haulers) Splash(H);
                    for (auto& Ally:WorldLife.War.Allies) if (Ally.IsValid()) Splash(Ally.Get());
                }
            }
            else if (Found)
            {
                FX->Impact(End,Hit.ImpactNormal,Victim&&Victim->Guard);
                if (Victim && (Victim==Pilot || Haulers.Contains(Victim) || WorldLife.War.Friendly(Victim)))
                    Damage(Victim,4,S.Source->Center());
            }
            Rounds.RemoveAtSwap(I);
        }
    }
}

void AAshfallMode::Damage(ADrifter* Rig,float Power,FVector From)
{
    if (Rig->HP<=0) return;
    if (Rig->Site==8 && Rig->Ace && Remaining(8)>1)
    {
        FX->Shield(Rig->Center(),780);
        if (Toast<=0) Notice(TEXT("Shield link active  /  kill escorts"),false);
        return;
    }
    if (Rig->Guard)
    {
        Rig->Shake=FMath::Max(Rig->Shake,FMath::Clamp(Power*.065f,.22f,1.2f));
        FX->Impact(Rig->Center()+(From-Rig->Center()).GetSafeNormal()*570,(From-Rig->Center()).GetSafeNormal(),true);
        if (Rig==Pilot)
        {
            if (Rig->Parry>0)
            {
                Rig->Energy=FMath::Min(100.f,Rig->Energy+9.f);
                Rig->EvadeCool=0;
                Rig->Heat=FMath::Max(0.f,Rig->Heat-12.f);
                FX->Shield(Rig->Center(),760);
            }
            else Rig->Energy=FMath::Max(0.f,Rig->Energy-Power*.49f);
        }
        return;
    }
    Rig->ImpactDir=(Rig->Center()-From).GetSafeNormal2D();
    Rig->Shake=.82f;
    Rig->Hit=1;
    Rig->ImpactPower=FMath::Clamp(Power*.024f,.25f,1.f);
    if (Rig->Fit==2) Power*=.78f;
    if (Rig->Site==FSkirmish::Site) WorldLife.War.Hit(*this,*Rig,Power);
    Rig->HP=FMath::Max(0.f,Rig->HP-Power);
    Rig->Aggro=true;
    if (Rig!=Pilot && !WorldLife.War.Friendly(Rig)) FocusHit=.18f;
    if (Rig->HP>0) return;
    FX->Blast(Rig->Center(),1.9);
    if (Rig==Pilot) { Pilot->SetActorHiddenInGame(false); return; }
    if (Haulers.Contains(Rig) || WorldLife.War.Friendly(Rig)) {Rig->Wreck();return;}
    if (Rig==Lock) Lock=nullptr;
    if (Rig==Pinned) Pinned=nullptr;
    if (Rig->Site==FPoser::Site) WorldLife.Poser.Defeat(*this);
    if (Rig->Site!=FSkirmish::Site || FVector::Dist(Pilot->Center(),Rig->Center())<40000)
        Drop(Rig->GetActorLocation()+Rig->GetActorRightVector()*510,Rig->Site==6?Rig->Packed:-1);
    Rig->Wreck();
}

// Entering the melt hall ruptures the live feed. A staggered pressure front
// runs back down the gallery. The centre lane and an active shield are safe.
void AAshfallMode::Furnace(float Dt)
{
    const FVector Pos=Pilot->GetActorLocation();
    const bool InHall=Pos.X>46700 && Pos.X<83200 && FMath::Abs(Pos.Y+56000)<4000 && Pos.Z<3250;
    if (FVector::DistSquared(Pos,Jobs[1].At)<FMath::Square(42000.))
    {
        for (FVector Port:{FVector(49250,-52100,245),FVector(58250,-52100,190),FVector(58250,-59900,315),
                           FVector(67250,-52100,170),FVector(67250,-59900,290),FVector(76250,-59900,240),FVector(82500,-56000,245)})
            FX->WreckFire(Port,-1.f);
    }
    if (Rupture<0)
    {
        if (!InHall || Pos.X<55100 || Pos.X>79400) return;
        Rupture=0;
        Notice(TEXT("Feed rupture  /  keep to the centre"),false);
    }
    if (Rupture>6) return;
    Rupture+=Dt;
    while (Broken<22 && Rupture>1.f+.172f*Broken)
    {
        const double Side=Broken%2==0 ? -1. : 1.;
        const FVector At(79300-1370*Broken,-56000+Side*2470,320+127*(Broken%4));
        FX->Blast(At,2.4f+.38f*(Broken%3));
        if (Broken==2 || Broken==12)
            FX->FireFront({At.X,-56000,18},{-8500,0,0},3770.f);
        ++Broken;
        auto Shock=[&](ADrifter* Rig)
        {
            const double D=FVector::Distance(Rig->Center(),At);
            if (D<5200.) Rig->Shake=FMath::Max(Rig->Shake,float(.85*(1.-D/5200.)));
            if (D<1760. && !Blocked(At,Rig->Center())) Damage(Rig,26,At);
        };
        Shock(Pilot);
        for (auto& R:Band) if (R->HP>0) Shock(R);
    }
}

void AAshfallMode::Raiders(float Dt)
{
    for (const auto& Ptr:Band)
    {
        ADrifter& R=*Ptr;
        if (R.HP<=0)
        {
            R.Pose(Dt);
            FX->WreckFire(R.GetActorLocation()-FVector(0,0,228),R.Collapse);
            continue;
        }
        ADrifter* Prey=Pilot;
        if (R.Site==FSkirmish::Site) Prey=WorldLife.War.Prey(*this,R);
        if (R.Site==10 && R.Fit!=1)
        {
            double Best=FVector::Dist(R.Center(),Pilot->Center())*(R.Hit>.05f ? .45:1.5);
            for (auto& H:Haulers) if (H->HP>0)
            {
                const double Range=FVector::Dist(R.Center(),H->Center());
                if (Range<Best) {Prey=H;Best=Range;}
            }
        }
        const FVector P=R.GetActorLocation(),To=Prey->Center()-R.Center();
        const double D=To.Size();
        if (D>51000) {R.Aggro=false; continue;}
        const FVector Forward=To.GetSafeNormal2D();
        const FVector Side(-Forward.Y,Forward.X,0);
        bool Visible=D<37000 && !Blocked(R.Center(),Prey->Center());
        if (Visible && D<(R.Ace?24500:18800)) R.Aggro=true;
        R.Stun-=Dt;
        R.EvadeCool-=Dt;
        R.KneeLock-=Dt;
        if (R.Stun>0 || !R.Aggro) R.Evade=R.Knee=0;
        const double T=Clock+R.Serial*2.23;
        if (R.Stun>0 || !R.Aggro)
        {
            R.Capacitor=0;
            R.Guard=false;
            const FVector Patrol=R.Anchor+FVector(FMath::Sin(T*.26)*1800,FMath::Cos(T*.26)*1350,0);
            FVector Travel=(Patrol-P).GetSafeNormal2D();
            if (R.Stun<=0)
            {
                R.Look=Travel.Rotation();
                R.SetActorRotation(FMath::RInterpTo(R.GetActorRotation(),R.Look,Dt,2));
            }
            R.MoveRig(Dt,Travel*(R.Stun>0?0.:345.),false,false);
            continue;
        }
        R.Look=To.Rotation();
        R.SetActorRotation(FMath::RInterpTo(R.GetActorRotation(),FRotator(0,R.Look.Yaw,0),Dt,4));
        const float Period=FMath::Fmod(T,8.);
        const bool Evasive=Period<1.08 && D<12000;
        const bool Jump=(!Visible && Period<1.1) || (R.Ace&&Period>6.4);
        FVector Desired=Forward*(D>9200?1.:D<4400?-.83:0.) + Side*FMath::Cos(T*.76)*.88;
        if (!Visible) Desired=Forward+Side*.42;
        // Poser defends his checkpoint and won't chase a pilot across the basin.
        const bool RoadGuard=R.Site==FPoser::Site;
        if (RoadGuard)
        {
            const FVector Home=R.Anchor-P;
            Desired=FMath::Lerp(Desired,Home.GetSafeNormal2D(),FMath::Clamp((Home.Size2D()-4000.)/1500.,0.,1.));
        }
        const bool Brawler=R.Fit==1;
        if (Brawler && Visible && D<15500 && R.KneeLock<=0) Desired=Forward;
        if (Visible && Brawler && R.KneeLock<=0 && R.Ground && D<2240 && R.Evade<=0)
        {
            R.Knee=.8f;
            R.KneeLock=3.3f;
            R.Guard=false;
        }
        if (Visible && R.Knee<=0 && R.Evade<=0 && R.EvadeCool<=0 && R.Hit>.66f && D>3900 && R.Fit==1)
        {
            BeginEvade(R,Side*(FMath::Cos(T)>.0 ? 1.:-1.));
            R.EvadeCool=3.9f;
        }
        R.Evade=FMath::Max(0.f,R.Evade-Dt);
        const float Leg=R.Knee;
        R.Knee=FMath::Max(0.f,R.Knee-Dt);
        const bool Spring=R.Knee>.51f && R.Knee<.74f;
        const bool Slip=R.Evade>.155f && R.Evade<.39f;
        const bool Charge=Brawler && Visible && D<15500 && R.KneeLock<=0 && D>2700;
        FVector Wish=Desired.GetClampedToMaxSize(1.)*(Charge ? 3600.: Evasive?2610.:950.);
        if (Slip) Wish=R.Juke*6070.;
        if (Spring) Wish=Forward*4530.;
        R.MoveRig(Dt,Wish,Jump && Leg<=0,Slip||Spring||Charge||Evasive);
        if (Leg>.51f && R.Knee<=.51f) Strike(R,false);
        if (R.Knee>.3f || Slip) continue;
        if (R.Ground && (Evasive || R.Brake>.1f)) FX->GroundRush(R.GetActorLocation()-FVector(0,0,427),R.Drift);
        const bool Shield=!RoadGuard && Period>4.4 && Period<(R.Ace?6.3:5.28) && R.HP<R.MaxHP;
        if (Shield && !R.Guard) FX->Shield(R.Center());
        R.Guard=Shield;
        if (R.Fit==3) Lance(R,Prey,Visible && D<27500 && !Shield,Dt);
        if (Shield) {FX->Guard(R.Center(),R.Fit==3 ? 975.f:650.f);continue;}
        if (!Visible || D>25500) continue;
        R.Launch-=Dt;
        R.Think-=Dt;
        if (!RoadGuard && R.Launch<=0)
        {
            Combat(&R,Prey,true);
            R.Launch=R.Ace?3.5f:7.4f;
        }
        if (R.Fit!=3 && R.Think<=0)
        {
            Combat(&R,Prey,false);
            R.Think=.17;
            if (++R.Burst>=3)
            {
                R.Burst=0;
                R.Think=R.Ace?1.28:2.42;
            }
        }
    }
}
