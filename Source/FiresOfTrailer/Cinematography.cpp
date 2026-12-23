#include "Ashfall.h"
#include "Convoy.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Barrage.h"
#include "Camera/CameraTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

void AAshfallMode::Camera(FMinimalViewInfo& View)
{
    ADrifter& P=*Pilot;
    const FVector At=P.GetActorLocation();
    const float T=Automated?DemoTime:Elapsed;
    View.FOV=P.Lens;
    View.bConstrainAspectRatio=false;
    View.PostProcessBlendWeight=1;
    auto& Grade=View.PostProcessSettings;
    Grade.bOverride_AutoExposureMethod=true;
    Grade.AutoExposureMethod=AEM_Manual;
    Grade.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Grade.AutoExposureApplyPhysicalCameraExposure=false;
    Grade.bOverride_AutoExposureBias=true;
    Grade.AutoExposureBias=0;
    Grade.bOverride_VignetteIntensity=true;
    Grade.VignetteIntensity=.48f;
    Grade.bOverride_BloomIntensity=true;
    Grade.BloomIntensity=.65f;
    Grade.bOverride_MotionBlurAmount=true;
    Grade.MotionBlurAmount=Automated?.28f:.23f;
    Grade.bOverride_AmbientOcclusionIntensity=true;
    Grade.AmbientOcclusionIntensity=1.35f;
    Grade.bOverride_AmbientOcclusionRadius=true;
    Grade.AmbientOcclusionRadius=235;
    Grade.bOverride_ColorContrast=true;
    Grade.ColorContrast=FVector4(1,1,1,1.075);
    Grade.bOverride_ColorGain=true;
    const double Hall=FMath::SmoothStep(45200.,48700.,At.X)*(1.-FMath::SmoothStep(81000.,84400.,At.X))*
        (1.-FMath::SmoothStep(3500.,7300.,FMath::Abs(At.Y+56000.)))*(1.-FMath::SmoothStep(3100.,6100.,At.Z));
    Grade.ColorGain=FVector4(.98+.13*Hall,.99,1.015-.097*Hall,1.);
    Grade.AutoExposureBias=-.42f-.6f*Hall;
    Grade.bOverride_ColorSaturation=true;
    Grade.ColorSaturation=FVector4(1.,1.,1.,.81-.16*Hall);
    Grade.bOverride_SceneFringeIntensity=true;
    Grade.SceneFringeIntensity=.51f+P.Hit*1.12f;
    Grade.BloomIntensity=.76f+P.Hit*.45f;
    Grade.bOverride_BloomThreshold=true;
    Grade.BloomThreshold=.85;
    Grade.ColorContrast=FVector4(1,1,1,1.085+.035*Hall);
    const double Flash=FMath::Exp(-FMath::Square((P.Pulse-.446f)*23.f));
    Grade.AutoExposureBias+=Flash*3.8;
    Grade.BloomIntensity+=Flash*2.6;
    auto Shot=[&](FVector Eye,FVector Focus,float FOV)
    {
        View.Location=Eye;
        View.Rotation=(Focus-Eye).Rotation();
        View.FOV=FOV;
    };
    auto Portrait=[&](double Angle,double Range,double Height,float Offset,float Lens)
    {
        const FVector Orbit=FRotator(0,Angle,0).Vector();
        const FVector Right(-Orbit.Y,Orbit.X,0);
        Shot(At-Orbit*Range+FVector(0,0,Height),At+FVector(0,0,67)+Right*Offset,Lens);
    };
if (State==EPhase::Memory)
    {
        Grade.ColorGain=FVector4(1.,1.,1.,1.);
        Grade.ColorSaturation.W=1.;
        Grade.BloomIntensity=.53;
        if (T<15 || T>=21.25)
        {
            View.Location={0,0,355000};
            View.Rotation=FRotator::ZeroRotator;
            View.FOV=T<15 ? 55.8f-T*.19f : 50.1f+(T-21.25f)*.29f;
            Grade.AutoExposureBias=-.56+4.9*FMath::Exp(-FMath::Square((T-21.18f)*1.38f))-
                8.*FMath::SmoothStep(38.5f,40.f,T);
        }
        else
        {
            // The pulse comes down the occupied freight line from the north.
            const double U=T-15.;
            Shot({-6560.+U*214.,-2310.+U*115.,1070.+U*71.},{18500,4700,2770.+U*327.},57);
            Grade.ColorGain=FVector4(2.34,.82,.38,1.);
            Grade.AutoExposureBias=-.97+.17*U+6.*FMath::SmoothStep(19.3f,21.15f,T);
            Grade.BloomIntensity=.92;
        }
        return;
    }
    if (State==EPhase::Departure)
    {
        const FVector Lead=Convoy->Lead();
        const FQuat Basis=Convoy->GetActorQuat();
        const float U=FMath::SmoothStep(0.f,15.f,T);
        Shot(Lead+Basis.RotateVector({5200.-11300*U,4210.-1250*U,-2360.+970*U}),
             Lead+Basis.RotateVector({-650.+U*970,0,-310}),66);
        View.Rotation.Roll=13.-U*21;
        Grade.AutoExposureBias=.47;
        return;
    }
    if (State==EPhase::Title)
    {
        Portrait(-26.+7.*FMath::Sin(Clock*.23),1820.+60.*FMath::Sin(Clock*.26),-145,490,66);
        return;
    }
    if (State==EPhase::Lost)
    {
        Portrait(40.+T*6,2400+T*65,800,0,61);
        Grade.ColorGain=FVector4(1,.32,.21,.65);
        return;
    }

    if (Automated && Clean)
    {
        const float Heading=P.GetActorRotation().Yaw;
        auto Track=[&](FVector Eye,FVector Target,float FOV,float Dutch)
        {
            const FQuat Body=FRotator(0,Heading,0).Quaternion();
            Shot(At+Body.RotateVector(Eye),At+Body.RotateVector(Target),FOV);
            View.Rotation.Roll=Dutch;
        };
if (T<44.5)
        {
            const double A=T-40.;
            Shot({145300+A*1170.,10900+A*390.,4970.-A*120.},{219000,12900,16100-A*280.},81);
            Grade.AutoExposureBias=-.87-7.*(1.-FMath::SmoothStep(40.f,40.58f,T));
        }
        else if (T<47)
        {
            Shot({176700+(T-44.5)*605.,18100,3300},{176700,34100,4900-(T-44.5)*801.},81);
            Grade.AutoExposureBias=-.89;
        }
        else if (T<49.1)
            Track({586.-(T-47)*657.,-980,-325.},{55,0,-279},41,-3);
        else if (T<51.8)
            Track({1370.-(T-49.1)*461.,-1490,-194.},{180,0,90},55,-3);
        else if (T<55.33)
            Track({-2280,-1960+(T-51.8)*174.,-282},{-94,583,157},52,2);
        else if (T<56.9)
            Track({-3200+(T-55.33)*1220.,-680,-254},{1150,0,280},63,-4);
        else if (T<58.2)
            Track({1700-(T-56.9)*2450.,-1250,FMath::Max(160.-At.Z,-1040.)},{130,0,-56},67,13);
        else if (T<59.33)
            Track({1030,705,-116},{-63,0,123},43,-8);
        else if (T<61.4)
            Track({-2440+(T-59.33)*226.,-1250,-271},{95,-360,140},55,2);
        else if (T<63.67)
            Track({2070-(T-61.4)*162.,-1110,-60+(T-61.4)*116.},{230,0,130},67,6);
        else if (T<65)
            Track({1080,710+(T-63.67)*275.,127},{155,190,157},41,-12);
        else if (T<67.1)
            Track({-1820,-1410-(T-65)*540.,-334},{424,125,131},61,9);
        else if (T<69.4)
            Track({-1010,739,201},{965,47,181},58,-6);
        else if (T<72.33)
            Track({1515,-1230,-185},{163,0,118},52,5);
        else if (T<74.33)
            Track({-1340,-850-(T-72.33)*410.,-177},{230,0,126},55,-4);
        else if (T<76.5)
            Track({2420-(T-74.33)*388.,326,610},{0,0,135},56,0);
        else if (T<78.33)
            Track({1140-(T-76.5)*266.,110,340},{48,0,268},45,1);
        else if (T<81.3)
        {
            const FVector Air=Convoy->Lead();
            const float U=(T-78.33f)/2.97f;
            Shot(Air+FVector(5030-U*2380.,2740-U*1560.,-1920+U*670.),Air+FVector(-580+U*452.,0,20),65);
            View.Rotation.Roll=14+7*U;
            Grade.AutoExposureBias=.3;
        }
        else if (T<84.5)
            Track({-1940,520,246},{300,490,175},67,-7);
        else if (T<87)
            Track({1230,451+(T-84.5)*395.,-181},{106,30,207},48,5);
        else if (T<89.5)
        {
            const double U=T-87;
            Shot({126200+U*917.,11660,138},{123700+U*1160.,12000,638},65);
            Grade.AutoExposureBias=-1.11;
        }
        else if (T<90.74)
            Track({-960,-730,-285},{480,320,122},64,-8);
        else if (T<93)
        {
            const float U=T-90.74;
            Track({455+U*303.,-2130+U*220.,-257+181.*U},{681,0,87},61,8-U*8);
        }
        else if (T<95)
            Track({-710,584,202},{800,170,107},62,-7);
        else if (T<97.2)
            Track({348+(T-95)*228.,-1440,-216},{494,0,174},61,6);
        else if (T<99)
            Track({1320+(T-97.2)*541.,-780,-175},{454,0,119},54,-5);
        else
        {
            const auto& Head=P.Bones["Head"]->GetComponentTransform();
            const double U=FMath::SmoothStep(99.f,102.6f,T);
            const double Wake=FMath::SmoothStep(103.68f,104.65f,T);
            const FVector Focus=Head.TransformPosition({116.9,-9.,8.});
            Shot(Head.TransformPosition({270.-U*77.+Wake*300.,-139.+U*76.+Wake*183.,56.-U*41.+Wake*74.}),
                 Focus,43-U*13+Wake*5);
            View.Rotation.Roll=-17+U*9-Wake*12;
            Grade.BloomIntensity=.27+.36*FMath::Exp(-FMath::Square((T-102.36f)*6.f));
            Grade.AutoExposureBias=-.84-.63*U+.74*Wake;
        }
        const float Shake=FMath::Min(1.1f,P.Shake);
        View.Rotation.Roll+=.31*FMath::Sin(Clock*3.8)+Shake*FMath::Sin(Clock*66)*1.68;
        View.Rotation.Pitch+=.14*FMath::Cos(Clock*5.3)+Shake*FMath::Cos(Clock*52)*1.08;
        View.Location+=FVector(0,Shake*FMath::Sin(Clock*74)*37,Shake*FMath::Cos(Clock*54)*26.);
        View.Location.Z=FMath::Max(View.Location.Z,92.);
        return;
    }
    View.Rotation=P.Look;
    const FVector Axis=P.Look.Vector();
    const FVector Right=FRotator(0,P.Look.Yaw,0).RotateVector(FVector::RightVector);
    const FVector Anchor=At+FVector(0,0,477);
    if (P.Cockpit)
    {
        View.Location=P.Center()+FVector(0,0,96)+Axis*110;
        View.FOV=91;
    }
    else
    {
        const FVector Wish=Anchor-Axis*2560.+Right*536.;
        FHitResult Wall;
        if (GetWorld()->SweepSingleByObjectType(Wall,Anchor,Wish,FQuat::Identity,
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(65)))
            View.Location=Wall.Location+Wall.Normal*5;
        else View.Location=Wish;
    }
    const float Cut=FMath::Sin(PI*P.Evade/.46f);
    View.FOV+=Cut*8-P.Parry*15;
    View.Rotation.Roll=P.Roll*-.24+P.Shake*FMath::Sin(Clock*65)*.9+Cut*P.EvadeSign*3.7;
    View.Rotation.Pitch+=P.Kick*.43+P.Shake*FMath::Cos(Clock*44)*.76;
    Grade.ColorGain+=FVector4(P.Hit*.55,-P.Hit*.17,-P.Hit*.21,0.);
}

