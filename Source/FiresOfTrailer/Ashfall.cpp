#include "Ashfall.h"
#include "Barrage.h"
#include "Foundry.h"
#include "Ruins.h"
#include "Convoy.h"
#include "Reel.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"

namespace
{
constexpr TCHAR LogSlot[]=TEXT("Ashfall_Kestrel_01");
const FVector Depot(0,0,466);
}

AAshfallMode::AAshfallMode()
{
    DefaultPawnClass=ADrifter::StaticClass();
    HUDClass=AVisor::StaticClass();
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=true;
    Jobs={
        {TEXT("Cold start"),TEXT("Railhead"),TEXT("Clear the rail line for the refugee train."),{31000,4000,455},300},
        {TEXT("Black box"),TEXT("Furnace"),TEXT("Recover the furnace recorder. Bring it back to base."),{73000,-56000,455},480},
        {TEXT("High water"),TEXT("Sluice"),TEXT("Hold the floodgate for 25 seconds while the pumps start."),{47000,68000,455},550},
        {TEXT("Shipbreaker"),TEXT("Drydock"),TEXT("Hunt the red command rig guarding the slips."),{-45000,51000,455},650},
        {TEXT("Last signal"),TEXT("Relay"),TEXT("Salvage all three transmitters at the relay station."),{-66000,-52000,455},500},
        {TEXT("Cold trail"),TEXT("White Reach"),TEXT("Hold at each of the three signal towers for 2 seconds."),{186000,18000,455},840},
        {TEXT("Claim jumpers"),TEXT("Quarry"),TEXT("Kill the thieves and salvage both flight cores."),{-24000,184000,455},965},
        {TEXT("Overpressure"),TEXT("Kiln Delta"),TEXT("Rupture the three fuel cells. Keep clear of the blast."),{-189000,-28000,455},1020},
        {TEXT("Iron choir"),TEXT("Crownfall"),TEXT("Cut both shield links. Destroy the siege commander."),{22000,-188000,455},1480},
        {TEXT("The long haul"),TEXT("North road"),TEXT("Escort the lifters to White Reach. Keep at least one alive."),{124000,12000,466},1700}
    };
    Ops.Populate(*this);
}

void AAshfallMode::StartPlay()
{
    Super::StartPlay();
    PC=GetWorld()->GetFirstPlayerController();
    if (!PC) return;
    Pilot=Cast<ADrifter>(PC->GetPawn());
    if (!Pilot) return;
    Capture=FParse::Param(FCommandLine::Get(),TEXT("AshCapture"));
    if (FParse::Param(FCommandLine::Get(),TEXT("Ash60"))) FilmRate=60;
    Lifeline=FParse::Param(FCommandLine::Get(),TEXT("AshLifeline"));
    PilotsReel=FParse::Param(FCommandLine::Get(),TEXT("AshPilotsRun"));
    BasinReel=PilotsReel || FParse::Param(FCommandLine::Get(),TEXT("AshBasinRun"));
    GameplayReel=BasinReel || Lifeline || FParse::Param(FCommandLine::Get(),TEXT("AshGameplay"));
    Automated=!GameplayReel && (Capture || FParse::Param(FCommandLine::Get(),TEXT("AshTest")));
    Verify=FParse::Param(FCommandLine::Get(),TEXT("AshVerify"));
    if (!GameplayReel && !Automated && !Verify && UGameplayStatics::DoesSaveGameExist(LogSlot,0))
        Book=Cast<URigLog>(UGameplayStatics::LoadGameFromSlot(LogSlot,0));
    if (!Book) Book=NewObject<URigLog>(this);
    LoadDialogue();
    Ruins=GetWorld()->SpawnActor<ARuins>();
    for (TActorIterator<AExponentialHeightFog> It(GetWorld());It;++It)
        Weather=It->GetComponent();
    Convoy=GetWorld()->SpawnActor<AConvoy>();
    FX=GetWorld()->SpawnActor<ABarrage>();
    FX->AddTickPrerequisiteActor(this);
    // A separate sky for the orbital cut, outside the fog layer. It is hidden during play.
    auto* Sky=GetWorld()->SpawnActor<AStaticMeshActor>();
    Orbit=Sky;
    auto* Dome=Sky->GetStaticMeshComponent();
    Dome->SetMobility(EComponentMobility::Movable);
    Dome->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Sky->SetActorEnableCollision(false);
    Dome->SetCastShadow(false);
    Sky->SetActorLocation({0,0,355000});
    Sky->SetActorScale3D(FVector(120));
    Corona=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/M_Corona.M_Corona")),Sky);
    Dome->SetMaterial(0,Corona);
    Sky->SetActorHiddenInGame(true);
    Pilot->FinishPaint(false,false);
    Book->Fit=FMath::Clamp(Book->Fit,0,3);
    Pilot->BuildKit(Book->Fit);
    PC->SetInputMode(FInputModeGameOnly());
    PC->bShowMouseCursor=false;
    ResetRig();
    Populate();
    for (Active=0;Active<5 && (Book->SignedOff&(1<<Active));++Active) {}
    if (Active==5) Active=-1;
    if (!Verify && !Automated && (!GameplayReel || BasinReel)) WorldLife.Init(*this);
    UE_LOG(LogTemp,Display,TEXT("ASHFALL ready | %d hostile rigs | %d caches | cycle %d"),Band.Num(),SalvageField.Num(),Book->Cycle);
}

