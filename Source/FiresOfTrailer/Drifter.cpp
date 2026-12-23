#include "Ashfall.h"
#include "Barrage.h"
#include "Foundry.h"
#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

namespace
{
float Envelope(float T,float A,float B,float C,float D)
{
    return FMath::SmoothStep(A,B,T)*(1.f-FMath::SmoothStep(C,D,T));
}

// Sweep the complete capsule. A failed step is rolled back to its last safe
// position, even when the upwards sweep hit a low beam in a gantry.
bool StepRail(ADrifter& Rig, const FVector& Delta)
{
    const FVector Start=Rig.GetActorLocation();
    FHitResult Roof, Edge, Floor;
    Rig.AddActorWorldOffset({0,0,132},true,&Roof);
    if (!Roof.bBlockingHit)
    {
        Rig.AddActorWorldOffset(Delta,true,&Edge);
        if (!Edge.bBlockingHit)
        {
            Rig.AddActorWorldOffset({0,0,-138},true,&Floor);
            if (Floor.bBlockingHit && !Floor.bStartPenetrating && Floor.ImpactNormal.Z>.67 &&
                Rig.GetActorLocation().Z>=Start.Z-5.)
                return true;
        }
    }
    Rig.SetActorLocation(Start);
    return false;
}

void TravelHull(ADrifter& Rig, float Dt)
{
    const int Count=FMath::Clamp(FMath::CeilToInt(Rig.Drift.Size2D()*Dt/105.),1,5);
    for (int I=0; I<Count; ++I)
    {
        const FVector Delta=Rig.Drift*(Dt/Count);
        if (Delta.IsNearlyZero()) return;
        FHitResult Wall;
        Rig.AddActorWorldOffset(Delta,true,&Wall);
        if (!Wall.bBlockingHit) continue;
        const FVector Left=Delta*(1.-Wall.Time);
        if (Rig.Ground && !Wall.bStartPenetrating && Wall.ImpactNormal.Z<.67 &&
            !Cast<APawn>(Wall.GetActor()) && StepRail(Rig,Left)) continue;

        FVector N=Wall.Normal.GetSafeNormal2D();
        if (Wall.Normal.Z>.67) N=Wall.Normal;
        const float Force=-(Rig.Drift|N);
        if (Force>2180 && Rig.Motion.CollisionDelay<=0)
        {
            Rig.Shake=FMath::Max(Rig.Shake,Force/5400.f);
            Rig.Brake=1;
            Rig.Motion.CollisionDelay=.32f;
            Rig.Field->FX->Impact(Wall.ImpactPoint,Wall.Normal);
        }
        const FVector Slide=FVector::VectorPlaneProject(Left,N);
        FHitResult Corner;
        Rig.AddActorWorldOffset(Slide,true,&Corner);
        if (Wall.Normal.Z<.67 && Force>0) Rig.Drift+=N*Force;
        if (Corner.bBlockingHit && Corner.Normal.Z<.67)
            Rig.Drift=FVector::VectorPlaneProject(Rig.Drift,Corner.Normal.GetSafeNormal2D());
    }
}

// Time the release of each foot separately. A turn in place advances the
// outside foot even when the capsule itself has no horizontal displacement.
void ScheduleFootfalls(ADrifter& Rig, float Dt, float Speed, float Interval, float Airborne,
                       const FVector& NeutralL, const FVector& NeutralR)
{
    auto& M=Rig.Motion;
    const FVector Rest[2]={NeutralL,NeutralR};
    const float Yaw=Rig.GetActorRotation().Yaw;
    const bool Moving=Speed>72;
    const bool Suspended=Airborne>.38f || Rig.Evade>.04f || Rig.Knee>.12f ||
        Rig.Pulse>.18f || Rig.Stun>.25f || !Rig.Ground;
    float Distance[2]={};
    for (int I=0;I<2;++I)
    {
        auto& F=M.Feet[I];
        const FVector Wanted=Rig.GetActorTransform().TransformPosition(Rest[I]);
        if (!M.Initialized || Suspended || FVector::DistSquared(F.Plant,Wanted)>FMath::Square(1450.))
        {
            F={};
            F.Plant=Wanted;
            F.Yaw=Yaw;
            F.Planted=true;
        }
        const float Turn=FMath::Abs(FMath::FindDeltaAngleDegrees(F.Yaw,Yaw));
        Distance[I]=FMath::Max(float(FVector::Dist2D(F.Plant,Wanted)),Turn*2.1f);
    }
    M.Initialized=true;
    if (Suspended)
    {
        M.StepTimer=0;
        return;
    }
    M.StepTimer=FMath::Min(M.StepTimer-Dt,Interval);
    if (M.StepTimer>0) return;
    int I=M.Next;
    if (I<0 || (!Moving && M.Feet[0].Planted && M.Feet[1].Planted))
        I=Distance[0]>Distance[1] ? 0 : 1;
    if (!Moving && Distance[I]<57) return;
    if (!M.Feet[I].Planted || (!M.Feet[1-I].Planted && Speed<830)) return;
    auto& F=M.Feet[I];
    F.Takeoff=F.Plant;
    F.TakeoffYaw=F.Yaw;
    F.Swing=0;
    F.Planted=false;
    F.Duration=Moving ? Interval*(.86f+Rig.Wind*.43f) : .214f;
    M.StepTimer=Moving ? Interval : .215f;
    M.Next=1-I;
    Rig.Walk=I==0 ? .5f : 0.f;
}

// Predict where the pelvis will be midway through support. Once the heel
// strikes, the world transform stays fixed until that foot's next release.
FVector PlaceFoot(ADrifter& Rig,int Side,FVector Rest,float Dt,float Interval,
                  float& Yaw,float& Toe,bool& Contact)
{
    auto& F=Rig.Motion.Feet[Side<0?0:1];
    F.Age+=Dt;
    Contact=false;
    Toe=0;
    if (!F.Planted)
    {
        F.Swing+=Dt;
        const float T=FMath::Clamp(F.Swing/F.Duration,0.f,1.f);
        const float Ease=FMath::SmoothStep(0.f,1.f,T);
        const float Left=FMath::Max(0.f,F.Duration-F.Swing);
        const float Support=FMath::Clamp(2*Interval-F.Duration,.14f,.66f);
        const FVector Velocity=Rig.GetActorQuat().UnrotateVector(Rig.Motion.Momentum);
        FVector Lead=Velocity*(.5f*Support);
        Lead=Lead.GetClampedToMaxSize(182.);
        Lead.Y=FMath::Clamp(Lead.Y,-91.,91.);
        const FVector Goal=Rig.GetActorTransform().TransformPosition(Rest+Lead+Velocity*Left);
        F.Plant=FMath::Lerp(F.Takeoff,Goal,double(Ease));
        F.Yaw=F.TakeoffYaw+FMath::FindDeltaAngleDegrees(F.TakeoffYaw,
            float(Rig.GetActorRotation().Yaw)+Rig.Pivot*11.f)*Ease;
        const float Arc=FMath::Sin(UE_PI*T);
        const float StrideHeight=FMath::Lerp(83.f,163.f,Rig.Wind);
        F.Plant.Z+=Arc*(StrideHeight+18*(1-T));
        F.Plant+=Rig.GetActorRightVector()*(Side*Arc*(24.+Rig.Wind*25.));
        Toe=Arc*((T-.58f)*86.f-Rig.Wind*10.f);
        if (T>=1)
        {
            F.Planted=true;
            F.Age=0;
            Contact=true;
        }
    }
    Yaw=FMath::Clamp(float(FMath::FindDeltaAngleDegrees(Rig.GetActorRotation().Yaw,double(F.Yaw))),-51.f,51.f);
    FVector Local=Rig.GetActorTransform().InverseTransformPosition(F.Plant);
    // Keep heels apart during abrupt reversals and crossed sidesteps.
    Local.Y=Side*FMath::Clamp(Local.Y*Side,86.,297.);
    return Local;
}

// Kestrel's rods slide through a wider barrel. Both ends stay on their
// respective hardpoints throughout the knee's full range of motion.
void FitRam(UStaticMeshComponent* Shaft, FVector A, FVector B, double Radius)
{
    const FVector Axis = B-A;
    Shaft->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),
        (A+B)*.5,FVector(Radius/50.,Radius/50.,Axis.Size()/100.)));
}