void AAshfallMode::SetOrbit(bool Show)
{
    if (Orbit->IsHidden()!=Show) return;
    Orbit->SetActorHiddenInGame(!Show);
    for (TActorIterator<AExponentialHeightFog> Fog(GetWorld()); Fog; ++Fog)
        Fog->GetComponent()->SetVisibility(!Show);
}

void AAshfallMode::Memory(float Dt)
{
    const float T=Automated?DemoTime:Elapsed;
    const bool Dome=T<15 || T>=21.25;
    SetOrbit(Dome);
    if (Dome) Corona->SetScalarParameterValue(TEXT("Front"),T);
    if (T>=15 && T<21.25)
    {
        // Each pressure wave has its own advancing fire line and a wake of debris.
        FireTime-=Dt;
        if (FireTime<=0)
        {
            const double X=25000-(T-15)*4760.;
            FX->FireFront({X,1600,26},{-6720,0,0},10600);
            FX->Blast({X,1900+FMath::Sin(Clock*11)*3770.,1520+FMath::Sin(T*9.)*990},T>18?5.8f:4.35f);
            FireTime=.48;
        }
    }
}

void AAshfallMode::Demo(float Dt)
{
    const float T=DemoTime;
    auto At=[this](int Frame30){return Cue()==Frame30+1;};
    for (int Cut:{450,638,1200,1335,1410,1473,1554,1660,1707,1746,1780,1842,1911,1950,2013,2082,2170,
                  2230,2295,2350,2439,2535,2610,2685,2723,2790,2850,2916,2970})
        if (At(Cut) && PC->PlayerCameraManager)
            PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    if (T<40)
    {
        State=EPhase::Memory;
        if (At(0)) FX->Prelude();
        Memory(Dt);
        return;
    }
    State=EPhase::Pilot;
    Clean=T<69.4 || T>=72.33;
    auto Mark=[&](FVector Origin,double Yaw,int32 Job,int Style)
    {
        ResetRig();
        if (Pilot->Fit!=Style) Pilot->BuildKit(Style);
        Active=Job>=0 && (Book->SignedOff&(1<<Job)) ? -1 : Job;
        Pilot->Look=FRotator(0,Yaw,0);
        Pilot->SetActorLocationAndRotation(Origin,Pilot->Look);
        Pilot->Pose(Dt);
        Toast=0;
    };
    if (At(1200)) { SetOrbit(false); Mark({144000,16600,470},0,5,0); }
    if (At(1245)) SplitBridge();
    if (At(1410)) { Book->Parts=7; Mark({-650,327,466},6.5,0,0); }
    if (At(1660))
    {
        Book->Parts=0;
        Mark({49200,-56000,466},0,1,1);
        for (auto& R:Band) if (R->Site==1)
        {
            R->Think=5.3f;
            R->Launch=4.6f+.38f*(R->Serial%2);
        }
    }
    if (At(1780)) Mark({58700,-56000,466},0,1,3);
    if (At(1782)) FX->FireFront({67700,-56000,18},{-9220,0,0},3670.f);
    if (At(1848) || At(1865))
    {
        const FVector Point=Pilot->Center()+Pilot->GetActorForwardVector()*952.;
        FX->Blast(Point,1.15f);
        FX->Impact(Point,Pilot->GetActorForwardVector(),true);
    }
    if (At(2230)) Mark({51200,-56000,995},180,1,2);
    if (At(2439)) Mark({12600,850,466},9,0,2);
    if (At(2610))
    {
        Mark({121780,10680,466},5.53,9,0);
        BeginCrossing();
        FX->FireFront({117400,11400,25},{3950,385,0},6010.f);
    }
    if (At(2685))
    {
        EndCrossing();
        Mark({60460,-56000,466},0,3,0);
        for (auto& R:Band) if (R->Site==3 && R->Ace)
        {
            R->Anchor={67100,-56000,466};
            R->SetActorLocationAndRotation(R->Anchor,FRotator(0,180,0));
            R->PlantL=R->PlantR=R->Drift=FVector::ZeroVector;
            R->Think=1.25;
            R->Launch=2.5;
        }
    }
    if (At(2970))
    {
        Mark({1100,300,466},6,-1,0);
        auto* Key=NewObject<UPointLightComponent>(Pilot);
        Key->SetupAttachment(Pilot->Bones["Head"]);
        Key->SetMobility(EComponentMobility::Movable);
        Key->SetRelativeLocation({212,-85,100});
        Key->SetLightColor(FLinearColor(.86,.90,1.));
        Key->SetCastShadows(false);
        Key->SetVolumetricScatteringIntensity(0);
        Key->SetSourceRadius(46);
        Key->SetAttenuationRadius(431);
        Key->SetIntensityUnits(ELightUnits::Candelas);
        Key->SetIntensity(62);
        Key->RegisterComponent();
    }
    if (At(3070)) FX->Hammer(Pilot->Center());
    if ((T>=60.7 && T<74.33) || (T>=82 && T<87) || (T>=89.5 && T<99))
    {
        ADrifter* Victim=nullptr;
        double Distance=1.e9;
        for (auto& R:Band)
        {
            if (R->Site!=Active || R->HP<=0 || (Active==3 && !R->Ace)) continue;
            const double D=FVector::Distance(R->Center(),Pilot->Center());
            if (D<Distance) { Victim=R; Distance=D; }
        }
        if (Victim)
        {
            const FVector Dir=Victim->Center()-Pilot->Center();
            FRotator Aim=Dir.Rotation();
            if (!Clean)
            {
                Aim.Pitch=FMath::RadiansToDegrees(FMath::Atan2(Dir.Z-357.,Dir.Size2D()));
                Aim.Yaw-=FMath::RadiansToDegrees(FMath::Atan2(536.,Dir.Size2D()));
            }
            Pilot->Look=FMath::RInterpTo(Pilot->Look,Aim,Dt,8.f);
        }
        if (Frame%FilmRate==0)
            UE_LOG(LogTemp,Display,TEXT("Demo %.2f %s | %.1f HP | %d hostiles | target %.0f cm %.1f HP | energy %.0f"),
                T,*Pilot->GetActorLocation().ToString(),Pilot->HP,Remaining(Active),Distance,Victim?Victim->HP:0,Pilot->Energy);
    }
}