void AAshfallMode::ResetRig()
{
    Pilot->SetActorLocationAndRotation(Depot,FRotator(0,6.5,0));
    Pilot->Look=FRotator(-7,6.5,0);
    Pilot->Drift=FVector::ZeroVector;
    Pilot->Motion=FDrifterMotion{};
    Pilot->Capacitor=Pilot->Discharge=0;
    for (auto& Pad:Pilot->Pads) Pad=FDrifterFoot{};
    Pilot->Evade=Pilot->Knee=Pilot->KneeLock=Pilot->EvadeCool=Pilot->Wind=Pilot->Pivot=Pilot->ImpactPower=0;
    Pilot->Parry=Pilot->DodgeWindow=Pilot->Chain=MeleeBuffer=0;
    Pilot->HP=Pilot->MaxHP=100+Book->Tier*20;
    Pilot->Energy=100;
    Pilot->Heat=Pilot->Vertical=Pilot->Launch=Pilot->Pile=0;
    Pilot->Gather=Pilot->Pulse=Pilot->Skid=Pilot->Air=Pilot->Collapse=Pilot->Landing=0;
    Pilot->Shake=Pilot->Hit=Pilot->Kick=Pilot->Dash=Pilot->Gun=HitStop=0;
    Pilot->PlantL=Pilot->PlantR=FVector::ZeroVector;
    Pilot->Guard=Pilot->Jammed=Pilot->Cockpit=false;
    Pilot->SetActorHiddenInGame(false);
    Progress=0;
    Rounds.Reset();
    Lock=nullptr;
    Pinned=nullptr;
    Volley=0;
    Cargo=false;
}