void Lamp(UStaticMeshComponent* Mesh, FName Slot, float Gain)
{
    const int32 Index=Mesh->GetMaterialIndex(Slot);
    if (Index!=INDEX_NONE)
        if (auto* Paint=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Index)))
            Paint->SetScalarParameterValue(TEXT("Glow"),Gain);
}

void CollapseRig(ADrifter& Rig, float Dt)
{
    const float T=Rig.Collapse;
    Rig.Collapse+=Dt;
    if (T>4.5f) return;
    const bool Pilot=&Rig==Rig.Field->Pilot.Get();
    auto* Burst=Rig.Field->FX.Get();
    const double Side=Rig.Serial%2 ? 1. : -1.;
    const float Buckle=FMath::SmoothStep(.07f,.48f,T);
    const float Fall=FMath::SmoothStep(.25f,.88f,T);
    const float Bounce=FMath::Sin(FMath::Clamp((T-.88f)*13.f,0.f,PI));
    const FRotator Target(-15.*Buckle-55.*Fall+7.*Bounce,24.*Side*Fall,32.*Side*Fall);
    auto Fold=[&](FName Name,FRotator Final)
    {
        auto* Part=Rig.Bones[Name].Get();
        Part->SetRelativeRotation(FMath::RInterpTo(Part->GetRelativeRotation(), Final, Dt, 12.f));
    };
    Fold("Hip",Target);
    Fold("Torso",{16.-45.*Fall,-40.*Side*Fall,9.*Side});
    Fold("ThighL",{37.+29.*Buckle,23.,23.});
    Fold("ThighR",{24.+73.*Buckle,-37.,-41.});
    Fold("ShinL",{-54.-35.*Buckle,0.,-18.});
    Fold("ShinR",{-20.-38.*Buckle,0.,15.});
    Fold("ArmL",{-55.+31.*Fall,-68.,43.});
    Fold("ArmR",{12.-42.*Fall,-12.,-45.});
    Rig.Bones["Hip"]->SetRelativeLocation({-25.+121.*Fall,106.*Side*Fall,
        -183.*Buckle-84.*Fall+39.*Bounce});
    if (Pilot) return;

    // The chassis and the two sheared pieces have independent trajectories.
    FVector Location=Rig.GetActorLocation();
    if (Location.Z>Rig.Anchor.Z)
    {
        Rig.Vertical-=3600.f*Dt;
        Location.Z=FMath::Max(Rig.Anchor.Z,Location.Z+Rig.Vertical*Dt);
        Rig.SetActorLocation(Location);
        if (Location.Z<=Rig.Anchor.Z)
            Burst->Step(Location-FVector(0,0,421));
    }
    if (T<.34f && Rig.Collapse>=.34f)
        Burst->Blast(Rig.Bones["Torso"]->GetComponentLocation(),1.08f);
    if (T<.88f && Rig.Collapse>=.88f && Location.Z<=Rig.Anchor.Z+40)
        Burst->Step(Rig.Bones["Torso"]->GetComponentLocation());
    for (int32 I=0; I<2; ++I)
    {
        auto* Piece=Rig.Bones[I ? "ForeR":"Head"].Get();
        FVector& V=Rig.Fragments[I];
        if (V.IsNearlyZero()) continue;
        const FVector At=Piece->GetComponentLocation();
        const FQuat Rotation=FQuat(FVector(.48,Side,.57).GetSafeNormal(),
                                    Dt*(I ? -5.1 : 8.2))*Piece->GetComponentQuat();
        // Sweep the part's centre of mass, not the joint it broke away from.
        const FVector Offset=I?FVector(216,25,-94):FVector(37,0,27);
        const FVector Start=At+Piece->GetComponentQuat().RotateVector(Offset);
        V.Z-=3400.*Dt;
        FVector End=Start+V*Dt;
        FHitResult Contact;
        if (Rig.GetWorld()->SweepSingleByObjectType(Contact,Start,End,FQuat::Identity,
            FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(I?85.f:56.f)))
        {
            End=Contact.Location+Contact.Normal*2.;
            if (V.SizeSquared()>FMath::Square(780.)) Burst->Impact(End,Contact.Normal);
            V=V.MirrorByVector(Contact.Normal)*.33;
            if (V.SizeSquared()<FMath::Square(305.)) V=FVector::ZeroVector;
        }
        Piece->SetWorldLocationAndRotation(End-Rotation.RotateVector(Offset),Rotation);
    }
}
}

