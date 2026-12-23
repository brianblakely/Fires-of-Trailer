#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SaveGame.h"
#include "DrifterMotion.h"
#include "Pause.h"
#include "Operations.h"
#include "WorldLife.h"
#include "Ashfall.generated.h"

class ABarrage;
class UStaticMeshComponent;
class UCapsuleComponent;

UCLASS()
class URigLog : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Parts = 0;
    UPROPERTY() int32 Credits = 0;
    UPROPERTY() int32 Tier = 0;
    UPROPERTY() int32 SignedOff = 0;
    // Separate mask preserves the original save slots and their job indices.
    UPROPERTY() int32 Operations = 0;
    UPROPERTY() bool Captions = true;
    UPROPERTY() float VoiceLevel = 1.f;
    UPROPERTY() int32 Recovered = 0;
    UPROPERTY() int32 Cycle = 1;
    UPROPERTY() bool Evacuated = false;
    UPROPERTY() int32 Fit = 0;
    UPROPERTY() float Sensitivity=1.f;
    UPROPERTY() bool InvertY=false;
    // The basin survives a new mercenary tour. Old logs acquire the initial
    // ownership table when they first deploy.
    UPROPERTY() TArray<int32> Claims;
    UPROPERTY() float RoadTime=0;
    UPROPERTY() float BypassTime=0;
    UPROPERTY() float WarClock=35;
    UPROPERTY() int32 WarTurn=0;
    UPROPERTY() int32 Assault=-1;
    UPROPERTY() float Support=0;
    UPROPERTY() TArray<float> BattleHP;
    UPROPERTY() int32 Heat=0;
    UPROPERTY() int32 Rescues=0;
    UPROPERTY() int32 Hunters=0;
    UPROPERTY() int32 Mods=0;
    UPROPERTY() int32 Scrap=0;
    UPROPERTY() int32 RescueTurn=0;
    UPROPERTY() float SignalClock=22;
    UPROPERTY() float PursuitClock=12;
    UPROPERTY() float SupplyClock=150;
    UPROPERTY() int32 Purchases=0;
    UPROPERTY() int32 Traded=0;
    UPROPERTY() int32 PoserDefeatedCycle=0;
    UPROPERTY() TArray<FName> Heard;
};

UCLASS()
class ADrifter : public APawn
{
    GENERATED_BODY()
public:
    ADrifter();
    virtual void CalcCamera(float DeltaSeconds, FMinimalViewInfo& View) override;
    virtual void BeginPlay() override;
    void FinishPaint(bool Hostile, bool Ace);
    void BuildKit(int32 Style);
    void LoadRack(int32 Parts);
    void MoveRig(float Dt, FVector Desired, bool Lift, bool Slide);
    void Pose(float Dt);
    void Wreck();
    FVector Muzzle() const;
    FVector Pod() const;
    FVector Center() const { return GetActorLocation()+FVector(0,0,120); }
    UPROPERTY() TObjectPtr<UCapsuleComponent> Hull;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Optic;
    UPROPERTY() TObjectPtr<class UPointLightComponent> Beacon;
    UPROPERTY() TMap<FName,TObjectPtr<UStaticMeshComponent>> Bones;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Kit;
    UPROPERTY() TArray<TObjectPtr<class UProceduralMeshComponent>> Struts;
    UPROPERTY() TArray<TObjectPtr<class UProceduralMeshComponent>> Optics;
    void BuildOptics();
    void PoseOptics(float Dt,float Power);
    FDrifterFoot Pads[4];
    float Crawl=0, FloatMode=0;
    void PoseStruts(float Dt);
    float Capacitor=0, Discharge=0;
    FDrifterMotion Motion;
    float Evade=0, EvadeSign=0, EvadeCool=0, Knee=0, Wind=0, ImpactPower=0, Pivot=0;
    FVector Juke=FVector::ZeroVector;
    int32 Fit=0, Packed=-1;
    int32 CannonSide=1;
    float KneeLock=0, Parry=0, Chain=0, DodgeWindow=0;
    UPROPERTY() TObjectPtr<class AAshfallMode> Field;
    FVector Drift = FVector::ZeroVector, Anchor = FVector::ZeroVector;
    FRotator Look = FRotator(-8.,6.5,0.);
    float HP=100, MaxHP=100, Energy=100, Heat=0, Walk=0, Amount=0;
    float Kick=0, Shake=0, Hit=0, Pulse=0, Stun=0, LiftTime=0;
    float Gun=0, Launch=0, Dash=0, Pile=0, Think=0, Roll=0, Lens=77;
    float Vertical=0, LastStep=0;
    float Collapse=0, Landing=0, Stride=0, RollRate=0, Brake=0, Gather=0;
    float Skid=0, Air=0, Brace=0, Lean=0;
    FVector PlantL=FVector::ZeroVector, PlantR=FVector::ZeroVector, ImpactDir=FVector::BackwardVector;
    FVector Fragments[2] = {};
    int32 Site=-1, Serial=0, Burst=0;
    bool Ground=false, Boost=false, Guard=false, Cockpit=false, Ace=false, Jammed=false, Aggro=false;
};