void AAshfallMode::Populate()
{
    if (WorldLife.Enabled) WorldLife.Stop(*this);
    if (Active>=10) Ops.Stop(*this);
    EndCrossing();
    Wave=Stage=Page=0;
    Reinforcements=0;
    Rupture=-1;
    Broken=0;
    for (const auto& Rig : Band) Rig->Destroy();
    Band.Reset();
    for (const auto& Cache : SalvageField) Cache.Prop->Destroy();
    SalvageField.Reset();
    Rounds.Reset();
    Lock=nullptr;
    Pinned=nullptr;
    Near=-1;
    int32 Serial=0;
    // The escort patrol deploys when the pilot meets the haulers.
    for (int32 J=0;J<9;++J)
    {
        if (Book->SignedOff&(1<<J)) continue;
        const int32 Count[] = {2,2,3,3,2,2,2,3,3};
        for (int32 I=0;I<Count[J];++I)
        {
            if (J==6 && (Book->Recovered&(1<<(12+I)))) continue;
            const bool Leader=((J==3 || J==8)&&I==0);
            const FVector Offset=J==0 ? (I==0 ? FVector(-4400,-1800,20):FVector(1700,1600,20)):
                                  FRotator(0,I*126,0).Vector()*(J>=5 ? 7100 : J==2 ? 5100 : 3000);
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            const FVector Clearance(0,0,11);
            auto* Foe=GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),Jobs[J].At+Offset+Clearance,FRotator(0.,180.,0.),Params);
            Foe->FinishPaint(true,Leader);
            Foe->HP=Foe->MaxHP=(Leader ? (J==8 ? 610.f : 410.f) : 115.f+J*14.f)+25*(Book->Cycle-1);
            if (J>=5) Foe->BuildKit((J==8 && Leader) || (J==5 && I==0)?3:(J==7 && I==0)?2:I%2 ? 1:0);
            if (J==6) Foe->Packed=12+I;
            Foe->Site=J;
            Foe->Serial=++Serial;
            Foe->Think=.9f+I*.5f;
            Foe->Launch=2.4f+I*1.5f;
            Band.Add(Foe);
        }
    }
    PopulateFrontier();
    // Amber freight cases and the three marked relay transmitters.
    Drop({2100,650,0},0);
    Drop({21700,1300,0},1);
    Drop({28300,4800,0},2);
    Drop({-16000,3400,0},3);
    for (int32 I=0; I<5; ++I)
        Drop(Jobs[I].At+FVector(1600,-1500,0),4+I);
    for (int32 I=0;I<3;++I)
        Drop(Jobs[4].At+FRotator(0,120.*I,0).Vector()*3500,9+I);
    if (Active>=10) Ops.Start(*this);
    Called=false;
}

void AAshfallMode::Drop(FVector At,int32 ID)
{
    if (ID>=0 && Book->Recovered&(1<<ID)) return;
    FHitResult Ground;
    FCollisionQueryParams Query;
    Query.AddIgnoredActor(Pilot);
    for (const auto& Enemy:Band) Query.AddIgnoredActor(Enemy);
    if (GetWorld()->LineTraceSingleByChannel(Ground,At+FVector(0,0,750),At-FVector(0,0,1600),ECC_Visibility,Query))
        At.Z=Ground.ImpactPoint.Z;
    else At.Z=0;
    auto* Crate=GetWorld()->SpawnActor<AStaticMeshActor>();
    auto* Body=Crate->GetStaticMeshComponent();
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    Body->SetStaticMesh(Cube);
    Body->SetMaterial(0,Foundry::Surface(Crate,{.135f,.15f,.164f},.65f,.34f));
    Crate->SetActorLocationAndRotation(At+FVector(0,0,85),FRotator(0,ID*47,0));
    Crate->SetActorScale3D({2.8,2.0,1.7});
    auto* Trim=Foundry::Surface(Crate,ID>=9&&ID<14?FLinearColor(.07,.66,1):FLinearColor(1,.39,.05),.36,.3,4);
    for (double X : {-.345,.345})
    {
        auto* Banding=NewObject<UStaticMeshComponent>(Crate);
        Banding->SetupAttachment(Body);
        Banding->SetStaticMesh(Cube);
        Banding->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Banding->SetMaterial(0,Trim);
        Banding->SetRelativeScale3D({.054,1.02,1.02});
        Banding->SetRelativeLocation({X*100,0,0});
        Banding->RegisterComponent();
    }
    SalvageField.Add({At+FVector(0,0,240),Crate,ID});
}

void AAshfallMode::Save()
{
    if (!GameplayReel && !Automated && !Verify && !UGameplayStatics::SaveGameToSlot(Book,LogSlot,0))
        Notice(TEXT("Storage offline  /  progress unsaved"),false);
}

void AAshfallMode::Notice(FString Text,bool Good)
{
    Message=MoveTemp(Text);
    GoodToast=Good;
    Toast=3.4;
    FX->Chime(Good);
}