ADrifter::ADrifter()
{
    Hull = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Hull"));
    Hull->InitCapsuleSize(175,455);
    Hull->SetCollisionProfileName(TEXT("Pawn"));
    Hull->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    SetRootComponent(Hull);
    AutoPossessAI = EAutoPossessAI::Disabled;
}

void ADrifter::BeginPlay()
{
    Super::BeginPlay();
    Field = GetWorld()->GetAuthGameMode<AAshfallMode>();
    TArray<FString> Parts;
    FFileHelper::LoadFileToStringArray(Parts,*(FPaths::ProjectContentDir()/TEXT("Kestrel/parts.txt")));
    for (const auto& Row : Parts)
    {
        TArray<FString> Tokens;
        Row.ParseIntoArrayWS(Tokens);
        if (Tokens.Num()!=5) continue;
        const FName Joint(*Tokens[0]), Parent(*Tokens[1]);
        auto* Bone = NewObject<UStaticMeshComponent>(this,Joint);
        const bool Top = Parent == TEXT("Root");
        Bone->SetupAttachment(Top ? GetRootComponent() : Bones.FindChecked(Parent).Get());
        Bone->SetMobility(EComponentMobility::Movable);
        Bone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Bone->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Kestrel/%s.%s"),*Tokens[0],*Tokens[0])));
        Bone->SetRelativeLocation(FVector(FCString::Atod(*Tokens[2]),FCString::Atod(*Tokens[3]),
                                   FCString::Atod(*Tokens[4])-(Top?455:0)));
        Bone->RegisterComponent();
        Bones.Add(Joint,Bone);
    }
    ensureAlwaysMsgf(Bones.Num()==13,TEXT("Incomplete Kestrel rig"));
    Anchor = GetActorLocation();
}

void ADrifter::FinishPaint(bool Hostile, bool Elite)
{
    Ace=Elite;
    TMap<FName,UMaterialInstanceDynamic*> Paints;
    auto Enamel=[&](FName Slot,const TCHAR* Hex,float Metal,float Rough,float Glow=0)
    {
        auto* Paint = Foundry::Surface(this,FLinearColor::FromSRGBColor(FColor::FromHex(Hex)),Metal,Rough,Glow);
        Paint->SetScalarParameterValue(TEXT("Snow"),0);
        Paint->SetScalarParameterValue(TEXT("Rig"),1);
        Paints.Add(Slot,Paint);
    };
    Enamel("Ivory",Hostile ? (Ace?TEXT("962D20"):TEXT("634137")) : TEXT("9F9E93"),.46,.45);
    Enamel("Slate",Hostile?TEXT("31333A"):TEXT("383F47"),.71,.34);
    Enamel("Black",TEXT("191E24"),.63,.37);
    Enamel("Metal",TEXT("777C86"),.85,.29);
    Enamel("Red",TEXT("BF3621"),.32,.41);
    Enamel("Yellow",Hostile?TEXT("F34624"):TEXT("E7A23D"),.25,.42);
    Enamel("Eye",TEXT("FF1009"),.07,.14,38);
    Enamel("Heat",TEXT("FF5820"),.2,.36,3.5f);
    Enamel("Burn",TEXT("C1340A"),.67,.33);
    Enamel("Oxide",TEXT("653E31"),.69,.56);
    Enamel("Bronze",TEXT("A78054"),.82,.37);
    for (const auto& Pair : Bones)
    {
        auto* Bone=Pair.Value.Get();
        for (int32 I=0;I<Bone->GetNumMaterials();++I)
        {
            FName Slot=Bone->GetStaticMesh()->GetStaticMaterials()[I].MaterialSlotName;
            if (auto* Paint=Paints.Find(Slot)) Bone->SetMaterial(I,*Paint);
        }
    }
    auto* Head=Bones["Head"].Get();
    Optic=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,
         TEXT("/Game/Foundry/M_Rangefinder.M_Rangefinder")),this);
    Head->SetMaterialByName("Eye",Optic);
    if (Field && Field->Pilot==this) BuildOptics();
    if (!Hostile)
    {
        auto Light=[&](USceneComponent* Parent,FVector Pos,FLinearColor Color,float Radius,float Power,float Source)
        {
            auto* L=NewObject<UPointLightComponent>(this);
            L->SetupAttachment(Parent);
            L->SetRelativeLocation(Pos);
            L->SetCastShadows(false);
            L->SetMobility(EComponentMobility::Movable);
            L->SetLightColor(Color);
            L->SetIntensityUnits(ELightUnits::Candelas);
            L->SetAttenuationRadius(Radius);
            L->SetSourceRadius(Source);
            L->SetVolumetricScatteringIntensity(0.f);
            L->SetIntensity(Power);
            L->RegisterComponent();
            return L;
        };
        Light(GetRootComponent(),{394,-578,936},{.78,.88,1},1580,335,198);
        Light(GetRootComponent(),{-531,491,562},{.56,.72,1},1260,119,130);
        Beacon=Light(Head,{147,-9,9},{1,.009,.002},153,1.8f,11);
    }
    auto* Pipe=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    for (FName JointName : {FName("ShinL"),FName("ShinR")})
    {
        for (FName Finish : {FName("Black"),FName("Metal"),FName("Bronze")})
        {
            auto* Rod=NewObject<UStaticMeshComponent>(this);
            Rod->SetupAttachment(Bones[JointName]);
            Rod->SetMobility(EComponentMobility::Movable);
            Rod->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Rod->SetStaticMesh(Pipe);
            Rod->SetMaterial(0,Paints[Finish]);
            Rod->ComponentTags.Add(Finish);
            Rod->SetRelativeScale3D(FVector::ZeroVector);
            Rod->RegisterComponent();
        }
    }
}