struct FJob
{
    FString Name, Area, Brief;
    FVector At;
    int32 Pay;
};
struct FSalvage
{
    FVector Where;
    AActor* Prop;
    int32 ID;
};
struct FShell
{
    FVector Pos, Velocity;
    ADrifter* Source;
    ADrifter* Target;
    float Life;
    bool Missile;
};

enum class EPhase { Title, Memory, Pilot, Board, Lost, Departure, Basin, Contact };

UCLASS()
class AAshfallMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AAshfallMode();
    virtual void StartPlay() override;
    virtual void Tick(float Delta) override;
    void Populate();
    void Simulate(float Dt);
    void Drive(float Dt);
    void Raiders(float Dt);
    void Fly(float Dt);
    void Furnace(float Dt);
    void Lance(ADrifter& Rig,ADrifter* Target,bool Fire,float Dt);
    void SplitBridge();
    void BeginCrossing();
    void EndCrossing();
    bool Crossing(float Dt);
    void LastLift(float Dt);
    void Equip(int32 Style);
    bool Expedition(float Dt);
    void HitTank(AActor* Tank, float Damage);
    void BlastTank(FVector Origin,float Damage);
    FVector TargetPoint(int32 Index) const;
    void PopulateFrontier();
    void BeginEvade(ADrifter& Unit,FVector Direction);
    void Strike(ADrifter& Unit,bool Electric);
    void Combat(ADrifter* Rig, ADrifter* Target, bool Rocket);
    void Damage(ADrifter* Rig, float Power, FVector From);
    void Drop(FVector At, int32 ID);
    void Salvage();
    void Contracts(float Dt);
    void Select(int32 Job);
    bool Paid(int32 Job) const;
    void SetPaid(int32 Job);
    bool Available(int32 Job) const;
    void ReleaseJob();
    FOperations Ops;
    FWorldLife WorldLife;
    int32 Chapter=0;
    FString Contact(int32 Job) const;
    void LoadDialogue();
    TMap<FString,TPair<FString,FString>> Script;
    FString Speaker, Subtitle;
    bool Radio=false;
    void Speak(FString Clip,bool OverRadio=true);
    // Replies belong only to the current transmission. A new call cancels them.
    void ContinueWith(FString Cue);
    TArray<FString> Replies;
    FString CurrentCue;
    void Silence();
    void Dialogue(float Dt);
    void FieldCall();
    float LineLeft=0, CallCooldown=0;
    int32 StoryLine=0, Previewed=-1;
    bool Called=false;
    void Upgrade();
    void Save();
    void ResetRig();
    void Notice(FString Text, bool Good=true);
    ADrifter* Acquire(FVector Origin, FVector Axis, float Cone) const;
    bool Blocked(FVector A,FVector B) const;
    FString Objective() const;
    FVector Destination() const;
    int32 Remaining(int32 Index) const;
    void Camera(FMinimalViewInfo& View);
    void Memory(float Dt);
    void SetOrbit(bool Show);
    void Demo(float Dt);
    void FieldRun(float Dt);
    void LifelineRun(float Dt);
    void BasinRun(float Dt);
    void PilotsRun(float Dt);
    bool PilotsReel=false;
    bool BasinReel=false;
    bool Lifeline=false;
    float HoldTime=0;
    bool GameplayReel=false;
    TArray<FKey> RunKeys;
    float RunForward=0, RunSide=0;
    void FlightTest();
    void BasinTest();

    UPROPERTY() TObjectPtr<ADrifter> Pilot;
    UPROPERTY() TObjectPtr<ADrifter> Lock;
    UPROPERTY() TObjectPtr<ADrifter> Pinned;
    UPROPERTY() TObjectPtr<ABarrage> FX;
    UPROPERTY() TObjectPtr<class AConvoy> Convoy;
    UPROPERTY() TObjectPtr<class ARuins> Ruins;
    UPROPERTY() TObjectPtr<URigLog> Book;
    UPROPERTY() TObjectPtr<APlayerController> PC;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Corona;
    UPROPERTY() TObjectPtr<AActor> Orbit;
    UPROPERTY() TObjectPtr<class UExponentialHeightFogComponent> Weather;
    float Atmosphere=-1;
    UPROPERTY() TArray<TObjectPtr<ADrifter>> Band;
    UPROPERTY() TArray<TObjectPtr<ADrifter>> Haulers;
    UPROPERTY() TArray<TObjectPtr<AActor>> Tanks;
    UPROPERTY() TArray<TObjectPtr<AActor>> Beacons;
    TArray<float> Integrity;
    int32 Cracked=0;
    TArray<FJob> Jobs;
    TArray<FSalvage> SalvageField;
    TArray<FShell> Rounds;
    int32 Active=0, Near=-1, Volley=0, Frame=0;
    float Clock=0, Elapsed=0, Progress=0, Toast=0, FocusHit=0, FireTime=0, Scan=0;
    int32 FilmRate=30;
    // Shot cues were authored on a 30-frame timeline. Subframes simulate normally.
    int32 Cue() const { return FilmRate==30 ? Frame : Frame%2 ? (Frame+1)/2 : -1; }
    float DemoTime=0;
    float Rupture=-1, HitStop=0;
    float BridgeTime=-1;
    int32 Ambush=0;
    static constexpr int32 ReelLength=107;
    int32 Broken=0;
    int32 Wave=0;
    int32 Page=0, Stage=0, Row=0;
    float MeleeBuffer=0, Occluded=0;
    static constexpr int32 DepotJobs=31;
    bool CoreClear() const {return (Book->SignedOff&DepotJobs)==DepotJobs;}
    bool InFrontier() const {return Active>=5 && Active<10;}
    float Reinforcements=0;
    bool Cargo=false, Capture=false, Automated=false, Clean=false, GoodToast=true, Verify=false;
    EPhase State=EPhase::Title;
    FPauseMenu PauseUI;
    FString Message;
    FVector Sight, Ray;
};

UCLASS()
class AVisor : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:
    void Type(FString S, float X,float Y,float Height,FLinearColor C,float Align=0, bool Mono=false);
    void Box(float X,float Y,float W,float H,FLinearColor C);
    void Line(float X,float Y,float XX,float YY,FLinearColor C,float Thickness=1);
    void Ring(float X,float Y,float R,FLinearColor C,float From=0,float To=360,float Thickness=1);
    void Diamond(float X,float Y,float R,FLinearColor C);
    void Board();
    void Basin();
    void Contact();
    void WorldOverlay();
    void PauseView();
    void Overlay();
    void Radar();
    void Story();
    UPROPERTY() TObjectPtr<UFont> MonoFont;
    AAshfallMode* Field=nullptr;
    float Scale=1, W=1600,H=900;
};