void AAshfallMode::Salvage()
{
    if (!SalvageField.IsValidIndex(Near)) return;
    const auto Item=SalvageField[Near];
    if (Item.ID>=0) Book->Recovered|=1<<Item.ID;
    const int32 Yield=(Item.ID<0 ? 3 : 2)+((Book->Mods&1) ? 1 : 0);
    Book->Parts+=Yield;
    Item.Prop->Destroy();
    SalvageField.RemoveAtSwap(Near);
    Near=-1;
    Pilot->Gather=.84;
    Notice(FString::Printf(TEXT("Recovered  /  +%d parts"),Yield));
    Save();
}

void AAshfallMode::Upgrade()
{
    int32 Cost=200+100*Book->Tier, Need=4+2*Book->Tier;
    if (Book->Tier>=3) { Notice(TEXT("Frame fully restored")); return; }
    if (Book->Parts<Need || Book->Credits<Cost)
    {
        Notice(FString::Printf(TEXT("Refit needs %d parts and %d credits"),Need,Cost),false);
        return;
    }
    Book->Parts-=Need;
    Book->Credits-=Cost;
    ++Book->Tier;
    Pilot->MaxHP+=20;
    Pilot->HP=Pilot->MaxHP;
    Notice(TEXT("Refit complete  /  armor and cannon upgraded"));
    Speak(TEXT("Refit"),State!=EPhase::Board);
    Save();
}

int32 AAshfallMode::Remaining(int32 Index) const
{
    int32 Count=0;
    for (const auto& Unit : Band)
        if (Unit->Site==Index && Unit->HP>0 && (Index!=3||Unit->Ace)) Count++;
    return Count;
}

FVector AAshfallMode::Destination() const
{
    if (Active>=10) return Ops.Target(*this);
    if (Wave)
        for (auto& Hostile:Band)
            if (Hostile->Site==9 && Hostile->HP>0) return Hostile->Center();
    if (Active<0 && !Wave && WorldLife.Visible(WorldLife.Pin))
        return WorldLife.Point(*this,WorldLife.Pin);
    if (Active<0 || Cargo) return Depot;
    if (Active==9)
        for (const auto& Carrier:Haulers) if (Carrier->HP>0) return Carrier->GetActorLocation();
    if (Active==5) return TargetPoint(FMath::Min(2,Stage));
    if (Active==6)
        for (auto& Cache:SalvageField) if (Cache.ID==12 || Cache.ID==13) return Cache.Where;
    if (Active==7)
        for (int I=0;I<Tanks.Num();++I) if (Integrity[I]>0) return Tanks[I]->GetActorLocation();
    if (Active==6 || Active==8)
    {
        const bool Links=Active==8 && Remaining(8)>1;
        for (auto& R:Band) if (R->Site==Active && R->HP>0 && !(Links&&R->Ace)) return R->Center();
    }
    if (Active==0 || Active==3)
        for (const auto& Unit : Band)
            if (Unit->Site==Active && Unit->HP>0 && (Active!=3||Unit->Ace)) return Unit->Center();
    if (Active==4)
        for (const auto& Cache : SalvageField) if (Cache.ID>=9 && Cache.ID<12) return Cache.Where;
    return Jobs[Active].At;
}