FVector ADrifter::Muzzle() const
{
    if (Fit==3 && Struts.IsValidIndex(5))
        return Struts[5]->GetComponentTransform().TransformPosition({713,64,-43});
    return Bones["ForeR"]->GetComponentTransform().TransformPosition({550,25,-90});
}
FVector ADrifter::Pod() const
{
    if (Fit==3 && Struts.IsValidIndex(3))
        return Struts[3]->GetComponentTransform().TransformPosition({327,43,88});
    return Bones["Torso"]->GetComponentTransform().TransformPosition({87,-193,360});
}

void ADrifter::MoveRig(float Dt, FVector Desired, bool Lift, bool Slide)
{
    const bool WasGround = Ground;
    const float Before=Drift.Size2D();
    const bool DashBurst=Evade<=.39f && Evade>.155f;
    const bool Lunge=Pulse>.455f && Pulse<.61f;
    const bool KickOff=Knee>.51f && Knee<.72f;
    if (Knee>0 && Knee<=.69f && Motion.PriorKnee>.69f && Ground)
        Vertical=1000;
    Motion.PriorKnee=Knee;
    Motion.CollisionDelay=FMath::Max(0.f,Motion.CollisionDelay-Dt);
    Boost=Slide || Lift || DashBurst;
    const bool Cutting=(Desired|Drift)<0;
    const float Accel=DashBurst ? 90000.f : Evade>0 ? 58500.f :
        Lunge || KickOff ? 35800.f : Slide ? 26400.f :
        Stun>0 ? 5800.f : Ground ? (Cutting?19100.f:11200.f) : 5300.f;
    Drift=FMath::VInterpConstantTo(Drift,Desired,Dt,Accel);
    if (Ground && Before>1400.f && Drift.Size2D()<Before-500.*Dt)
        Brake=FMath::Max(Brake,FMath::Clamp(Before/2850.f,0.f,1.f));
    const FVector Start=GetActorLocation();
    TravelHull(*this,Dt);
    if (Lift)
    {
        Vertical = FMath::Min(Vertical+7200*Dt,2300.f);
        LiftTime+=Dt;
    }
    else if (Fit==3 && Slide && !WasGround)
    {
        Vertical=FMath::FInterpConstantTo(Vertical,0.f,Dt,11200.f);
        LiftTime=0;
    }
    else
    {
        Vertical=FMath::Max(Vertical-3850*Dt,-4350.f);
        LiftTime=0;
    }
    FHitResult Floor;
    const double Travel = FMath::Min(Vertical*Dt, 26000.-GetActorLocation().Z);
    AddActorWorldOffset({0,0,Travel},true,&Floor);
    Ground=Floor.bBlockingHit && Floor.Normal.Z>.53 && Travel<0;
    if (Floor.bBlockingHit)
    {
        if (Ground && !WasGround && Vertical<-870)
        {
            Landing=1.f;
            Field->FX->Step(GetActorLocation()-FVector(0,0,420));
            Shake=FMath::Max(Shake,FMath::Abs(Vertical)*.00025f);
        }
        Vertical=0;
    }
    FVector P=GetActorLocation();
    if (P.ContainsNaN() || P.Z<-500)
    {
        P=Anchor;
        Motion={};
        Drift=FVector::ZeroVector;
        Vertical=0;
    }
    P.X=FMath::Clamp(P.X,-249000.,249000.);
    P.Y=FMath::Clamp(P.Y,-249000.,249000.);
    if (!P.Equals(GetActorLocation())) SetActorLocation(P);
    // Advance gait from actual displacement so blocked units stop stepping.
    Stride=FMath::Min(float(FVector::Dist2D(Start,P)),Dt*7200.f);
    const FVector Actual=(P-Start).GetSafeNormal2D()*(Stride/FMath::Max(Dt,.0001f));
    const FVector Acceleration=(Actual-Motion.Momentum).GetClampedToMaxSize(1240.)/1240.;
    Motion.Acceleration=FMath::VInterpTo(Motion.Acceleration,Acceleration,Dt,12.f);
    Motion.Momentum=FMath::VInterpTo(Motion.Momentum,Actual,Dt,22.f);
    Pose(Dt);
    if (!Start.Equals(P,.01) && Slide)
    {
        const FVector Exhaust=(-Drift.GetSafeNormal2D()-FVector(0,0,.14)).GetSafeNormal();
        const auto& Core=Bones["Torso"]->GetComponentTransform();
        for (const int Side : {-1,1})
        {
            Field->FX->Jet(Core.TransformPosition(FVector(-282,Side*97,113)),Exhaust);
            if (Fit==1)
                Field->FX->Jet(Core.TransformPosition({-392.,Side*324.,163.}),
                    (Exhaust+Core.TransformVectorNoScale({0.,Side*.055,-.16})).GetSafeNormal(),1.22f);
        }
    }
    if (Lift && Fit!=3)
        for (int Side : {-1,1})
        {
            const auto& Leg=Bones[Side<0?"ShinL":"ShinR"]->GetComponentTransform();
            Field->FX->Jet(Leg.TransformPosition({-244.,16.*Side,-141.}),
                           Leg.TransformVectorNoScale({-.27,0.,-.96}),.88f);
        }
}