FString AAshfallMode::Objective() const
{
    if (Active>=10) return Ops.Order(*this);
    if (Wave && Remaining(9))
        return FString::Printf(TEXT("Clear the approach   /   %d left"),Remaining(9));
    if (Wave) return Wave==1 ? TEXT("Second flight inbound") : TEXT("Hold for liftoff");
    if (Active<0 && WorldLife.Visible(WorldLife.Pin))
        return WorldLife.Detail(*this,WorldLife.Pin);
    if (Active<0 && CoreClear() && !Book->Evacuated)
        return Pilot->GetActorLocation().Size2D()<3300 ? TEXT("V   Call the evacuation flight") : TEXT("Return to depot for evacuation");
    switch (Active)
    {
    case 0: return FString::Printf(TEXT("Destroy rail patrol   /   %d left"),Remaining(0));
    case 1: return Cargo ? TEXT("Return the recorder to base") : TEXT("Reach the furnace recorder");
    case 2: return FString::Printf(TEXT("Hold within 55 m   /   %02d of 25 s"),int(Progress));
    case 3: return TEXT("Destroy the command rig");
    case 4: return FString::Printf(TEXT("Extract transmitters   /   %d of 3"),FMath::CountBits64(uint64((Book->Recovered>>9)&7)));
    case 5: return FString::Printf(TEXT("Link tower %d / 3    %02d%%"),Stage+1,int(Progress*50));
    case 6: return FString::Printf(TEXT("Salvage flight cores   /   %d of 2"),FMath::CountBits64(uint64((Book->Recovered>>12)&3)));
    case 7: return FString::Printf(TEXT("Shoot fuel cells   /   %d of 3"),Cracked);
    case 8: return Remaining(8)>1 ? TEXT("Destroy the commander's escorts") : TEXT("Finish the siege commander");
    case 9:
        if (!Stage) return TEXT("Meet the lifters on the north road");
        if (Remaining(10)) return FString::Printf(TEXT("Defend the lifters   /   %d raiders"),Remaining(10));
        return TEXT("Stay within 120 m of the lifters");
    default:return CoreClear() ? TEXT("Depot clear   /   N   New tour") : TEXT("Free roam  /  TAB   Contracts");
    }
}

bool AAshfallMode::Paid(int32 Job) const
{
    if (!Jobs.IsValidIndex(Job)) return false;
    return Job<10 ? (Book->SignedOff & (1<<Job))!=0 : (Book->Operations & (1<<(Job-10)))!=0;
}

void AAshfallMode::SetPaid(int32 Job)
{
    if (!Jobs.IsValidIndex(Job)) return;
    if (Job<10) Book->SignedOff |= 1<<Job;
    else Book->Operations |= 1<<(Job-10);
}

bool AAshfallMode::Available(int32 Job) const
{
    if (!Jobs.IsValidIndex(Job)) return false;
    if (Job>=10 && Job%10==9)
        for (int32 I=Job-9; I<Job; ++I) if (!Paid(I)) return false;
    return true;
}

void AAshfallMode::ReleaseJob()
{
    if (Active>=10) Ops.Stop(*this);
    if (Active==9) EndCrossing();
    Active=-1;
    Called=false;
    Stage=0;
    Progress=0;
    Cargo=false;
}

void AAshfallMode::Select(int32 Job)
{
    if (!Jobs.IsValidIndex(Job) || Wave) return;
    if (Paid(Job)) {Notice(TEXT("Contract already paid"),false);return;}
    if (!Available(Job)) {Notice(TEXT("Finish the other nine contracts in this chapter"),false);return;}
    if (Active!=Job)
    {
        ReleaseJob();
        Active=Job;
        if (Job==9) BeginCrossing();
        if (Job>=10) Ops.Start(*this);
    }
    Chapter=Job/10;
    Page=Job%10/5;
    Row=Job%5;
    State=EPhase::Pilot;
    Speak(Previewed==Job ? FString(TEXT("Pilot")) : FString::Printf(TEXT("Job%d"),Job));
    Previewed=-1;
    Notice(Jobs[Active].Brief);
    FX->Score();
}

// All five contracts open a last defence at the depot. This event can be
// retried from a completed tour without redoing the contracts.
void AAshfallMode::LastLift(float Dt)
{
    if (Wave==0)
    {
        if (Book->Evacuated || !CoreClear()) return;
        if (Pilot->GetActorLocation().Size2D()>=3300 || !Pilot->Ground)
        {
            Notice(TEXT("Land within 33 m of the depot"),false);
            return;
        }
        FX->Score();
        ReleaseJob();
        Pilot->HP=Pilot->MaxHP;
        Pilot->Energy=100;
    }
    else
    {
        if (Remaining(9)>0) return;
        Reinforcements-=Dt;
        if (Reinforcements>0) return;
        if (Wave==2)
        {
            Wave=0;
            Book->Evacuated=true;
            Book->Credits+=850;
            Save();
            Pilot->Cockpit=false;
            Pilot->SetActorHiddenInGame(false);
            Elapsed=Toast=0;
            Rounds.Reset();
            Volley=0;
            FX->Chime();
            FX->Engine(0,0);
            State=EPhase::Departure;
            Silence();
            StoryLine=0;
            return;
        }
    }
    ++Wave;
    Speak(Wave==1 ? TEXT("Inbound") : TEXT("LastWave"));
    Reinforcements=Wave==1 ? 5.5f : 2.5f;
    for (int Side:{-1,1})
    {
        const bool Ace=Side==1 && Wave==2;
        const FVector At(Side<0 ? 10800 : 15200,Side<0 ? -1320 : 2110,Side<0 ? 3100 : 2550);
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Raider=GetWorld()->SpawnActor<ADrifter>(ADrifter::StaticClass(),At,FRotator(0,180,0),Params);
        Raider->FinishPaint(true,Ace);
        Raider->Site=9;
        Raider->Serial=Band.Num()+1;
        Raider->HP=Raider->MaxHP=(Ace ? 485.f : 168.f)+25*(Book->Cycle-1);
        Raider->Aggro=true;
        Raider->Think=Side<0?1.1f:2.24f;
        Raider->Launch=Side<0?3.1f:5.6f;
        Raider->Anchor=FVector(At.X,At.Y,466.);
        Raider->Drift={-2140.,0.,0.};
        Band.Add(Raider);
        FX->Missile(At);
    }
    Notice(Wave==1 ? TEXT("Last lift  /  intercept the raiders") : TEXT("Command rig inbound  /  final wave"),false);
}

void AAshfallMode::Contracts(float Dt)
{
    if (CoreClear() && (Wave || PC->WasInputKeyJustPressed(EKeys::V) ||
        PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Left)))
    {
        LastLift(Dt);
        if (Wave || State==EPhase::Departure) return;
    }
    if (Active<0) return;
    const double D=FVector::Distance(Pilot->GetActorLocation(),Destination());
    bool Complete=Active>=10 ? Ops.Tick(*this,Dt) : InFrontier() && Expedition(Dt);
    switch (Active)
    {
    case 0: case 3: Complete=Remaining(Active)==0; break;
    case 1:
        if (D<1800)
        {
            if (Cargo) Complete=true;
            else {Cargo=true; Notice(TEXT("Recorder linked  /  return to base"));}
        }
        break;
    case 2: if (D<5500) Progress+=Dt; Complete=Progress>=25; break;
    case 4: Complete=(Book->Recovered&0xe00)==0xe00; break;
    }
    if (Complete && Active>=0)
    {
        Book->Credits+=Jobs[Active].Pay;
        SetPaid(Active);
        if (WorldLife.Enabled) WorldLife.Wanted(*this,Active>=10 ? 16 : 12);
        Speak(FString::Printf(TEXT("Paid%d"),Active));
        Notice(FString::Printf(TEXT("%s  /  +%d credits    [TAB] dispatch"),*Jobs[Active].Name,Jobs[Active].Pay));
        ReleaseJob();
        Save();
    }
    else FieldCall();
}