void ADrifter::Pose(float Dt)
{
    if (HP<=0)
    {
        CollapseRig(*this,Dt);
        if (Fit==3 && Collapse<4.6f) PoseStruts(Dt);
        return;
    }

    const FQuat Facing=GetActorQuat();
    const FVector Travel=Facing.UnrotateVector(Motion.Momentum.GetSafeNormal2D());
    const FVector Thrust=Facing.UnrotateVector(Motion.Acceleration);
    const float Speed=Stride/FMath::Max(Dt,.0001f);
    const float Yaw=GetActorRotation().Yaw;
    const float Turn=Motion.Initialized ?
        FMath::FindDeltaAngleDegrees(Motion.PriorYaw,Yaw)/FMath::Max(.001f,Dt) : 0.f;
    Motion.PriorYaw=Yaw;
    Pivot=FMath::FInterpTo(Pivot,FMath::Clamp(Turn/275.f,-1.f,1.f),Dt,14.f);
    const float Slip=FMath::SmoothStep(1900.f,2950.f,Speed);
    const float JukeAge=.46f-Evade;
    const float LoadCut=Envelope(JukeAge,0,.055f,.074f,.135f);
    const float Leap=Envelope(JukeAge,.066f,.148f,.233f,.353f);
    const float Catch=Envelope(JukeAge,.23f,.305f,.352f,.455f);
    const float Dodge=Envelope(JukeAge,0,.06f,.337f,.46f);
    const FVector Direction=Facing.UnrotateVector(Juke.GetSafeNormal2D());
    if (Motion.PriorEvade>.155f && Evade<=.155f && Ground)
    {
        Field->FX->Step(GetActorLocation()+Juke*245.-FVector(0,0,430));
        Shake=FMath::Max(Shake,.39f);
    }
    Motion.PriorEvade=Evade;
    const float KickAge=.8f-Knee;
    const float Chamber=Envelope(KickAge,.01f,.106f,.116f,.237f);
    const float KneeUp=Envelope(KickAge,.094f,.199f,.357f,.597f);
    const float Extend=Envelope(KickAge,.178f,.285f,.336f,.494f);
    const float Replant=Envelope(KickAge,.426f,.564f,.63f,.799f);
    const float Age=.68f-Pulse;
    const float Coil=Envelope(Age,0.f,.092f,.111f,.19f);
    const float Drive=Envelope(Age,.091f,.208f,.258f,.55f);
    const float Slam=Envelope(Age,.121f,.225f,.26f,.531f);
    const float Follow=Envelope(Age,.209f,.319f,.34f,.642f);
    const float Recover=Envelope(Age,.35f,.476f,.5f,.68f);
    const float Reach=Envelope(.84f-Gather,0.f,.31f,.46f,.83f);
    const float Hoist=Envelope(.84f-Gather,.4f,.58f,.6f,.83f);
    const float Attack=FMath::Max(FMath::Max(Chamber,KneeUp),FMath::Max(Coil,Drive));
    const float Flinch=FMath::SmoothStep(0.f,.55f,Stun);
    const float Ram=FMath::Square(Kick);
    const float Shock=FMath::Square(Hit)*FMath::Cos((1.f-Hit)*9.f)*(.42f+1.28f*ImpactPower);
    const FVector Impact=Facing.UnrotateVector(ImpactDir)*Shock;
    const float Stumble=FMath::Max(ImpactPower,Flinch);
    const float Compression=Landing*FMath::SmoothStep(0.f,.17f,1.f-Landing);
    const float Cross=FMath::Clamp(Compression*1.55f+Replant*.62f+Catch*.53f,0.f,1.f);
    Air=FMath::FInterpTo(Air,Ground?0.f:1.f,Dt,Ground?23.f:8.f);
    const float PowerSlide=(Boost?1.f:Slip)*(1-Dodge)*(1-Attack);
    Skid=FMath::FInterpTo(Skid,PowerSlide,Dt,PowerSlide>Skid?14.f:9.f);
    Brace=FMath::FInterpTo(Brace,Guard?1.f:0.f,Dt,17.f);
    const float DriftPose=FMath::Max(FMath::Max(Skid,Air),FMath::Max(Dodge,Attack));
    const float Gait=FMath::Clamp(Speed/385.f,0.f,1.f)*(1.f-DriftPose)*(1.f-Flinch);
    Amount=FMath::FInterpTo(Amount,Gait,Dt,14.f);
    Wind=FMath::FInterpTo(Wind,FMath::SmoothStep(640.f,1610.f,Speed)*Gait,Dt,10.f);

    const float Split=FMath::Max(Drive,Coil);
    const double Width=139.+32*Brace+36*Split+55.*FMath::Abs(Travel.Y)*Amount+22*Compression;
    const FVector RestL(-34.+97*Split,-Width,-390.);
    const FVector RestR(-34.-86*Split, Width,-390.);
    const float Interval=FMath::Clamp(281.f/(Speed+40.f)+.092f,.244f,.62f);
    Walk=FMath::Fmod(Walk+.5f*Dt/Interval,1.f);
    if (Fit!=3) ScheduleFootfalls(*this,Dt,Speed,Interval,DriftPose,RestL,RestR);
    const float Beat=Walk*UE_TWO_PI;
    const float Swing=FMath::Cos(Beat)*Amount;
    const float Weight=FMath::Sin(Beat)*Amount;
    const float Load=FMath::Sin(2.f*Beat+.45f)*Amount;
    const float Tilt=FMath::Clamp(float(FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,Look.Yaw)),-58.f,58.f);
    const float CutRoll=EvadeSign*(-13*LoadCut+29*Leap-19*Catch);
    const float Bank=float(Travel.Y)*(Skid*25.f+Amount*10.f)+Tilt*.09f+
        Pivot*9.f+CutRoll+float(Thrust.Y)*15.f;
    RollRate+=Dt*(245.f*(Bank-Roll)-22.f*RollRate);
    Roll=FMath::Clamp(Roll+RollRate*Dt,-36.f,36.f);
    const float Incline=float(Travel.X)*(Skid*32.f+Amount*8.f+Wind*11.f)-
        Brake*17.f+float(Thrust.X)*13.f;
    Lean=FMath::FInterpTo(Lean,Incline,Dt,13.f);
    const float Squat=FMath::Min(164.f,127*Compression+55*Skid+28*Brake+27*Brace+
        63*Coil+24*Slam+53*Reach+58*Stumble+76*LoadCut+82*Catch+84*Chamber+60*Replant);
    const float Height=-12-Squat-Amount*32-Load*(16+12*Wind)+Leap*52-
        8*Ram+3*FMath::Sin(Field->Clock*2.1f);
    // A short suspension rebound absorbs a landing instead of instantly
    // reversing the pelvis velocity when the capsule hits the floor.
    Motion.RaiseRate+=Dt*((Height-Motion.Raise)*330.f-24.f*Motion.RaiseRate);
    Motion.Raise=FMath::Clamp(Motion.Raise+Motion.RaiseRate*Dt,-181.f,73.f);
    auto* Hip=Bones["Hip"].Get();
    const float HipYaw=Fit==3 ? -Pivot*13+EvadeSign*Leap*14 : -14*Swing*float(Travel.X)-Skid*19-22*Coil+28*Drive-
        9*Pivot+EvadeSign*(31*Leap-13*Catch)+17*Chamber-30*KneeUp;
    const double CutShift=-63*LoadCut+74*Leap+45*Catch;
    if (Fit==3)
        Hip->SetRelativeLocationAndRotation(
            FVector(-12.-30*Brake-43*Coil+64*Drive-29*Ram+28*Impact.X+Direction.X*CutShift,
                    Roll*.8-19*Drive+24*Impact.Y+Direction.Y*CutShift-34*Chamber,
                    -52.+Motion.Raise*.67+Skid*62+Air*24+Amount*12),
            FRotator(-Lean*.18-8*Compression+6*Extend,HipYaw,Roll*.37-4*Coil+5*Slam));
    else Hip->SetRelativeLocationAndRotation(
        FVector(-25.+21*Amount+58*Skid-39*Brake-52*Coil+95*Drive-26*Ram+36*Impact.X+
                Direction.X*CutShift+43*KneeUp,
                -37.*Weight+Roll*.74-24*Drive+35*Impact.Y+Direction.Y*CutShift-48*Chamber+23*KneeUp,
                Motion.Raise),
        FRotator(-3*Load-9*Compression+4*Brake+9*Extend,HipYaw,Roll*.35-7*Weight-8*Coil+8*Slam));

    const FVector Up(0,0,1);
    if (Fit!=3)
    for (int Side : {-1,1})
    {
        auto* Thigh=Bones[Side<0?"ThighL":"ThighR"].Get();
        auto* Shin=Bones[Side<0?"ShinL":"ShinR"].Get();
        auto* Foot=Bones[Side<0?"FootL":"FootR"].Get();
        float Toe,FootYaw;
        bool Contact;
        FVector Target=PlaceFoot(*this,Side,Side<0?RestL:RestR,Dt,Interval,FootYaw,Toe,Contact);
        const FVector Ski(-50.+Side*133.+Brake*105.,Side*(174.+22*Brake),-390.);
        const FVector Tuck(-159.+Side*108.,Side*166.,-242.+Side*51.);
        Target=FMath::Lerp(Target,Ski,double(Skid));
        Target=FMath::Lerp(Target,Tuck,double(Air));
        if (Dodge>0)
        {
            // The outside foot plants first. The trailer tucks high, then
            // stomps down wide while the torso counters the slide.
            const bool Lead=Side*EvadeSign>0;
            const double Lift=Lead ? 57*Leap : 183*Leap+66*Catch;
            FVector Cut(-43.+Side*92*EvadeSign,Side*(158.+33*LoadCut),-390.+Lift+Air*73);
            Cut+=Direction*(Lead ? 118.*Catch+82.*Leap : -83.*LoadCut-78.*Leap);
            Target=FMath::Lerp(Target,Cut,double(Dodge));
            Toe+=(Lead?11.f:-38.f)*Leap;
            FootYaw+=EvadeSign*(14*Leap-12*Catch);
        }
        if (Side>0)
        {
            // Pull the heel up before extending the lower leg. The hip,
            // knee and ankle reach their extremes in that order.
            FVector Raised(95.+397*Extend,153.-44*Extend,-192.+211*Extend);
            Target=FMath::Lerp(Target,Raised,double(KneeUp));
            Target.X+=129*Replant;
            Toe+=-38*KneeUp+100*Extend;
        }
        else
        {
            Target.X-=115*KneeUp;
            Target.Z+=79*KneeUp;
            Toe-=31*KneeUp;
        }
        if (Stumble>0 && Ground)
        {
            const float Sag=Side*Impact.Y>0 ? 1.f : .41f;
            Target+=FVector(132*Impact.X,93*Impact.Y,62*FMath::Abs(Shock))*Sag;
        }
        FVector Ankle=GetActorTransform().TransformPosition(Target);
        FVector Normal=Up;
        if (Ground && Extend<.4f)
        {
            FHitResult Surface;
            const FVector Sample(Ankle.X,Ankle.Y,GetActorLocation().Z-455.);
            if (GetWorld()->LineTraceSingleByObjectType(Surface,Sample+Up*168.,Sample-Up*120.,
                FCollisionObjectQueryParams(ECC_WorldStatic)) && Surface.ImpactNormal.Z>.67)
            {
                Ankle.Z+=Surface.ImpactPoint.Z-Sample.Z;
                Normal=Surface.ImpactNormal;
            }
        }
        auto& ContactFoot=Motion.Feet[Side>0?1:0];
        ContactFoot.Normal=FMath::VInterpTo(ContactFoot.Normal,Normal,Dt,22.f).GetSafeNormal();
        if (Extend>.1f && Side>0)
        {
            FHitResult Obstacle;
            if (GetWorld()->SweepSingleByObjectType(Obstacle,Thigh->GetComponentLocation(),Ankle,FQuat::Identity,
                FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(87.f)))
                Ankle=Obstacle.Location;
        }

        // Analytic two-link IK in world space. The pole vector keeps both
        // knees in front on reverse steps and pushes them apart on slides.
        const FVector Joint=Thigh->GetComponentLocation();
        const FVector Upper(100.,29.*Side,-195.), Lower(-105.,21.*Side,-195.);
        const double A=Upper.Size(), B=Lower.Size();
        const FVector Axis=(Ankle-Joint).GetSafeNormal();
        const double Span=FMath::Clamp((Ankle-Joint).Size(),102.,A+B-2.);
        const double Along=(A*A-B*B+Span*Span)/(2*Span);
        const FVector Pole=Facing.RotateVector(FVector(1.,Side*(.12+.52*Skid+.27*Brace+
            .28*Catch+.17*Compression),Side>0 ? Extend*1.65 : 0.));
        const FVector Out=FVector::VectorPlaneProject(Pole,Axis).GetSafeNormal();
        const FVector Hinge=Axis*Along+Out*FMath::Sqrt(FMath::Max(0.,A*A-Along*Along));
        auto Align=[&](FVector Rest,FVector Goal)
        {
            return FQuat::FindBetweenNormals(Facing.RotateVector(Rest).GetSafeNormal(),Goal.GetSafeNormal())*Facing;
        };
        Thigh->SetWorldRotation(Align(Upper,Hinge));
        Shin->SetWorldRotation(Align(Lower,Axis*Span-Hinge));
        const FRotator Cant(Toe-Air*23*(1-Extend),Side*(6.+Skid*17.)+FootYaw,0.);
        Foot->SetWorldRotation(FQuat::FindBetweenNormals(Up,ContactFoot.Normal)*Facing*Cant.Quaternion());
        const FVector Top=Thigh->GetComponentTransform().TransformPosition({12.,Side*61.,-65.});
        const FVector Bottom=Shin->GetComponentTransform().TransformPosition({-86.,Side*85.,-114.});
        for (USceneComponent* Child : Shin->GetAttachChildren())
        {
            auto* Jack=Cast<UStaticMeshComponent>(Child);
            if (!Jack || Jack->ComponentTags.IsEmpty()) continue;
            const FName Type=Jack->ComponentTags[0];
            if (Type=="Black") FitRam(Jack,Top,FMath::Lerp(Top,Bottom,.53),11.);
            else if (Type=="Bronze") FitRam(Jack,FMath::Lerp(Top,Bottom,.48),FMath::Lerp(Top,Bottom,.56),13.);
            else FitRam(Jack,FMath::Lerp(Top,Bottom,.5),Bottom,7.);
        }
        if (Contact && DriftPose<.38f && Ground)
        {
            Field->FX->Step(Foot->GetComponentLocation()-Up*61.);
            Motion.RaiseRate-=65+Wind*142;
            Shake=FMath::Max(Shake,.12f+.21f*Wind);
        }
    }

    const float Pitch=FMath::Clamp(float(Look.Pitch),-57.f,56.f);
    const float BodyPitch=FMath::Clamp(.39f*Pitch-Lean-27*Compression-18*Flinch+6*Ram+
        9*Coil-16*Drive-25*Reach-12*float(Impact.X)+3.3f*Load-12*LoadCut-
        14*Catch-14*Chamber+18*Extend-12*Replant,-50.f,40.f);
    const float Twist=Tilt*.61f+Swing*(8+5*Wind)-27*Coil+30*Drive+16*Follow-12*Recover-
        11*Ram+13*Reach+EvadeSign*(-26*Leap+21*Catch)+21*KneeUp-13*Chamber+Pivot*9;
    auto* Torso=Bones["Torso"].Get();
    Torso->SetRelativeLocationAndRotation(FVector(5.-31*Ram+29*Impact.X+35*Drive-21*Extend,
        27*Impact.Y+17*EvadeSign*Leap,52.-8*Ram-12*Compression),
        FRotator(BodyPitch,Twist-HipYaw,Roll*.66+6*Weight+20*Impact.Y-
            14*Drive+14*Follow-8*Reach-9*KneeUp));

    // The optic leads the turn. Take out the pelvis bob, then limit the
    // remaining motion in neck space as the heavy torso catches up.
    Motion.AimYaw=FMath::FInterpTo(Motion.AimYaw,Tilt,Dt,21.f);
    Motion.AimPitch=FMath::FInterpTo(Motion.AimPitch,Pitch,Dt,21.f);
    const float Scan=FMath::Sin(Field->Clock*1.1+Serial)*4*(1-Amount)*(1-Attack);
    const FRotator Sightline(Motion.AimPitch*.87-4*Ram-13*Flinch-11*Compression,
                             Yaw+Motion.AimYaw+Scan+5*Pivot,Roll*.23+4*Impact.Y);
    FRotator Neck=(Torso->GetComponentQuat().Inverse()*Sightline.Quaternion()).Rotator();
    Neck.Pitch=FMath::Clamp(Neck.Pitch,-36.,38.);
    Neck.Yaw=FMath::Clamp(Neck.Yaw,-51.,51.);
    Neck.Roll=FMath::Clamp(Neck.Roll,-24.,24.);
    Bones["Head"]->SetRelativeRotation(Neck);

    // Opposing arm swing checks the pelvis at each stride. On landing the
    // forearms cross at different heights to keep the rifle above the claw.
    const float ParryPose=FMath::SmoothStep(0.f,.13f,Parry);
    const float Stock=Lean*.37f-11*Ram+Swing*(10+12*Wind)-27*Drive-16*Brace+
        11*Reach+37*Cross-32*KneeUp+22*Chamber-EvadeSign*31*Leap;
    Bones["ArmR"]->SetRelativeRotation(FRotator(Stock,3+6*Brace-17*Cross+10*KneeUp,
        7+8*Skid+14*Leap-16*Cross+12*Flinch));
    auto* Rifle=Bones["ForeR"].Get();
    Rifle->SetRelativeLocation(FVector(35.-32*Ram,24.,-136.+11*Ram));
    const FVector Shoulder=Rifle->GetComponentLocation();
    const FRotator Aim(Motion.AimPitch,Yaw+Motion.AimYaw,0);
    FHitResult Barrier;
    const bool CloseWall=GetWorld()->LineTraceSingleByObjectType(Barrier,Shoulder,
        Shoulder+Aim.Vector()*(Fit==3?805.:650.),FCollisionObjectQueryParams(ECC_WorldStatic));
    const float RaiseWeapon=CloseWall?FMath::Clamp(float(1.-Barrier.Time)*1.8f,0.f,1.f):0.f;
    const float Carry=Wind*(1-Ram);
    const float BarrelPitch=Motion.AimPitch*(1-.82f*Cross)+14*Ram-14*Flinch-
        17*Brace-18*Drive+17*Cross-27*KneeUp+RaiseWeapon*51-Carry*(9+Swing*6);
    const FRotator Barrel(FMath::Clamp(BarrelPitch,-64.f,70.f),
        Yaw+Motion.AimYaw+4*Ram-61*Cross+23*Drive+35*KneeUp+EvadeSign*18*Leap,
        Roll*.27+7*Ram-41*Cross+17*KneeUp);
    Rifle->SetWorldRotation(Barrel);
    Bones["ArmL"]->SetRelativeRotation(FRotator(
        -Swing*(23+16*Wind)-53*Coil+86*Slam+32*Brace-33*Skid+16*Reach+28*Hoist+
        39*Cross+31*EvadeSign*Leap+31*KneeUp-17*Chamber-29*Flinch,
        -28*Coil-21*Slam-11*Reach+14*Cross-15*Follow,
        -7-21*Brace-23*Coil-12*Skid-19*Leap+14*Cross));
    Bones["ForeL"]->SetRelativeRotation(FRotator(
        9+56*Coil-69*Slam-13*Follow+16*Recover+31*Brace+28*Skid-29*Reach+33*Hoist+
        6*Cross+17*Wind+18*ParryPose-26*KneeUp,
        8+15*Coil+14*Slam+48*Brace+21*Reach+51*Cross+15*Follow+19*ParryPose,
        -28*Coil+42*Slam-28*Brace+30*Cross-21*Leap));
    Lamp(Bones["ForeR"],"Burn",.15f+Ram*22.f+FMath::Square(Heat*.01f)*15.f);
    if (Fit==3) PoseStruts(Dt);
    Lamp(Torso,"Heat",1.6f+35*Skid+15*Air+Ram*2+46*Leap+25*Drive+32*KneeUp);
    Lamp(Torso,"Eye",26.f+11*FMath::Sin(Field->Clock*4.3f));
    if (Optic)
    {
        const FVector LensPos=Bones["Head"]->GetComponentTransform().TransformPosition({116.9,-9.,8.});
        Optic->SetVectorParameterValue(TEXT("Lens"),FLinearColor(LensPos.X,LensPos.Y,LensPos.Z,1));
        const float T=Field->Automated && Field->Pilot==this ? Field->DemoTime : 0.f;
        const float Surge=FMath::Exp(-FMath::Square((T-102.36f)*5.9f));
        const float Dim=1.f-.51f*FMath::SmoothStep(99.1f,102.13f,T);
        const float Standby=FMath::Lerp(Dim,.005f,FMath::SmoothStep(102.43f,103.69f,T));
        const float Wake=FMath::SmoothStep(104.38f,104.67f,T);
        const float Power=FMath::Lerp(Standby,1.f,Wake);
        const float Glow=(1.4f+Ram*4.f)*Power+6.1f*Surge;
        if (Optics.IsEmpty()) Optic->SetScalarParameterValue(TEXT("Glow"),Glow);
        else PoseOptics(Dt,Glow);
        if (Beacon) Beacon->SetIntensity((1.85f+Ram*3.6f)*Power+6.3f*Surge);
    }
    Kick=FMath::Max(0.f,Kick-Dt*8.f);
    Shake=FMath::FInterpTo(Shake,0,Dt,9.f);
    Hit=FMath::Max(0.f,Hit-Dt*2.5f);
    ImpactPower=FMath::Max(0.f,ImpactPower-Dt*2.2f);
    Landing=FMath::Max(0.f,Landing-Dt*1.85f);
    Brake=FMath::Max(0.f,Brake-Dt*2.9f);
    Gather=FMath::Max(0.f,Gather-Dt);
    Lens=FMath::FInterpTo(Lens,77.f+Wind*4+Skid*14+Leap*17+Slam*6+Extend*7-Brace*10,Dt,9.f);
}