void AAshfallMode::Tick(float Delta)
{
    Super::Tick(Delta);
    if (!Pilot || !FX) return;
    if (Verify) FlightTest();
    if (!GameplayReel && PauseUI.Update(*this,Delta)) return;
    const float Open=FMath::SmoothStep(92000.f,143000.f,float(Pilot->GetActorLocation().Size2D()));
    if (Weather && FMath::Abs(Atmosphere-Open)>.01f)
    {
        Weather->SetFogDensity(.047f-.018f*Open);
        Weather->SetFogHeightFalloff(.13f+.013f*Open);
        Weather->SetFogInscatteringColor(FLinearColor(.28f-.055f*Open,.36f-.046f*Open,.49f-.074f*Open));
        Atmosphere=Open;
    }
    const float Dt=FMath::Min(.05f,Delta);
    Dialogue(Delta);
    Clock+=Dt;
    Elapsed+=Dt;
    Toast=FMath::Max(0.f,Toast-Dt);
    FocusHit=FMath::Max(0.f,FocusHit-Dt);
    if (Automated || GameplayReel)
    {
        const int End=FilmRate*(BasinReel?70:GameplayReel?120:ReelLength);
        if (Capture && Frame<End) FReel::Frame(GetWorld(),Frame);
        if (Frame==End || (Lifeline && Paid(10) && HoldTime>5.f))
        {
            if (Lifeline) UE_LOG(LogTemp,Display,TEXT("Lifeline %s | %d frames"),Paid(10)?TEXT("PASS"):TEXT("FAIL"),Frame);
            UE_LOG(LogTemp,Display,TEXT("Reel complete | HP %.1f | paid %d | parts %d"),Pilot->HP,Book->Credits,Book->Parts);
            FPlatformMisc::RequestExit(false);
            return;
        }
        DemoTime=float(Frame++)/FilmRate;
        if (PilotsReel) PilotsRun(Dt);
        else if (BasinReel) BasinRun(Dt);
        else if (Lifeline) LifelineRun(Dt);
        else if (GameplayReel) FieldRun(Dt);
        else Demo(Dt);
        if (State==EPhase::Pilot) Simulate(Dt);
        return;
    }
    auto Tap=[this](FKey K){return PC->WasInputKeyJustPressed(K);};
    const bool Confirm=Tap(EKeys::Enter) || Tap(EKeys::Gamepad_FaceButton_Bottom);
    if (State==EPhase::Departure)
    {
        if (Elapsed>=15.f || Confirm)
        {
            Silence();
            State=EPhase::Pilot;
            Notice(TEXT("Evacuation complete  /  +850 credits"));
        }
        return;
    }
    if (State==EPhase::Lost)
    {
        Pilot->Pose(Dt);
        FX->WreckFire(Pilot->GetActorLocation(),Pilot->Collapse);
        if (Confirm)
        {
            ResetRig();
            Populate();
            State=EPhase::Pilot;
            Speak(TEXT("Rebuild"));
            Notice(TEXT("Emergency rebuild  /  back at base"));
        }
        return;
    }
    if (State==EPhase::Title || State==EPhase::Memory)
    {
        const bool Explore=State==EPhase::Title && WorldLife.Enabled &&
            (Tap(EKeys::F) || Tap(EKeys::Gamepad_FaceButton_Left));
        if (State==EPhase::Title && (Tap(EKeys::SpaceBar)||Tap(EKeys::Gamepad_FaceButton_Top)))
            {State=EPhase::Memory; StoryLine=0; Elapsed=FireTime=0; FX->Prelude();}
        if (State==EPhase::Memory) Memory(Dt);
        if (Confirm || Explore || (State==EPhase::Memory && Elapsed>=40.f))
        {
            State=EPhase::Pilot;
            if (Confirm) FX->SkipPrelude();
            SetOrbit(false);
            Elapsed=0;
            Silence();
            if (Explore)
            {
                ReleaseJob();
                WorldLife.Pin=0;
                Pilot->Look.Yaw=WorldLife.Stations.Location(0).Rotation().Yaw;
                Pilot->SetActorRotation(FRotator(0,Pilot->Look.Yaw,0));
                Speak(TEXT("Pilot"));
                Notice(TEXT("Rivet Yard    /    M  Basin map    /    TAB  Contracts"));
            }
            else
            {
                if (Active>=0) Speak(FString::Printf(TEXT("Job%d"),Active));
                Notice(TEXT("Kestrel 07 online    /    TAB  Dispatch"));
            }
        }
        return;
    }
    if (WorldLife.Enabled && WorldLife.Menu(*this)) return;
    if (Tap(EKeys::Tab) || Tap(EKeys::Gamepad_Special_Right))
    {
        Silence();
        Previewed=-1;
        if (State!=EPhase::Board && Active>=0)
        {
            Chapter=Active/10;
            Page=Active%10/5;
            Row=Active%5;
        }
        State=State==EPhase::Board?EPhase::Pilot:EPhase::Board;
        FX->Engine(0,0);
        FX->Chime();
    }
    if (Tap(EKeys::G) || (Tap(EKeys::Gamepad_DPad_Up) && State!=EPhase::Board) ||
        (State==EPhase::Board && Tap(EKeys::Gamepad_FaceButton_Left))) Upgrade();
    if (CoreClear() && !Wave && Active<0 && (Tap(EKeys::N) ||
        (State==EPhase::Board && Tap(EKeys::Gamepad_RightShoulder))))
    {
        ++Book->Cycle;
        Book->Evacuated=false;
        Book->SignedOff=Book->Recovered=Book->Operations=0;
        ResetRig(); Populate(); Select(0); Save();
    }
    if (State==EPhase::Board)
    {
        const int32 Before=Chapter*10+Page*5+Row;
        const bool Next=Tap(EKeys::Right) || Tap(EKeys::Gamepad_DPad_Right);
        const bool Back=Tap(EKeys::Left) || Tap(EKeys::Gamepad_DPad_Left);
        if (Next || Back) { Chapter=(Chapter+(Next?1:3))%4; Page=Row=0; }
        if (Tap(EKeys::Z) || Tap(EKeys::Gamepad_LeftShoulder)) { Page=1-Page; Row=0; }
        const int Count=5;
        if (Tap(EKeys::Up) || Tap(EKeys::Gamepad_DPad_Up)) Row=(Row+Count-1)%Count;
        if (Tap(EKeys::Down) || Tap(EKeys::Gamepad_DPad_Down)) Row=(Row+1)%Count;
        const int32 Highlight=Chapter*10+Page*5+Row;
        if (Before!=Highlight) {Silence(); Previewed=-1;}
        if (Tap(EKeys::V) || Tap(EKeys::Gamepad_RightThumbstick))
        {
            Speak(FString::Printf(TEXT("Job%d"),Highlight),false);
            Previewed=Highlight;
        }
        if (Tap(EKeys::B) || Tap(EKeys::Gamepad_FaceButton_Top)) Equip((Book->Fit+1)%4);
        if (Tap(EKeys::BackSpace) || Tap(EKeys::Gamepad_FaceButton_Right))
        {
            ReleaseJob();
            Silence();
            Previewed=-1;
            State=EPhase::Pilot;
            return;
        }
        if (Confirm) {Select(Highlight);return;}
        int32 I=0;
        for (FKey Key : {EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,
                         EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero})
        {
            if (Tap(Key)) Select(Chapter*10+I);
            ++I;
        }
        return;
    }
    Simulate(Dt);
}