void ADrifter::Wreck()
{
    SetActorEnableCollision(false);
    Collapse=0;
    const FVector Location=GetActorLocation();
    FHitResult Floor;
    Anchor=FVector(Location.X,Location.Y,455.);
    if (GetWorld()->LineTraceSingleByObjectType(Floor,Location,Location-FVector(0,0,32000),
                                                FCollisionObjectQueryParams(ECC_WorldStatic)))
        Anchor.Z=Floor.ImpactPoint.Z+455;
    Vertical=FMath::Min(0.f,Vertical);
    Lamp(Bones["Torso"],"Heat",0);
    Lamp(Bones["Torso"],"Eye",0);
    Lamp(Bones["ForeR"],"Burn",0);
    if (Optic) Optic->SetScalarParameterValue(TEXT("Glow"),0);
    if (!Optics.IsEmpty()) PoseOptics(0,0);
    if (Beacon) Beacon->SetIntensity(0);
    const FVector Side=GetActorRightVector()*(Serial%2?1.:-1.);
    for (int I=0; I<2; ++I)
    {
        Bones[I ? "ForeR":"Head"]->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        Fragments[I]=ImpactDir*(I?720.:1160.) + Side*(I?840.:-465.) +
            FVector(0,0,I?1170.:1640.)+Drift*.27;
    }
}

void ADrifter::CalcCamera(float DeltaSeconds,FMinimalViewInfo& View)
{
    if (Field && Field->Pilot==this && Field->FX) Field->Camera(View);
    else Super::CalcCamera(DeltaSeconds,View);
}