void AAshfallMode::Simulate(float Dt)
{
    if (HitStop>0)
    {
        HitStop=FMath::Max(0.f,HitStop-Dt);
        Dt*=.18f;
    }
    Pilot->LoadRack(Book->Parts);
    Drive(Dt);
    Raiders(Dt);
    Fly(Dt);
    Furnace(Dt);
    if (BridgeTime>=0 && BridgeTime<5)
    {
        for (int I=0;I<2;++I)
        {
            const float Fall=3.8f+I*.45f;
            if (BridgeTime<Fall && BridgeTime+Dt>=Fall)
            {
                const FVector Ground(I ? 181800:171500,34100,750);
                FX->Blast(Ground,3.2f);
                FX->Step(Ground);
                Pilot->Shake=FMath::Max(Pilot->Shake,1.1f*float(1.-FMath::Min(1.,FVector::Dist(Pilot->Center(),Ground)/42000.)));
            }
        }
        BridgeTime+=Dt;
    }
    Near=-1;
    double Best=1450;
    for (int I=0;I<SalvageField.Num();++I)
    {
        const double D=FVector::Distance(SalvageField[I].Where,Pilot->GetActorLocation());
        if (D<Best) {Near=I;Best=D;}
    }
    if (PC->WasInputKeyJustPressed(EKeys::E) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Right) ||
        ((Automated || GameplayReel) && Near>=0)) Salvage();
    // Contract hazards can deal lethal damage too.
    if (Pilot->HP>0) Contracts(Dt);
    if (WorldLife.Enabled && State==EPhase::Pilot && Pilot->HP>0 && !Wave)
        WorldLife.Tick(*this,Dt);
    if (Pilot->HP<=0)
    {
        FX->Engine(0,0);
        Silence();
        State=EPhase::Lost;
        Elapsed=0;
        return;
    }
}
