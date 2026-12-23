#include "Barrage.h"

#include "Foundry.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Scene.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"
#include "Sound/SoundWaveProcedural.h"

namespace BarrageFX
{
constexpr int32 SampleRate = 24000;

enum ECue { Rifle, Detonation, Shrapnel, Deflect, Launch, Capacitor, Stomp, PileDriver, Acquired, Fault, CueCount };

// The procedural wave is a streaming buffer. Every voice, including the UI
// and engine idle, plays material from the ElevenLabs MCP bank.
struct FVoice
{
    ECue Cue;
    float Cursor, Speed, Left, Right;
};

struct FMix
{
    TArray<float> Samples[CueCount];
    TArray<FVoice> Voices;
    TArray<int16> Stereo;
    TUniquePtr<FArchive> Capture;
    double FractionalFrames = 0;
    FRandomStream PitchVariation{7535};
    float Motor=0, Rush=0, IdleHead=0;
    float Drive = 0, Boost = 0;
    TArray<int16> Storm, Turbine, Score, Intro;
    int32 MusicHead=0, AirHead=0, WindHead=0;
    int32 IntroHead=-1;
    float IntroLevel=0;
    bool Returning=false, Skipping=false;
    float Duck=0;
    TArray<int16> Speech, Tail;
    int32 Spoken=0, Fade=0;
    float Comms=0, Level=1, TargetLevel=1;
    FVector Ear = FVector::ZeroVector, Right = FVector::RightVector;

    static void LoadPCM(const TCHAR* Name,TArray<int16>& PCM)
    {
        TArray<uint8> Bytes;
        const FString Path=FPaths::ProjectContentDir()/TEXT("Mix")/(FString(Name)+TEXT(".pcm"));
        if (!FFileHelper::LoadFileToArray(Bytes,*Path) || Bytes.Num()<16)
        {
            UE_LOG(LogTemp,Error,TEXT("Missing sample: %s"),*Path);
            return;
        }
        PCM.SetNumUninitialized(Bytes.Num()/2);
        FMemory::Memcpy(PCM.GetData(),Bytes.GetData(),PCM.Num()*2);
    }

    void LoadBank()
    {
        LoadPCM(TEXT("Storm"),Storm);
        LoadPCM(TEXT("Afterburner"),Turbine);
        LoadPCM(TEXT("Score"),Score);
        LoadPCM(TEXT("Prelude"),Intro);
        const TCHAR* Masters[]={TEXT("Rifle"),TEXT("Detonation"),TEXT("Shrapnel"),TEXT("Deflect"),
            TEXT("Launch"),TEXT("Capacitor"),TEXT("Stomp"),TEXT("Hammer"),TEXT("Acquired"),TEXT("Fault")};
        constexpr float Gain[]={1.56f,1.37f,1.48f,2.5f,.95f,1.23f,1.61f,2.27f,1.55f,1.23f};
        static_assert(UE_ARRAY_COUNT(Masters)==CueCount && UE_ARRAY_COUNT(Gain)==CueCount);
        for (int32 Id=0; Id<CueCount; ++Id)
        {
            TArray<int16> Recorded;
            LoadPCM(Masters[Id],Recorded);
            auto& Bank=Samples[Id];
            Bank.SetNumUninitialized(Recorded.Num());
            for (int32 I=0;I<Recorded.Num();++I)
            {
                const float Edge=FMath::Min(1.f,FMath::Min(I/18.f,(Recorded.Num()-I)/340.f));
                Bank[I]=Edge*Recorded[I]*(Gain[Id]/32768.f);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Ashfall | ElevenLabs bank: %d music frames, %d turbine, %d wind"),
            Score.Num()/2,Turbine.Num(),Storm.Num());
    }

    void Trigger(ECue Cue, FVector Position, float Volume)
    {
        if (Samples[Cue].Num()<2) return;
        const FVector Relative = Position - Ear;
        float Gain = Volume / (1.f + Relative.SizeSquared() / (16500.f * 16500.f));
        if (Cue==Detonation)
        {
            // Keep the leading edge when several fuel cells rupture together.
            // Fade existing tails and leave room for metal and shield transients.
            int32 Recent=0;
            for (auto& Other:Voices) if (Other.Cue==Detonation)
            {
                if (Other.Cursor<.48f*SampleRate) ++Recent;
                if (Other.Cursor>.2f*SampleRate)
                {
                    Other.Left*=.83f;
                    Other.Right*=.83f;
                }
            }
            Gain*=.91f/FMath::Sqrt(1.f+.76f*Recent);
        }
        if (Gain < .005f) return;
        if (Cue==Detonation || Cue==PileDriver) Duck=FMath::Max(Duck,FMath::Min(1.f,Gain*1.4f));
        const float Pan = FVector::DotProduct(Relative.GetSafeNormal(), Right) * .68f;
        if (Voices.Num() >= 32)
        {
            int32 Weakest = 0;
            auto Weight = [this](const FVoice& V) {
                return (V.Left + V.Right) * (1.f - V.Cursor / Samples[V.Cue].Num());
            };
            for (int32 I = 1; I < Voices.Num(); ++I)
                if (Weight(Voices[I]) < Weight(Voices[Weakest])) Weakest = I;
            if (Gain * 2 < Weight(Voices[Weakest])) return;
            Voices.RemoveAtSwap(Weakest, 1, EAllowShrinking::No);
        }
        Voices.Add(FVoice{Cue, 0, Cue >= Acquired ? 1.f : PitchVariation.FRandRange(.84f, 1.02f),
            Gain * (1.f - Pan), Gain * (1.f + Pan)});
    }

    void Fill(USoundWaveProcedural* Wave)
    {
        constexpr int32 TargetFrames = 2048;
        const int32 Count = TargetFrames - Wave->GetAvailableAudioByteCount() / 4;
        if (Count < 256) return;
        Render(Count);
        Wave->QueueAudio(reinterpret_cast<const uint8*>(Stereo.GetData()), Stereo.Num() * sizeof(int16));
    }

    // Offline capture uses game time even with the audio device disabled. Keep
    // the fractional remainder for rates that do not divide 24 kHz exactly.
    void WriteFrame(float DeltaSeconds)
    {
        FractionalFrames += double(DeltaSeconds) * SampleRate;
        const int32 Count = FMath::RoundToInt(FractionalFrames);
        if (Count <= 0) return;
        FractionalFrames -= Count;
        Render(Count);
        Capture->Serialize(Stereo.GetData(), Stereo.Num() * sizeof(int16));
    }

    void Render(int32 Count)
    {
        Stereo.SetNumUninitialized(Count * 2, EAllowShrinking::No);
        for (int32 Frame = 0; Frame < Count; ++Frame)
        {
            Motor += .00036f * (Drive - Motor);
            Rush += .0013f * (Boost - Rush);
            // Loop real ambience and use a slower, independently advancing
            // copy of the same afterburner recording for low drivetrain load.
            auto Loop=[](const TArray<int16>& PCM,int32 I)
            {
                const int32 N=PCM.Num();
                if (N<2) return 0.f;
                const int32 Seam=FMath::Min(1200,N/4);
                const float Value=PCM[I]/32768.f;
                if (I<N-Seam || !Seam) return Value;
                const int32 A=I-(N-Seam);
                return FMath::Lerp(Value,PCM[A]/32768.f,float(A)/Seam);
            };
            auto Cycle=[&Loop](const TArray<int16>& PCM,int32& I)
            {
                if (PCM.Num()<2) return 0.f;
                const float Value=Loop(PCM,I);
                if (++I==PCM.Num()) I=FMath::Min(1200,PCM.Num()/4);
                return Value;
            };
            float Idle=0;
            if (Turbine.Num()>1)
            {
                const int32 A=int32(IdleHead);
                Idle=FMath::Lerp(Loop(Turbine,A),Loop(Turbine,(A+1)%Turbine.Num()),IdleHead-A);
                IdleHead+=.41f+.29f*Motor;
                if (IdleHead>=Turbine.Num()) IdleHead=FMath::Min(1200,Turbine.Num()/4);
            }
            const float Bed=.65f*Cycle(Storm,WindHead)+.63f*Rush*Cycle(Turbine,AirHead)
                +(.055f+.12f*Motor)*Idle;
            float L=Bed,R=Bed;
            Duck=FMath::Max(0.f,Duck-.00007f);
            // Crossfade the intro into a fresh downbeat of the main cue. Keep
            // the same sample clock for device playback and frame capture.
            const float MusicGain=(.62f-.29f*Duck)/32768.f;
            if (IntroHead>=0 && IntroHead+1<Intro.Num())
            {
                constexpr int32 Blend=SampleRate*3/4;
                const int32 Remaining=(Intro.Num()-IntroHead)/2;
                if (!Returning && (Skipping || Remaining<=Blend))
                {
                    Returning=true;
                    MusicHead=0;
                }
                const float Ramp=Returning ? (Skipping ? -1.f/480 : -1.f/Blend) : 1.f/1920;
                IntroLevel=FMath::Min(FMath::Clamp(IntroLevel+Ramp,0.f,1.f),float(Remaining)/Blend);
                L+=MusicGain*IntroLevel*Intro[IntroHead++];
                R+=MusicGain*IntroLevel*Intro[IntroHead++];
                if ((Returning && IntroLevel<=0) || IntroHead+1>=Intro.Num())
                {
                    IntroHead=-1;
                    IntroLevel=0;
                }
            }
            if (IntroLevel<1 && MusicHead+1<Score.Num())
            {
                L+=MusicGain*(1-IntroLevel)*Score[MusicHead++];
                R+=MusicGain*(1-IntroLevel)*Score[MusicHead++];
            }
            for (int32 V = Voices.Num() - 1; V >= 0; --V)
            {
                FVoice& Voice = Voices[V];
                const TArray<float>& Bank = Samples[Voice.Cue];
                const int32 A = int32(Voice.Cursor);
                const float Sample = FMath::Lerp(Bank[A], Bank[A + 1], Voice.Cursor - A);
                L += Sample * Voice.Left;
                R += Sample * Voice.Right;
                Voice.Cursor += Voice.Speed;
                if (Voice.Cursor >= Bank.Num() - 1)
                    Voices.RemoveAtSwap(V, 1, EAllowShrinking::No);
            }
            // One centre channel. Duck effects and music together; open over
            // 12 ms, release slowly so a short breath doesn't pump the bed.
            const bool Talking=Spoken<Speech.Num();
            Level+=(TargetLevel-Level)*.003f;
            const float Depth=Talking ? FMath::Min(1.f,Level*3.f) : 0.f;
            Comms+=(Depth-Comms)*(Depth>Comms?.0035f:.00017f);
            float Mono=0;
            if (Fade<Tail.Num()) { Mono=Tail[Fade]*(1.f-float(Fade)/Tail.Num()); ++Fade; }
            if (Talking)
            {
                Mono+=Speech[Spoken]*FMath::Min(1.f,FMath::Min(Spoken,Speech.Num()-Spoken)/100.f);
                ++Spoken;
            }
            L=L*(1.f-.69f*Comms)+Mono*Level*(1.88f/32768.f);
            R=R*(1.f-.69f*Comms)+Mono*Level*(1.88f/32768.f);
            auto Limit = [](float S) { return int16(28200.f * FMath::Tanh(.735f*S)); };
            Stereo[Frame * 2] = Limit(L);
            Stereo[Frame * 2 + 1] = Limit(R);
        }
    }
};

// All geometry uses a 100 cm base mesh. Each look owns one draw batch shared by
// all weapons and actors. No actors, components or materials are created per hit.
enum ELook
{
    Snow, Mist, Ash, Char, Flame, Radiance, Arc, Ion, Spark, Red, Bolt, Shard, Field,
    Sleet, Spindrift, Rust, Flare, Incandescent, Cinder, Slag, Haze,
    Plasma, Steam, Powder, Vortex, VaporTrail, Mantle, Stream, Combustion,
    Reaction, Soot, BeamCore, Halo, Glint, Carbon, LookCount
};

struct FBatch
{
    UInstancedStaticMeshComponent* Component = nullptr;
    TArray<FTransform> Frame;
    int32 Previous = 0;

    void Submit(FVector At, FVector Size, FQuat Rotation = FQuat::Identity)
    {
        if (Frame.Num() < 4200)
            Frame.Emplace(Rotation, At, Size * .01);
    }

    void Flush()
    {
        const int32 Active = Frame.Num();
        if (!Active && !Previous) return;
        const int32 Existing = Component->GetInstanceCount();
        if (Existing < Active)
        {
            TArray<FTransform> Added(Frame.GetData() + Existing, Active - Existing);
            Component->AddInstances(Added, false, true, false);
        }
        // Park only the instances that became inactive on this tick.
        while (Frame.Num() < Previous)
            Frame.Emplace(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
        if (Existing > 0)
        {
            const TArrayView<const FTransform> Updated(Frame.GetData(), FMath::Min(Existing, Frame.Num()));
            Component->BatchUpdateInstancesTransforms(0, Updated, true, true, true);
        }
        Frame.Reset();
        Previous = Active;
    }
};

struct FFlash
{
    UPointLightComponent* Light = nullptr;
    float Left = 0.f, Duration = 0.f, Candela = 0.f;
    bool Sustained = false;
};

struct FSprite
{
    FVector P, V;
    float Diameter, Life, Drag, Gravity, Age;
    ELook Look;
    float Seed;
};

struct FStreak
{
    FVector A, B;
    float Width, Life, Age;
    ELook Look;
};

struct FRipple
{
    FVector At;
    float Radius, Age;
    bool Electric;
};

struct FEruption
{
    FVector At;
    float Scale, Age, Phase;
};

struct FFireFront
{
    FVector Origin, Travel;
    float HalfWidth, Age, Phase;
    int32 Stage;
};

struct FBeamShot
{
    FVector From, To;
    float Age;
    bool Shielded;
};

struct FInduction
{
    FVector At;
    float LastSeen, Strength;
};

struct FFieldHit
{
    FVector Point, Normal;
    float Age;
};

struct FFlake
{
    FVector P;
    float Size;
};

bool InFurnace(FVector Position)
{
    return Position.X >= 46500 && Position.X <= 83200 && FMath::Abs(Position.Y + 56000) < 7700;
}
} // namespace BarrageFX

struct FBarrageState
{
    BarrageFX::FBatch Layers[BarrageFX::LookCount];
    BarrageFX::FFlash Lights[12];
    BarrageFX::FMix Mix;
    FRandomStream RNG{68123};
    TArray<BarrageFX::FSprite> Sprites;
    TArray<BarrageFX::FStreak> Lines;
    TArray<BarrageFX::FRipple> Waves;
    TArray<BarrageFX::FEruption> Eruptions;
    TArray<BarrageFX::FFireFront> Fronts;
    TArray<BarrageFX::FBeamShot> Shots;
    TArray<BarrageFX::FInduction> Charging;
    TArray<BarrageFX::FFieldHit> Splashes;
    TArray<BarrageFX::FFlake> Flakes;
    FVector Camera = FVector::ZeroVector;
    FVector Sight = FVector::ForwardVector;
    float Clock = 0.f;
    float Range(float A, float B) { return RNG.FRandRange(A, B); }

    int32 Emissions(float Hz, float Dt)
    {
        return FMath::FloorToInt(Hz * FMath::Min(.061f, Dt) + RNG.FRand());
    }

    void Setup(ABarrage* Actor)
    {
        using namespace BarrageFX;
        UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        auto* Caustic = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/M_Ion.M_Ion"));
        auto* Fuel = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/M_Cinder.M_Cinder"));
        auto Batch = [&](ELook Look, UStaticMesh* Shape, FLinearColor Hue, float Glow, float Opacity, int Order,
                         UMaterialInterface* Master=nullptr, float Phase=0.f)
        {
            auto* C = NewObject<UInstancedStaticMeshComponent>(Actor);
            Layers[Look].Component = C;
            C->SetMobility(EComponentMobility::Movable);
            C->SetStaticMesh(Shape);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetGenerateOverlapEvents(false);
            C->SetCanEverAffectNavigation(false);
            C->SetCastShadow(false);
            C->SetVisibleInRayTracing(false);
            C->SetReceivesDecals(false);
            C->SetAffectDistanceFieldLighting(false);
            C->SetAffectDynamicIndirectLighting(false);
            C->SetTranslucentSortPriority(Order);
            auto* Mat = Master ? UMaterialInstanceDynamic::Create(Master,Actor)
                               : Foundry::Surface(Actor,Hue,.64f,.59f,Glow,Opacity);
            if (Master)
            {
                Mat->SetScalarParameterValue(TEXT("Glow"),Glow);
                Mat->SetScalarParameterValue(TEXT("Opacity"),Opacity);
                Mat->SetScalarParameterValue(Master==Caustic ? TEXT("Phase") : TEXT("Burn"),Phase);
            }
            else
            {
                if (Shape == Ball) Mat->SetScalarParameterValue(TEXT("Feather"), 1.f);
                if (Look == Flame || Look == Radiance || Look == Rust)
                    Mat->SetScalarParameterValue(TEXT("Plasma"), 1.f);
                if (Look == Shard) Mat->SetScalarParameterValue(TEXT("Snow"), 0.f);
            }
            C->SetMaterial(0, Mat);
            C->SetupAttachment(Actor->GetRootComponent());
            C->RegisterComponent();
        };
        Batch(Snow, Cube, {.75f,.87f,1}, 1.4f, .68f, 7);
        Batch(Sleet, Cube, {.57f,.68f,.76f}, 1.15f, .41f, 7);
        Batch(Spindrift, Ball, {.53f,.63f,.77f}, 1, .13f, 0);
        Batch(Mist, Ball, {.49f,.58f,.69f}, 1, .30f, 0);
        Batch(Steam, Ball, {.58f,.66f,.74f}, 1, .46f, 3);
        Batch(Powder, Ball, {.57f,.68f,.83f}, 1, .094f, 0);
        Batch(Vortex, Ball, {.23f,.72f,.88f}, 2.3f, .33f, 3);
        Batch(VaporTrail, Ball, {.19f,.26f,.31f}, 1, .34f, 3);
        Batch(Ash, Ball, {.048f,.049f,.066f}, 1, .36f, 1);
        Batch(Char, Ball, {.015f,.014f,.015f}, 1, .54f, 2);
        Batch(Rust, Ball, {1,.069f,.006f}, 1.6f, .34f, 3);
        Batch(Flame, Ball, {1,.166f,.013f}, 6.9f, .59f, 4);
        Batch(Radiance, Ball, {1,.49f,.14f}, 19, .85f, 5);
        Batch(Flare, Ball, {1,.36f,.129f}, 31, .19f, 6);
        Batch(Haze, Ball, {1,.189f,.04f}, 3.5f, .12f, 4);
        Batch(Arc, Ball, {.055f,.58f,1}, 5.2f, .41f, 3);
        Batch(Ion, Ball, {.49f,.88f,1}, 22, .78f, 4);
        Batch(Plasma, Ball, {.49f,.97f,1}, 52, .64f, 6);
        Batch(Spark, Cube, {1,.33f,.035f}, 24, .94f, 6);
        Batch(Incandescent, Cube, {1,.79f,.41f}, 42, .96f, 6);
        Batch(Cinder, Cube, {1,.123f,.017f}, 7, .93f, 6);
        Batch(Slag, Cube, {1,.061f,.006f}, 3, .92f, 5);
        Batch(Red, Cube, {1,.039f,.005f}, 25, .96f, 6);
        Batch(Bolt, Cube, {.22f,.78f,1}, 36, .96f, 6);
        Batch(Shard, Cube, {.052f,.054f,.066f}, 0, 1, 0);
        Batch(Field, Ball, {.16f,.72f,1}, 1.09f, .73f, 6,Caustic);
        Batch(Mantle, Ball, {.12f,.57f,1}, .78f, .45f, 5,Caustic,2.63f);
        Batch(Stream, Ball, {.34f,.89f,1}, 1.71f, .7f, 6,Caustic,5.24f);
        Batch(Combustion, Ball, {1,.13f,.017f}, 1.f, .93f, 4,Fuel,.93f);
        Batch(Reaction, Ball, {1,.56f,.093f}, 1.5f, .85f, 5,Fuel,1.33f);
        Batch(Soot, Ball, {.32f,.064f,.01f}, .73f, .84f, 5,Fuel,.037f);
        // A thin, cold layer across the fire breaks up the hot rim where
        // unburnt carbon rolls forward. The electric field stays in front.
        Batch(Carbon, Ball, {.017f,.013f,.012f}, 1, .69f, 5);
        Batch(BeamCore, Cube, {.65f,.96f,1}, 49.f, .97f, 7);
        Batch(Halo, Ball, {.045f,.51f,1}, 9.f, .39f, 4);
        Batch(Glint, Cube, {.44f,.86f,1}, 7.f, .76f, 7);
        for (FFlash& Flash : Lights)
        {
            auto* Light = NewObject<UPointLightComponent>(Actor);
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetCastShadows(false);
            Light->SetIntensityUnits(ELightUnits::Candelas);
            Light->SetIntensity(0);
            Light->SetVolumetricScatteringIntensity(.45f);
            Light->SetupAttachment(Actor->GetRootComponent());
            Light->RegisterComponent();
            Flash.Light = Light;
        }
        Sprites.Reserve(8600);
        Flakes.Reserve(4250);
        for (int32 I = 0; I < 4250; ++I)
            Flakes.Add(FFlake{{Range(-1,1),Range(-1,1),Range(-1,1)}, Range(.6f,1.7f)});
    }

    void Glow(FVector At, bool Blue, float Power, float Radius, float Life, bool Sustained = false)
    {
        using namespace BarrageFX;
        FFlash* Target = &Lights[0];
        for (FFlash& F : Lights)
        {
            if (Sustained && F.Sustained && F.Light->GetComponentLocation().Equals(At, 1.))
            {
                Target = &F;
                break;
            }
            if (F.Light->Intensity < Target->Light->Intensity) Target = &F;
        }
        if (Target->Light->Intensity > Power && !(Sustained && Target->Sustained &&
            Target->Light->GetComponentLocation().Equals(At,1.))) return;
        Target->Sustained = Sustained;
        Target->Duration = Target->Left = Life;
        Target->Candela = Power;
        Target->Light->SetWorldLocation(At);
        Target->Light->SetLightColor(Blue ? FLinearColor(.045f,.53f,1) : FLinearColor(1,.28f,.057f));
        Target->Light->SetAttenuationRadius(Radius);
        Target->Light->SetSourceRadius(Radius * .049f);
        Target->Light->SetIntensity(Power);
    }

    void Puff(BarrageFX::ELook Look, FVector P, FVector V, float Diameter, float Life, float Drag,
              float Gravity, float Delay = 0.f)
    {
        // Leave room for close-range pressure, steam and melee effects during
        // an extended chain of furnace detonations.
        const bool Background = Look == BarrageFX::Cinder || Look == BarrageFX::Spark ||
                                Look == BarrageFX::Ash || Look == BarrageFX::Shard;
        if (Sprites.Num() < (Background ? 7400 : 8600))
            Sprites.Add(BarrageFX::FSprite{P, V, Diameter, Life, Drag, Gravity, -Delay, Look, RNG.FRand()});
    }

    void Beam(BarrageFX::ELook Look, FVector A, FVector B, float Width, float Life)
    {
        if (Lines.Num() < 1400)
            Lines.Add(BarrageFX::FStreak{A,B,Width,Life,0,Look});
    }

    void Line(BarrageFX::ELook Look, FVector A, FVector B, float Width)
    {
        const FVector Delta = B - A;
        if (Delta.SizeSquared() > .1)
            Layers[Look].Submit((A + B) * .5, {Delta.Size(), Width, Width}, Delta.ToOrientationQuat());
    }

    // Correlated trails along each fragment's ballistic arc. The seed belongs
    // to a fragment, not its slot in the pool, so a swap cannot change its spin.
    void DrawSprites(float Dt)
    {
        using namespace BarrageFX;
        for (int32 I = Lines.Num() - 1; I >= 0; --I)
        {
            FStreak& L = Lines[I];
            const float Remain = 1 - L.Age / L.Life;
            Line(L.Look, L.A, L.B, L.Width * Remain);
            L.Age += Dt;
            if (L.Age >= L.Life) Lines.RemoveAtSwap(I, 1, EAllowShrinking::No);
        }
        for (int32 I = Sprites.Num() - 1; I >= 0; --I)
        {
            FSprite& S = Sprites[I];
            if (S.Age < 0)
            {
                S.Age += Dt;
                if (S.Age < 0) continue;
                S.Age = 0;
            }
            const float Age = S.Age / S.Life, Fade = 1 - Age;
            const float Seed = S.Seed, Phase = Seed * UE_TWO_PI;
            const FVector Relative = S.P - Mix.Ear;
            const float Dist = Relative.Size();
            const float Size = S.Diameter * FMath::Min(1.f, Fade * 5);
            const bool TrailSmoke = S.Look == Shard && Seed > .68f && Age < .51f &&
                                    S.V.SizeSquared() > 750000 && Emissions(29, Dt);
            if (FVector::DotProduct(Relative,Sight) < -S.Diameter*2.4)
            {
                // Ballistics still advance behind the camera. Only skip submission.
            }
            else if (S.Look == Shard)
            {
                const FQuat Spin = FRotator(Seed*413 + S.Age*(410 + Seed*960),
                    Seed*290 + S.Age*310, S.Age*460).Quaternion();
                const double Depth = (.028 + Seed*.139)*Size;
                Layers[Shard].Submit(S.P, FVector(Size,Depth,(.15+Seed*.42)*Size), Spin);
                if (Age < .65f)
                {
                    const FVector Scar = S.P + Spin.RotateVector(FVector(0,0,(.081+Seed*.21)*Size));
                    Layers[Age < .19f ? Spark : Slag].Submit(Scar,
                        FVector(Size*(1-Age),Depth*.84,.018f*Size), Spin);
                    Line(Cinder,S.P,S.P-S.V*.029,Size*.045f);
                }
            }
            else if (S.Look == Spark || S.Look == Bolt || S.Look == Red || S.Look == Cinder)
            {
                // Keep distant tracer tips above the sub-pixel rejection threshold.
                const float Width = FMath::Max(S.Diameter, FMath::Min(12.f, Dist*.00107f))
                                  * FMath::Min(1.f, Fade*2.4f);
                const FVector Tail = S.P - S.V * (.008 + .025*Seed);
                const bool Hot = S.Look == Spark && Age < .21f;
                const ELook Tip = S.Look == Spark ? (Hot ? Incandescent : Age < .56f ? Spark : Cinder) : S.Look;
                Line(Tip, S.P, FMath::Lerp(S.P,Tail,.36), Width);
                Line(S.Look == Spark ? (Hot ? Spark : Cinder) : S.Look, FMath::Lerp(S.P,Tail,.36), Tail, Width*.53f);
                if (Seed > .94f && Age < .23f)
                    Layers[S.Look == Bolt ? Arc : Haze].Submit(S.P, FVector(Width*9));
            }
            else
            {
                const bool Smoke = S.Look == Mist || S.Look == Ash || S.Look == Char || S.Look == Carbon ||
                                   S.Look == Spindrift || S.Look == Steam || S.Look == VaporTrail;
                const double Rise = FMath::Sin(Phase + Clock * 2.93f);
                if (Smoke)
                {
                    // Turbulent crosswind takes over as the blast loses momentum.
                    S.V.Y -= (270. + 162.*Rise + .29*S.V.Y) * Dt;
                    S.V.X += (107. + 189.*FMath::Cos(Phase*2 + Clock*2.1f)) * Dt;
                    const float D = S.Diameter * (.28f + 1.14f*Age) * FMath::Min(1.f,Fade*2.55f);
                    const bool Shear = S.Look == Steam || S.Look == VaporTrail;
                    const FVector Width = S.Look == Spindrift ? FVector(2.7,1.08,.29)
                        : Shear ? FVector(1.61 + .87*Fade,.76 + Seed*.49,.42+.23*Rise)
                        : FVector(1.35+.65*Seed,.79+.21*Rise,1.02+.39*Seed);
                    FQuat Drift = FRotator(0,-67 + 14*Rise,0).Quaternion();
                    if (Shear)
                        Drift=S.V.ToOrientationQuat()*FQuat(FVector::ForwardVector,Phase+S.Age*1.29);
                    else if (S.Look != Spindrift)
                        Drift = FRotator(Seed*390+42*S.Age, Phase*67+24*S.Age, 13*Rise).Quaternion();
                    const ELook Vapor = S.Look == Char && Age > .67f ? Ash : S.Look;
                    if (Dist > .31f*D) Layers[Vapor].Submit(S.P, Width*D, Drift);
                }
                else
                {
                    const double Heat = .83 + .17*FMath::Sin(Clock*39.f + Phase);
                    const double Radius = S.Diameter * (.61 + 2.4*Age) * Fade;
                    const FVector Axis = S.V.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
                    const double Stretch = 1 + FMath::Min(2.75, S.V.Size()*.00069);
                    const FQuat Turn = Axis.ToOrientationQuat() * FQuat(FVector::ForwardVector,Phase+Clock*1.65);
                    const FVector Shape = FVector(Stretch, .72 + .33*Seed, Heat)*Radius;
                    ELook Skin = S.Look;
                    if (Skin == Radiance && Age > .49f) Skin = Flame;
                    if (Skin == Flame && Age > .72f) Skin = Rust;
                    Layers[Skin].Submit(S.P, Shape, Turn);
                }
            }
            S.Age += Dt;
            S.V *= FMath::Exp(-Dt*S.Drag);
            S.V.Z -= S.Gravity * Dt;
            S.P += S.V * Dt;
            if (S.P.Z < 3 && S.V.Z < 0 && S.Gravity > 0)
            {
                S.P.Z = 3;
                S.V.Z *= -.44f;
                S.V *= .69f;
            }
            if (S.Age >= S.Life)
                Sprites.RemoveAtSwap(I, 1, EAllowShrinking::No);
            else if (TrailSmoke)
            {
                // Puff can grow Sprites and invalidate S. All reads precede it.
                Puff(Ash,S.P,-S.V*.056,S.Diameter*2.15f,.87f,1.6f,-102);
            }
        }
    }

    void FlashCone(FVector From, FVector Axis, float Scale)
    {
        using namespace BarrageFX;
        const FQuat Aim = Axis.ToOrientationQuat();
        const float D = 124*Scale;
        Layers[Flare].Submit(From + Axis*D*.91, FVector(4.2*D,1.91*D,1.62*D),Aim);
        Layers[Haze].Submit(From + Axis*D, FVector(5.3*D,3*D,3*D),Aim);
        for (int I=0;I<9;++I)
        {
            const float Angle = I*UE_TWO_PI/9 + Range(-.21f,.21f);
            const FVector Radial = Aim.RotateVector(FVector(0,FMath::Cos(Angle),FMath::Sin(Angle)));
            const FVector V = (Axis*Range(.4f,1.8f)+Radial*Range(.17f,1.14f))*Scale;
            Puff(I % 3 ? Flame : Radiance, From + V*73, V*Range(2200,4100), Range(38,101)*Scale,
                Range(.065f,.145f), 6, 0);
            Puff(I%2 ? Ash : Mist, From + V*68, V*Range(510,1330), Range(96,231)*Scale,
                Range(.48f,1.1f), 3,-175);
        }
    }

    // Subdivide a discharge along a stable, shifting path. Only the hottest
    // portions spark into branches. Keep the branches open ended.
    void Discharge(FVector A, FVector B, float Width, float Phase)
    {
        using namespace BarrageFX;
        const FVector D = B-A;
        const float Length = D.Size();
        if (Length<1) return;
        const FQuat Q = D.ToOrientationQuat();
        FVector P = A;
        for (int32 I=1;I<=13;++I)
        {
            const float T = I/13.f;
            const float K = Phase + I*2.13f;
            const float F = FMath::Sin(T*UE_PI);
            const FVector Offset = Q.RotateVector(FVector(0,
                .071*FMath::Sin(K*1.76f) + .053*FMath::Cos(K*3.6f),
                .091*FMath::Cos(K*1.27f) + .072*FMath::Sin(K*3.81f)));
            const FVector Next = A + D*T + Offset*(F*Length);
            const float W = Width*(1.f-.74f*T);
            Line(Bolt,P,Next,W);
            if (I%4==1 && F>.3f)
            {
                const FVector Fork = Next + (Offset*1.03 + D*(.079/Length))*Length;
                const FVector End = Fork + Offset*Length*1.56 + D*.13;
                Line(Bolt,Next,Fork,W*.56f);
                Line(Bolt,Fork,End,W*.27f);
                Layers[Arc].Submit(Next,FVector(W*19,W*9,W*12),Q);
            }
            P = Next;
        }
    }

    void DrawRipples(float Dt)
    {
        using namespace BarrageFX;
        for (int32 I=Waves.Num()-1; I>=0; --I)
        {
            FRipple& W = Waves[I];
            const float Life = W.Electric ? .34f : .48f;
            const float T = W.Age/Life;
            const float R = W.Radius*(1.f-.84f*FMath::Square(1.f-T));
            if (W.Electric)
            {
                // A capacitor strikes outwards through conductive dust.
                for (int K=0;K<6;++K)
                {
                    const float P = K*2.39996f + T*.65f;
                    const FVector Axis = FVector(FMath::Cos(P),FMath::Sin(P),
                        FMath::Sin(K*3.9f + T*1.2f)).GetSafeNormal();
                    const FVector End = W.At + Axis*R;
                    Discharge(W.At+Axis*R*T*.53,End,3.7f*(1-T),P+W.Age*23);
                    const FVector Size = FVector(R*.69,R*.29,R*.183)*(1-T);
                    Layers[Vortex].Submit(End-Axis*R*.227,Size,Axis.ToOrientationQuat());
                }
            }
            else
            {
                // Pressure front entrains loose grit in streamers. Leave gaps
                // between pockets and vary both height and propagation speed.
                const bool Hot = InFurnace(W.At);
                for (int K=0;K<23;++K)
                {
                    const float A = K*2.39996f;
                    const float Pulse = .69f+.29f*FMath::Sin(A*7.6f);
                    const FVector Dir(FMath::Cos(A),FMath::Sin(A),0);
                    const FVector P = W.At+Dir*(R*Pulse) + FVector(0,0,T*R*.059);
                    const FVector Size(R*.49, R*(.36 + .28*Pulse), R*.117*(1-T));
                    Layers[Hot ? VaporTrail : Spindrift].Submit(P,Size*(1-T),Dir.ToOrientationQuat());
                }
            }
            W.Age += Dt;
            if (W.Age>=Life) Waves.RemoveAtSwap(I,1,EAllowShrinking::No);
        }
    }

    // Anchor every jet to the same ruptured tank or plate. The burning fuel
    // rises more slowly than the pressure wave and collapses towards its source
    // as it cools. Only debris and smoke can detach from the seat of the fire.
    void DrawFire(float Dt)
    {
        using namespace BarrageFX;
        for (int32 J=Eruptions.Num()-1;J>=0;--J)
        {
            FEruption& E = Eruptions[J];
            const float T = E.Age, S = E.Scale;
            const float Lift = 1-FMath::Exp(-T*4.2f);
            const float Expansion = 1-FMath::Exp(-(T+.05f)*9.8f);
            const bool Confined=InFurnace(E.At);
            const float Cool = 1-FMath::SmoothStep(.21f,Confined ? .94f : 1.21f,T);
            const float Reach = S*Expansion*(.56f+.44f*Cool);
            const FVector Base = E.At - FVector(0,0,FMath::Clamp(E.At.Z-45.,0.,345.*S));
            const FVector Fuel = FMath::Lerp(E.At,Base,double(Lift));
            const bool Distant = FVector::DistSquared(Camera,E.At)>FMath::Square(18750.);
            const int32 Count = Distant ? 9 : 15;
            for (int32 I=0;I<Count;++I)
            {
                const float Phase=E.Phase+I*2.39996f;
                const float Coherence=FMath::Cos(E.Phase+I*4.79f);
                const float Angle=Phase+.69f*Coherence+.36f*T;
                const float Roll=FMath::Sin(T*8.7f+I*5.04f);
                const float Fold=FMath::Sin(Phase*1.89f-T*4.5f);
                const float D=Reach*(308+74*Fold+65*Coherence)*Cool;
                if (D<6) continue;
                // Displace the fuel pockets with the pressure wave. Stretching
                // them all the way back to the origin creates radial spokes.
                const float Spread=Reach*(267+99*Coherence+41*Roll)*Cool;
                const float Height=D*(.15f+Lift*(Confined ? .36f : .59f)+.23f*Fold);
                const FVector Center=Fuel+FVector(Spread*FMath::Cos(Angle),
                    Spread*FMath::Sin(Angle)-S*Lift*94,Height);
                const FQuat Turn=FQuat(FVector::UpVector,Angle)*FQuat(FVector::RightVector,.52*Roll);
                const FVector Lobe(D*(1.49+.27*Roll),D*(1.26+.26*Fold),D*(.96+.18*Roll));
                const ELook Skin=T<.071f+.048f*Coherence ? Reaction :
                    T<.39f+.22f*Coherence ? Combustion : (I%2 ? Soot : Rust);
                Layers[Skin].Submit(Center,Lobe,Turn);
                if (!Distant && I%2==0)
                {
                    const FVector Offset=Turn.RotateVector(FVector(D*.34,D*.37,D*.22));
                    Layers[Fold>.31f ? Carbon : T<.28f ? Combustion : Soot].Submit(Center+Offset,
                        FVector(D*.87,D*.81,D*.63),Turn);
                }
            }
            if (T<.65f)
            {
                const float D = S*(1.f-T/.65f)*Expansion;
                Layers[Haze].Submit(Fuel,FVector(1760,1960,847)*D);
                Layers[T<.18f ? Reaction : Combustion].Submit(Fuel+FVector(0,0,D*91),
                    FVector(683,678,364)*D);
            }
            E.Age+=Dt;
            if (Cool<=0) Eruptions.RemoveAtSwap(J,1,EAllowShrinking::No);
        }
    }

    // A moving sheet of fuel. The crest rolls over the cooler trailing cloud
    // while the contact line on the floor burns through first.
    void DrawFronts(float Dt)
    {
        using namespace BarrageFX;
        for (int32 J=Fronts.Num()-1; J>=0; --J)
        {
            FFireFront& F=Fronts[J];
            const float T=F.Age;
            const float U=FMath::Min(1.f,T/1.2f);
            const FVector Dir=F.Travel.GetSafeNormal2D(UE_SMALL_NUMBER,FVector::ForwardVector);
            const FVector Side(-Dir.Y,Dir.X,0);
            const FVector Base=F.Origin+F.Travel*U;
            const bool Far=FVector::DistSquared(Camera,Base)>FMath::Square(18500.+F.HalfWidth);
            const int32 N=FMath::Clamp(FMath::CeilToInt(F.HalfWidth/253.f),5,31);
            const float Pitch=F.HalfWidth*2.f/N;
            const float High=FMath::Clamp(F.HalfWidth*.0006f,.43f,1.f);
            const float Decay=1-FMath::SmoothStep(1.2f,2.28f,T);
            const float Foot=High*(1-FMath::SmoothStep(1.19f,1.96f,T));
            for (int32 I=0;I<N;++I)
            {
                const float P=F.Phase+I*2.39996f;
                const float Fold=FMath::Cos(P*1.79f+I*.36f);
                const float Peak=.64f*FMath::Sin(.73f*I+F.Phase)+.36f*Fold;
                const float Roll=T*(4.37f+1.58f*Peak)+P;
                const float Turn=FMath::Sin(Roll), Rise=FMath::Cos(Roll);
                const float Across=(I+.5f+.27f*Fold)*Pitch-F.HalfWidth;
                const float Age=T+.02f-.108f*FMath::Sin(P*1.96f);
                const float Lift=FMath::SmoothStep(0.f,.37f,Age);
                const float Stretch=Lift*High*(1-FMath::SmoothStep(1.17f+.24f*Peak,2.08f,Age));
                const FVector Root=Base+Side*(Across+77*Rise)
                    +Dir*((241*Peak+114*Turn+148*Fold)*Lift-338*(1-Decay));
                if (FVector::DotProduct(Root-Camera,Sight)<-2200) continue;
                const float D=Stretch*(803+282*Peak+111*Rise);
                const FQuat Q=FQuat(Side,.19*Turn)*Dir.ToOrientationQuat();
                if (D>8)
                {
                    const FVector Crown=Root+FVector(0,0,D*.41)+Dir*(D*(.14*Turn-.23));
                    Layers[Combustion].Submit(Crown,FVector(D*1.45,Pitch*(2.39+.31*Fold)*Decay,D*1.13),Q);
                    Layers[Carbon].Submit(Crown-Dir*D*.36+FVector(0,0,D*.44),
                        FVector(D*1.41,Pitch*2.89*Decay,D*1.33),Q);
                    if (!Far)
                    {
                        // Break the leading edge into smaller rolling folds,
                        // keeping a mix of hot skin and unlit material.
                        const FVector Curl=Crown+Side*(Pitch*.49)+Dir*D*(.28+.17*Rise);
                        Layers[Fold<-.26f ? Soot : Combustion].Submit(Curl+FVector(0,0,D*.16*Turn),
                            FVector(D*.87,Pitch*1.43*Decay,D*(.71+.22*Turn)),FQuat(Side,.39*Rise)*Q);
                        Layers[Carbon].Submit(Curl+Dir*D*.27+FVector(0,0,D*(.31*Fold-.19)),
                            FVector(D*.91,Pitch*1.51*Decay,D*.66),Q);
                    }
                }
                const float H=Foot*FMath::SmoothStep(-.05f,.15f,Age);
                if (H>.02f)
                {
                    Layers[Fold<-.52f ? Combustion : Reaction].Submit(
                        Root+Dir*((294+134*Turn)*H)+FVector(0,0,(119+65*Turn)*H),
                        FVector(981*H,Pitch*(1.92+.48*Rise),(378+153*Rise)*H),Q);
                }
            }
            if (T>=F.Stage*.19f && T<1.6f)
            {
                const float Intensity=8130*Foot;
                for (int I=-1;I<=1;++I)
                {
                    const float Flicker=FMath::Sin(F.Phase+I*2.3f+T*12);
                    const FVector Spot=Base+Side*F.HalfWidth*(.63*I+.091*Flicker)+Dir*401+FVector(0,0,278);
                    Glow(Spot,false,Intensity*(.84f+.16f*Flicker),2640,.33f);
                }
                ++F.Stage;
            }
            // A turbulent updraft entrains burning flakes and leaves a
            // stationary blanket of soot along the actual path of the wave.
            const int32 Jets=Emissions((Far ? 9 : 37)*Decay*High,Dt);
            const float Speed=FMath::Min(8200.f,float(F.Travel.Size2D()/1.2))*(1-FMath::SmoothStep(1.11f,1.29f,T));
            for (int32 I=0;I<Jets;++I)
            {
                const FVector Source=Base+Side*Range(-F.HalfWidth,F.HalfWidth)+Dir*Range(63,571);
                const FVector Up=FVector(0,0,Range(510,1660))+Side*Range(-710,710);
                Puff(I%2 ? Char : Carbon,Source+Up*.28-Dir*409,Up,Range(651,1220),Range(1.1f,2.65f),2,-296);
                if (T>1.78f) continue;
                // The fast fragments outrun the moving front for a moment.
                // Lighter embers turn back in the updraft and hang in the wake.
                const FVector Jet=Up*Range(1.19f,2.46f)+Dir*(Speed+Range(670,2460));
                for (int32 K=0;K<(Far ? 6 : 19);++K)
                {
                    const bool Hot=(K%3)!=0;
                    const FVector V=Hot ? (Jet+RNG.VRand()*Range(92,1260))*Range(.77f,1.19f)
                                        : Up*Range(.49f,1.81f)+Dir*Speed*.37+RNG.VRand()*501;
                    Puff(Hot ? Spark : Cinder,Source+Up*Range(.05f,.41f),V,Range(2.4f,8.9f),
                         Hot ? Range(.29f,.87f) : Range(.81f,2.27f),Range(1.16f,2.45f),Hot ? 1730 : -122);
                }
            }
            F.Age+=Dt;
            if (F.Age>=2.28f) Fronts.RemoveAtSwap(J,1,EAllowShrinking::No);
        }
    }

    void DrawBeams(float Dt)
    {
        using namespace BarrageFX;
        for (int32 I=Charging.Num()-1;I>=0;--I)
            if (Clock-Charging[I].LastSeen>.18f) Charging.RemoveAtSwap(I,1,EAllowShrinking::No);
        for (int32 I=Shots.Num()-1;I>=0;--I)
        {
            FBeamShot& B=Shots[I];
            const float T=B.Age/.37f, Fade=1-T;
            const FVector Ray=B.To-B.From;
            const FQuat Q=Ray.ToOrientationQuat();
            const FVector Mid=B.From+Ray*.5;
            const float Width=Fade*(24+52*FMath::Square(Fade));
            Line(BeamCore,B.From,B.To,Width);
            Layers[Halo].Submit(Mid,FVector(Ray.Size()*1.13,Width*4.6,Width*4.6),Q);
            Layers[Plasma].Submit(B.From,FVector(1007,462,462)*Fade,Q);
            Layers[B.Shielded ? BarrageFX::Stream : Halo].Submit(B.To,
                FVector(302,1047,1047)*Fade,Q);
            // The ionised air breaks into filaments trailing the central flash.
            for (int32 K=0; K<23; ++K)
            {
                const float Phase=K*2.39996f+T*1.73f;
                const float U=FMath::Frac(K*.618034f+T*(.26f+.014f*K));
                const float Radius=(80+311*T)*(.68f+.27f*FMath::Sin(K*7.1f));
                const FVector Offset=Q.RotateVector(FVector(0,FMath::Cos(Phase),FMath::Sin(Phase)))*Radius;
                const FVector A=B.From+Ray*U+Offset;
                const FVector Target=B.From+Ray*FMath::Min(1.f,U+.068f+.005f*K)+Offset*.83;
                Line(K%3 ? Glint : Bolt,A,Target,(4+K*.22f)*Fade);
            }
            B.Age+=Dt;
            if (B.Age>=.37f) Shots.RemoveAtSwap(I,1,EAllowShrinking::No);
        }
        for (int32 I=Splashes.Num()-1;I>=0;--I)
        {
            FFieldHit& Hit=Splashes[I];
            const FQuat Q=Hit.Normal.ToOrientationQuat();
            const float T=Hit.Age/.43f, Fade=1-T;
            const float Radius=140+510*(1-FMath::Square(Fade));
            Layers[BarrageFX::Stream].Submit(Hit.Point-Hit.Normal*Radius*.15,
                FVector(367*Fade,Radius*1.83,Radius*1.83),Q);
            for (int32 K=0;K<15;++K)
            {
                const float Angle=K*2.39996f+.22f*T;
                const FVector Tangent=Q.RotateVector(FVector(0,FMath::Cos(Angle),FMath::Sin(Angle)));
                const float R=Radius*(.67f+.33f*FMath::Sin(K*8.47f+T));
                const FVector Tip=Hit.Point+Tangent*R-Hit.Normal*(R*R/1240);
                const FVector Axis=Tangent-Hit.Normal*(R/620);
                Layers[K%3 ? Vortex : Halo].Submit(Tip,FVector(461,115,47)*Fade,Axis.ToOrientationQuat());
            }
            Hit.Age+=Dt;
            if (Hit.Age>=.43f) Splashes.RemoveAtSwap(I,1,EAllowShrinking::No);
        }
    }

    void Snowfall(FVector View, float Dt)
    {
        using namespace BarrageFX;
        if (View.Z > 120000 || InFurnace(View))
        {
            Camera = View;
            return;
        }
        if (Camera.IsNearlyZero()) Camera = View;
        const FVector Motion = (View - Camera).GetClampedToMaxSize(65);
        const double Gust = .54 + .28*FMath::Sin(Clock*.83f) + .18*FMath::Cos(Clock*1.94f);
        const FVector Wind(210 + 86*Gust, -322 - 710*Gust, -239);
        auto Wrap = [](double V) { return V - 2 * FMath::FloorToDouble(.5 * (V + 1)); };
        for (int32 I=0;I<Flakes.Num();++I)
        {
            FFlake& F = Flakes[I];
            const bool Far = I>=1920;
            const FVector Span = I<610 ? FVector(2020,2020,1320) :
                Far ? FVector(15700,15700,8600) : FVector(6100,6100,3200);
            FVector Air = Wind;
            if (Far) Air *= 1.27;
            else
            {
                Air.Z += 139*FMath::Sin(Clock*2.75f + I*9.341f) + 85*FMath::Cos(F.P.Y*9.);
                Air.X += 240*FMath::Cos(F.P.Z*4 + Clock*1.51);
                Air.Y *= .84 + .24*FMath::Sin(F.P.X*4 + 3*Clock);
            }
            F.P += ((Camera-View) + Air*(Dt*F.Size))/Span;
            F.P = FVector(Wrap(F.P.X),Wrap(F.P.Y),Wrap(F.P.Z));
            const FVector Delta = F.P*Span;
            // Cull in camera space before generating render transforms.
            const double Depth = FVector::DotProduct(Delta,Sight);
            if (Depth<0 || Depth*Depth<.21*Delta.SizeSquared()) continue;
            const float Fade = FMath::Clamp((1. - F.P.GetAbsMax())*5.,0.,1.) *
                FMath::Clamp((Delta.Size()-(Far ? 3840 : 179))/(Far ? 1870. : 374.),0.,1.);
            const FVector P = View + Delta;
            if (P.Z<4 || Fade<.16f || InFurnace(P)) continue;
            const double Twinkle = .85 + .15*FMath::Sin(Clock*6.73f+I*11.5f);
            const FVector Tail = (Air*((Far ? .039 : .014)*F.Size) - Motion*.29) * Twinkle;
            const float D = (I < 610 ? 1.47f : Far ? 7.6f : 3.12f) * F.Size * Fade;
            Line(I%5 == 0 ? Snow : Sleet, P, P - Tail, D);
        }
        // Skimming ribbons of entrained powder race between the foundations.
        // Position is an absolute wind field, so parallax survives camera cuts.
        if (View.Z < 3600)
        {
            const int32 TileX = FMath::FloorToInt(View.X/4200.);
            const int32 TileY = FMath::FloorToInt((View.Y + Clock*840)/4200.);
            for (int32 J = -3; J<=3; ++J)
            for (int32 K = -3; K<=3; ++K)
            {
                const double X = (TileX+J)*4200.;
                const double Y = (TileY+K)*4200.;
                const double Seed = X*.0193 + Y*.0041;
                const double Drift = FMath::Cos(Seed + Clock*.83);
                const FVector P(X+1190*Drift, Y + 1710*FMath::Sin(Seed*3.3)-Clock*840, 97+47*Drift);
                if (InFurnace(P)) continue;
                const double Envelope = FMath::Clamp((12100-FVector::Dist(View,P))/3780.,0.,1.);
                if (Envelope<=.04) continue;
                const FQuat Q = FRotator(0,-73 + Drift*16,0).Quaternion();
                Layers[Spindrift].Submit(P,FVector(2850+1510*Gust,710,344+217*Drift)*Envelope,Q);
                Layers[Spindrift].Submit(P+FVector(84,-392,41),FVector(1800,221,116)*Envelope,Q);
            }
        }
        // Wind-driven snow curtains layer the skyline well beyond the flakes.
        if (View.Z<32300)
        {
            const int32 TileX=FMath::FloorToInt(View.X/7200.);
            const int32 TileY=FMath::FloorToInt((View.Y+Clock*925)/7200.);
            for (int J=-5;J<=5;++J)
            for (int K=-5;K<=5;++K)
            {
                const double X=(TileX+J)*7200.;
                const double Y=(TileY+K)*7200.;
                const double Seed=X*.013+Y*.0217;
                const double Noise=FMath::Cos(Seed);
                const double Altitude=FMath::Max(1350.,View.Z*.83);
                const FVector P(X+1630*FMath::Sin(Seed),Y-925*Clock+Noise*1730,
                    Altitude + 1360*Noise + 291*FMath::Sin(Clock*.81+Seed));
                const double Depth=FVector::DotProduct(P-View,Sight);
                if (Depth<5100 || Depth>34800 || InFurnace(P)) continue;
                const double Fade=FMath::SmoothStep(5100.,10700.,Depth)*
                    (1.-FMath::SmoothStep(27400.,34800.,Depth));
                if (Fade<.01) continue;
                const FQuat Q=FRotator(-11-6*Noise,-67+14*Noise,9*Noise).Quaternion();
                Layers[Powder].Submit(P,FVector(9890,3670,1930+1360*Gust)*Fade,Q);
            }
        }
        Camera = View;
    }

    void Draw(float Dt)
    {
        Clock += Dt;
        for (auto& Flash : Lights)
        {
            if (Flash.Left <= 0) continue;
            Flash.Left = FMath::Max(0.f, Flash.Left - Dt);
            Flash.Light->SetIntensity(Flash.Candela * FMath::Square(Flash.Left / Flash.Duration));
        }
        DrawFronts(Dt);
        DrawBeams(Dt);
        DrawSprites(Dt);
        DrawRipples(Dt);
        DrawFire(Dt);
        Snowfall(Mix.Ear, Dt);
        for (auto& Layer : Layers) Layer.Flush();
    }
};

ABarrage::ABarrage()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("BarrageOrigin")));
}

ABarrage* ABarrage::Get(const UObject* Context)
{
    if (!Context || !Context->GetWorld()) return nullptr;
    TActorIterator<ABarrage> It(Context->GetWorld());
    return It ? *It : nullptr;
}

void ABarrage::BeginPlay()
{
    Super::BeginPlay();
    State = MakeShared<FBarrageState>();
    State->Setup(this);
    State->Mix.LoadBank();
    if (FParse::Param(FCommandLine::Get(), TEXT("AshCapture")))
    {
        const FString File = FPaths::ProjectSavedDir() / TEXT("Reel.pcm");
        State->Mix.Capture.Reset(IFileManager::Get().CreateFileWriter(*File, FILEWRITE_AllowRead));
        if (!State->Mix.Capture)
            UE_LOG(LogTemp, Error, TEXT("Cannot open capture audio %s"), *File);
        return;
    }
    Stream = NewObject<USoundWaveProcedural>(this);
    Stream->SetSampleRate(BarrageFX::SampleRate);
    Stream->NumChannels = 2;
    Stream->Duration = INDEFINITELY_LOOPING_DURATION;
    Stream->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
    State->Mix.Fill(Stream);
    Playback = UGameplayStatics::SpawnSound2D(this, Stream, 1.f, 1.f, 0.f, nullptr, false, false);
    if (Playback) Playback->SetUISound(false);
}

void ABarrage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!State) return;
    if (auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
    {
        State->Mix.Ear = Cam->GetCameraLocation();
        State->Sight = Cam->GetCameraRotation().Vector();
        State->Mix.Right = Cam->GetCameraRotation().RotateVector(FVector::RightVector);
    }
    State->Draw(FMath::Min(DeltaSeconds, .075f));
    if (State->Mix.Capture) State->Mix.WriteFrame(DeltaSeconds);
    else if (Playback) State->Mix.Fill(Stream);
}

void ABarrage::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Playback)
    {
        Playback->Stop();
        Playback->DestroyComponent();
        Playback = nullptr;
    }
    if (State && State->Mix.Capture) State->Mix.Capture->Close();
    State.Reset();
    Super::EndPlay(Reason);
}

void ABarrage::FireFront(FVector At, FVector Travel, float HalfWidth)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx=*State;
    Fx.Fronts.Add(FFireFront{At,Travel,FMath::Clamp(HalfWidth,540.f,8600.f),0,Fx.Range(0,UE_TWO_PI),0});
    Fx.Mix.Trigger(Detonation,At,1.37f);
    Fx.Mix.Trigger(Launch,At,.91f);
}

void ABarrage::BeamCharge(FVector From, FVector To, float Progress)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx=*State;
    const float U=FMath::Clamp(Progress,0.f,1.f);
    auto* Charge=Fx.Charging.FindByPredicate([&](const FInduction& Coil) {
        return Fx.Clock>Coil.LastSeen && U+.01f>=Coil.Strength &&
               FVector::DistSquared(Coil.At,From)<FMath::Square(1150.);
    });
    if (!Charge)
    {
        Fx.Charging.Add(FInduction{From,Fx.Clock,U});
        Fx.Mix.Trigger(Capacitor,From,.69f);
    }
    else
    {
        if (Charge->Strength<.81f && U>=.81f) Fx.Mix.Trigger(Deflect,From,.28f);
        *Charge=FInduction{From,Fx.Clock,U};
    }
    const FVector Axis=(To-From).GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
    const FQuat Q=Axis.ToOrientationQuat();
    const float Power=U*U;
    const float Size=62+Power*(217+23*FMath::Sin(Fx.Clock*39));
    const FVector Focus=From+Axis*(Size*.29);
    Fx.Line(Red,From,To,2+3.2f*Power);
    Fx.Layers[Halo].Submit(Focus,FVector(Size*1.59,Size*2.26,Size*2.26),Q);
    Fx.Layers[Plasma].Submit(Focus,FVector(Size*1.93,Size*.69,Size*.69),Q);
    Fx.Glow(Focus,true,335+6700*Power,1630,.127f,true);
    // Charged particles spiral towards the aperture and accelerate inward.
    for (int K=0;K<32;++K)
    {
        const float R=1-FMath::Frac(K*.618034f+U*U*4.03f+U*2.17f);
        const float Angle=K*2.39996f+2*U+R*.84f;
        const FVector Radial=Q.RotateVector(FVector(0,FMath::Cos(Angle),FMath::Sin(Angle)));
        const FVector Tip=Focus+Radial*(R*(423+121*FMath::Sin(K*4.1f)))+Axis*(273*R*R);
        Fx.Line(K%4 ? Glint : Bolt,Tip,Tip+Radial*(42+77*Power),(.5f+4.7f*U)*(1-R));
        if (K%11==0 && U>.34f)
            Fx.Discharge(Focus+Radial*243-Axis*202,Focus,3.8f*U,Fx.Clock*24+K);
    }
}

void ABarrage::BeamFire(FVector From, FVector To, bool Shielded)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx=*State;
    const FVector Axis=(To-From).GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
    Fx.Shots.Add(FBeamShot{From,To,0,Shielded});
    Fx.Mix.Trigger(PileDriver,From,.77f);
    Fx.Mix.Trigger(Rifle,From,.86f);
    Fx.Glow(From+Axis*118,true,18400,2850,.42f);
    for (int K=0;K<34;++K)
    {
        const FVector V=(Fx.RNG.VRand()+Axis*1.64)*Fx.Range(950,2940);
        Fx.Puff(Bolt,From,V,Fx.Range(3,9),Fx.Range(.19f,.46f),4,0);
        if (K%3==0)
            Fx.Puff(Steam,From,V*.41,Fx.Range(193,407),Fx.Range(.61f,1.32f),4,-64);
    }
    if (FVector::DistSquared(From,To)>=FMath::Square(54999.)) return;
    Impact(To,-Axis,Shielded);
    Fx.Glow(To-Axis*179,true,18300,2910,.49f);
    if (Shielded) return;
    for (int K=0;K<54;++K)
    {
        const FVector V=(Fx.RNG.VRand()-Axis*.69)*Fx.Range(1570,4450);
        Fx.Puff(Bolt,To,V,Fx.Range(2,9),Fx.Range(.29f,.72f),2.1f,920);
        if (K%4==0) Fx.Puff(Char,To,V*.84,Fx.Range(301,692),Fx.Range(.94f,2.22f),4,-481);
    }
}

void ABarrage::Blast(FVector At, float Scale)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx = *State;
    const float S = FMath::Clamp(Scale, .15f, 5.f);
    Fx.Mix.Trigger(Detonation, At, .9f * FMath::Sqrt(S));
    const float Span = FMath::Sqrt(S);
    const bool Horizon = S>=4 || FVector::DistSquared(At,Fx.Camera)>FMath::Square(16400.);
    const bool Inside = InFurnace(At);
    Fx.Glow(At + FVector(0,0,125*S),false,(Inside ? 11800 : 31000)*S*S,
        (Inside ? 3510 : 5200)*S,Inside ? .53f : .76f);
    const FVector Base(At.X,At.Y,FMath::Max(At.Z-407*S,30.));
    if (At.Z<918*S)
        Fx.Waves.Add(FRipple{Base,1810*S,0,false});
    Fx.Eruptions.Add(FEruption{At,S,0,Fx.Range(0,UE_TWO_PI)});
    Fx.Puff(Flare,At,FVector::ZeroVector,(Inside ? 763 : 995)*S,.073f,0,0);
    // Coherent smoke tendrils continue along the trajectories of the heaviest
    // plates. Hot ash stays close to the ground while fine soot rises.
    for (int32 I=0;I<(Horizon ? 8 : 15);++I)
    {
        const float Angle=I*2.39996f;
        const FVector Axis(FMath::Cos(Angle),FMath::Sin(Angle),Fx.Range(.19f,1.34f));
        const FVector V=Axis*Fx.Range(1200,3310)*S;
        const float D=Fx.Range(286,551)*S;
        const float Delay=Fx.Range(.047f,.22f);
        const FVector P=At+Axis*Fx.Range(37,92)*S;
        Fx.Puff(Inside && I%3==0 ? Carbon : Char,P,V,D*1.38f,Fx.Range(1.54f,2.95f),5.7f,-1930,Delay);
        Fx.Puff(Ash,P,V*.86,D*1.82f,Fx.Range(2.76f,4.91f),4.3f,-1760,Delay+.14f);
        Fx.Puff(Inside ? VaporTrail : Mist,Base,V*.76,D*1.13f,1.66f,4.4f,-114,Delay);
        if (I%3==0)
        {
            const FVector ShardV=V*.91;
            Fx.Puff(Shard,P,ShardV,Fx.Range(34,69)*Span,2.53f,.82f,1740,Delay);
            for (int32 K=0;K<8;++K)
            {
                const FVector Needle=(Axis+Fx.RNG.VRand()*.23)*Fx.Range(2500,5540)*Span;
                Fx.Puff(Spark,P,Needle,Fx.Range(2.8f,6.f)*Span,1.21f,1.41f,1560,Delay);
            }
        }
    }
    const int32 Count=Horizon ? 109 : Inside ? 238 : 289;
    for (int32 I=0;I<Count;++I)
    {
        FVector Axis=Fx.RNG.VRand();
        Axis.Z+=I%4 ? .21 : .82;
        const FVector V=Axis*Fx.Range(1200,9230)*Span;
        const float Delay=Fx.Range(0,.128f);
        const float Size=Fx.Range(1.8f,6.6f)*Span;
        Fx.Puff(I%7 ? Spark : Red,At+V*.014,V,Size,Fx.Range(.39f,1.88f),
            Fx.Range(.82f,1.98f),1470,Delay);
        if (I%9==0)
            Fx.Puff(Shard,At,V*.57,Fx.Range(17,76)*Span,Fx.Range(2.1f,3.35f),1.11f,1680,Delay);
        if (I%5==0)
            Fx.Puff(Cinder,At,V*.34,Size*.97f,Fx.Range(1.62f,3.81f),1.53f,-131,Delay+.19f);
    }
}

void ABarrage::Trace(FVector From, FVector To, bool bEnemy)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx = *State;
    const FVector Direction = (To - From).GetSafeNormal();
    Fx.Mix.Trigger(Rifle, From, bEnemy ? .51f : .72f);
    Fx.Beam(bEnemy ? Red : Spark, From, To, bEnemy ? 11.f : 6.8f, .075f);
    Fx.Glow(From, false, 5100, 2490, .137f);
    Fx.FlashCone(From,Direction,bEnemy ? 1.5f : 1.f);
    Fx.Puff(Radiance, From + Direction*101, Direction * 3100, 146, .084f, 3, 0);
    for (int32 I = 0; I < 26; ++I)
        Fx.Puff(Spark, From, Fx.RNG.VRand() * 1820 + Direction * 3180,
            Fx.Range(2.9f,5.6f), Fx.Range(.16f,.58f), 2.9f, 880);
}

void ABarrage::Tracer(FVector From, FVector To, bool bEnemy)
{
    using namespace BarrageFX;
    if (!State) return;
    const FVector Axis = To - From;
    State->Beam(bEnemy ? Red : Spark, From, To, bEnemy ? 15.f : 8.f, .062f);
    State->Layers[Flare].Submit(To, FVector(212,76,76), Axis.ToOrientationQuat());
    State->Layers[bEnemy ? Flame : Radiance].Submit(To, FVector(261,54,54), Axis.ToOrientationQuat());
}

void ABarrage::Impact(FVector At, FVector Normal, bool bShield)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx = *State;
    const FVector N = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    Fx.Mix.Trigger(bShield ? Deflect : Shrapnel, At, .46f);
    Fx.Glow(At + N * 96, bShield, 3700, 1840, .244f);
    Fx.Puff(bShield ? Ion : Flare, At + N*48, N * 610, 388, .136f, 3.6f, 0);
    Fx.Puff(bShield ? Arc : Haze, At + N * 101, N * 288, 540, .29f, 2, -110);
    for (int32 I = 0; I < 79; ++I)
    {
        FVector V = Fx.RNG.VRand();
        V += N * (.24 - FMath::Min(0., FVector::DotProduct(V, N)));
        Fx.Puff(bShield ? Bolt : Spark, At, V * Fx.Range(2250,6340),
            bShield ? Fx.Range(1.5f,5.7f) : Fx.Range(3.8f,9.3f),
            Fx.Range(.19f,bShield ? .57f : 1.09f), 2.7f, bShield ? 0 : 1330);
        if (I%9 == 0)
        {
            Fx.Puff(bShield ? Ion : Flame, At, V*2370, Fx.Range(55,112), Fx.Range(.12f,.33f), 5, 0);
            if (!bShield)
            {
                Fx.Puff(I%2 ? Char : Ash, At+N*39, V*Fx.Range(361,1540),
                    Fx.Range(146,398), Fx.Range(.9f,2.24f), 2.79f, -579);
                Fx.Puff(Shard,At+N*22,V*Fx.Range(1160,3040),Fx.Range(16,46),1.4f,1,1450);
            }
        }
    }
    if (bShield && Fx.Splashes.Num()<26) Fx.Splashes.Add(FFieldHit{At,N,0});
}

void ABarrage::Jet(FVector At, FVector ExhaustDirection, float Power)
{
    using namespace BarrageFX;
    if (!State || Power <= 0) return;
    FBarrageState& Fx = *State;
    const FVector N = ExhaustDirection.GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
    const float P = FMath::Clamp(Power, .01f, 2.5f);
    const float Beat = .79f + .12f*FMath::Sin(Fx.Clock*34.1f) + .09f*FMath::Cos(Fx.Clock*19.7f);
    const float Length = (426 + 242*Beat) * P;
    const float Width = 91 * FMath::Sqrt(P);
    const FQuat Axis = N.ToOrientationQuat();
    // Overexpanded nozzle, compression cells and a turbulent exhaust sheath.
    Fx.Layers[Plasma].Submit(At+N*Length*.14, FVector(Length*.38,Width*.83,Width*.83),Axis);
    Fx.Layers[Arc].Submit(At+N*Length*.41, FVector(Length*1.12,Width*1.39,Width*1.39),Axis);
    Fx.Layers[Vortex].Submit(At+N*Length*.69, FVector(Length,Width*1.73,Width*1.73),Axis);
    for (int J=0;J<4;++J)
    {
        const float W = Width*(.71f-.116f*J);
        const FVector Center = At+N*Length*(.29 + J*.145);
        Fx.Layers[J<2 ? Ion : Arc].Submit(Center,FVector(Length*.29,W,W),Axis);
    }
    const float Dt = GetWorld()->GetDeltaSeconds();
    for (int32 I=Fx.Emissions(92,Dt);I>0;--I)
    {
        const FVector Shear = Fx.RNG.VRand();
        const FVector Origin = At + N * Length * Fx.Range(.2f,.7f) + Shear * Width*.44;
        Fx.Puff(Bolt,Origin,N*Fx.Range(1890,4020)*P + Shear*510,Fx.Range(2,4),.18f,3,0);
    }
    for (int32 I=Fx.Emissions(32,Dt);I>0;--I)
    {
        const FVector Curl = Fx.RNG.VRand();
        Fx.Puff(VaporTrail,At+N*Length*.79+Curl*Width*.31,N*1370*P+Curl*216,
            Width*1.43f,Fx.Range(.26f,.49f),2.2f,0);
        Fx.Puff(Mist,At+N*Length+Curl*58,N*784*P+Curl*395,211*P,.83f,2.05f,-182);
    }
    Fx.Glow(At + N * 108, true, 285 * P, 1150, .083f);
}

void ABarrage::Trail(FVector At, FVector Direction)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx = *State;
    const FVector N = -Direction.GetSafeNormal();
    const float Dt = GetWorld()->GetDeltaSeconds();
    const FQuat Axis = N.ToOrientationQuat();
    Fx.Layers[Flare].Submit(At + N*87, FVector(410,126,126), Axis);
    Fx.Layers[Radiance].Submit(At + N*196, FVector(510,81,81), Axis);
    Fx.Layers[Flame].Submit(At + N*361, FVector(794,127,127), Axis);
    Fx.Layers[Haze].Submit(At + N*301,FVector(771,305,305),Axis);
    // Distribute emission along the previous path, even at low frame rates.
    const float Travel = FMath::Clamp(float(Direction.Size())*Dt, 120.f, 1550.f);
    const int32 Sections = FMath::Clamp(FMath::CeilToInt(Travel/158.f),1,10);
    for (int32 I=0;I<Sections;++I)
    {
        const FVector P = At + N*(273 + Travel*(I + Fx.RNG.FRand())/Sections);
        const FVector Swirl = Fx.RNG.VRand();
        Fx.Puff(I%3 == 0 ? Ash : Mist, P + Swirl*47, N*835 + Swirl*204,
            Fx.Range(215,341),Fx.Range(1.23f,2.28f),2.9f,-237);
        Fx.Puff(Spark,P,N*Fx.Range(1300,2820)+Swirl*561,Fx.Range(3,7),.42f,2,645);
    }
}

void ABarrage::Burst(FVector At, FVector Direction)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx=*State;
    const FVector N=-Direction.GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
    const FVector Side=FVector::CrossProduct(N,FVector::UpVector)
        .GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    const FVector Exit=At+N*236;
    Fx.Mix.Trigger(Launch,Exit,.54f);
    Fx.Mix.Trigger(Stomp,At,.47f);
    Fx.Glow(Exit+N*135,true,6150,2310,.264f);
    for (double S : {-1.,1.})
    {
        const FVector Nozzle=Exit+Side*(S*98.);
        Fx.Puff(Plasma,Nozzle+N*134,N*3810,189,.12f,9,0);
        Fx.Puff(Arc,Nozzle+N*204,N*4630,288,.19f,7,0);
        for (int I=0;I<22;++I)
        {
            const FVector Gas=N+Fx.RNG.VRand()*.34+Side*S*.21;
            const FVector P=Nozzle+Gas*Fx.Range(141,532);
            Fx.Puff(I%4 ? Steam : VaporTrail,P,Gas*Fx.Range(1300,4340),
                Fx.Range(102,291),Fx.Range(.34f,1.08f),4.8f,-346,Fx.Range(0,.061f));
            Fx.Puff(Bolt,P,Gas*Fx.Range(3100,8190),Fx.Range(1.9f,4.f),
                Fx.Range(.12f,.37f),4.23f,490);
        }
    }
    if (At.Z<910)
    {
        const FVector Ground(At.X,At.Y,46);
        Fx.Waves.Add(FRipple{Ground,1340,0,false});
        for (int I=0;I<59;++I)
        {
            FVector V=N*Fx.Range(1100,5320)+Side*Fx.Range(-1050,1050);
            V.Z=Fx.Range(137,1360);
            Fx.Puff(Spark,Ground+Side*Fx.Range(-153,153),V,Fx.Range(2,5),.71f,1.45f,2110);
        }
    }
}

void ABarrage::Crush(FVector At, FVector Direction, bool Electric)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx=*State;
    const FVector N=Direction.GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
    const FQuat Frame=N.ToOrientationQuat();
    const float Scale=Electric ? 1.f : .79f;
    Fx.Mix.Trigger(PileDriver,At,1.36f);
    Fx.Mix.Trigger(Electric ? Deflect : Shrapnel,At,.66f);
    Fx.Glow(At-N*131,Electric,Electric ? 18600 : 9700,2870,.41f);
    Fx.Puff(Electric ? Plasma : Flare,At-N*47,N*570,431*Scale,.122f,7,0);
    Fx.Puff(Electric ? Arc : Haze,At-N*96,-N*252,570*Scale,.298f,5.6f,0);
    if (Electric) Fx.Waves.Add(FRipple{At,845,0,true});
    if (At.Z<860) Fx.Waves.Add(FRipple{FVector(At.X,At.Y,38),1550,0,false});
    // A shearing strike sends most molten fragments in a fan tangent to
    // the contact plane. The hydraulic vent pushes gas back towards the fist.
    for (int32 I=0;I<32;++I)
    {
        const float A=I*2.39996f;
        const FVector Radial=Frame.RotateVector(FVector(0,FMath::Cos(A),FMath::Sin(A)));
        const FVector Tip=At+Radial*Fx.Range(22,101);
        const FVector Spray=Radial + N*Fx.Range(-.7f,.94f);
        const FVector Vent=Radial*.69 - N*Fx.Range(.27f,1.12f);
        const float Delay=Fx.Range(.018f,.119f);
        Fx.Puff(I%4 ? Steam : Char,Tip,Vent*Fx.Range(1540,3710),Fx.Range(184,361),
            Fx.Range(.55f,1.27f),4.5f,-305,Delay);
        Fx.Puff(VaporTrail,Tip,Vent*Fx.Range(1230,3230),Fx.Range(139,311),
            Fx.Range(.61f,1.51f),2.45f,-347,Delay+.07f);
        Fx.Puff(Shard,Tip,Spray*Fx.Range(970,4070),Fx.Range(13,48),1.47f,1.33f,1830,Delay);
        if (Electric && I%5==0)
            Fx.Puff(Plasma,Tip,Spray*3360,Fx.Range(51,128),.216f,6,0);
        for (int K=0;K<6;++K)
        {
            const FVector Shavings=(Spray+Fx.RNG.VRand()*.32)*Fx.Range(2070,6270);
            const bool ArcSpark=Electric && K%3!=0;
            Fx.Puff(ArcSpark ? Bolt : Spark,Tip,Shavings,Fx.Range(2.3f,6.2f),
                Fx.Range(.17f,ArcSpark ? .39f : 1.46f),2.93f,1270,Fx.Range(0,.089f));
        }
    }
}

void ABarrage::GroundRush(FVector At, FVector Travel)
{
    using namespace BarrageFX;
    if (!State) return;
    FBarrageState& Fx=*State;
    const float Speed=Travel.Size2D();
    const double Dist=FVector::Dist(At,Fx.Camera);
    if (Speed<110 || Dist>31500) return;
    const FVector Axis=Travel.GetSafeNormal2D();
    const FVector Side(-Axis.Y,Axis.X,0);
    const float Dt=GetWorld()->GetDeltaSeconds();
    const float Force=FMath::Clamp(Speed/4550.f,.12f,1.35f);
    const bool Furnace=InFurnace(At);
    const int Count=Fx.Emissions((Dist>10800 ? 30 : 74)*Force,Dt);
    // Sample the swept runners. The fine wake hangs behind the rig after
    // braking while the heavier fragments skip and cool against the deck.
    for (int I=0;I<Count;++I)
    {
        const float Sign=Fx.RNG.FRand()>.5f ? 1.f : -1.f;
        const FVector P=At-Axis*Speed*Dt*((I+Fx.RNG.FRand())/Count)
                        +Side*Sign*Fx.Range(81,173)+FVector(0,0,Fx.Range(6,39));
        const FVector V=(Side*Sign*Fx.Range(581,1630)-Axis*Fx.Range(603,1290)
                        +FVector(0,0,Fx.Range(131,671)))*Force;
        Fx.Puff(Furnace ? VaporTrail : Steam,P,V,Fx.Range(201,448)*Force,
            Fx.Range(.75f,1.57f),2.2f,410);
        if (I%2==0)
            Fx.Puff(Furnace ? Ash : Spindrift,P,V*.63,Fx.Range(327,625)*Force,
                Fx.Range(1.55f,2.84f),1.84f,117);
        if (Force>.43f)
        {
            const FVector Scratch=P-Axis*Fx.Range(31,149);
            Fx.Beam(Slag,P,Scratch,4.3f,.48f);
            Fx.Puff(Haze,Scratch,-Axis*874,139,.089f,6,0);
            for (int J=0;J<5;++J)
            {
                FVector Kick=(V+Fx.RNG.VRand()*661-Axis*Fx.Range(2210,5610))*Force;
                Kick.Z=Fx.Range(162,874);
                Fx.Puff(J==0 ? Cinder : Spark,P,Kick,Fx.Range(1.9f,4.6f),
                    Fx.Range(.33f,1.14f),1.72f,1970);
            }
        }
        if (Fx.RNG.FRand()<.21f)
            Fx.Puff(Shard,P,V*1.46,Fx.Range(11,29),.69f,1.53f,2150);
    }
}

void ABarrage::WreckFire(FVector At, float Age)
{
    using namespace BarrageFX;
    if (!State || Age>65.f) return;
    FBarrageState& Fx = *State;
    const double Distance = FVector::Dist(Fx.Camera,At);
    if (Distance > 70000) return;
    const float Dt = GetWorld()->GetDeltaSeconds();
    const float Fuel = Age<0 ? 1.f : 1.f-FMath::SmoothStep(13.f,43.f,Age);
    const float Heat = Age<0 ? 1.f : 1.f-FMath::SmoothStep(36.f,65.f,Age);
    const float Phase = FMath::Fmod(float(At.X*.019+At.Y*.012),UE_TWO_PI);
    const float T = Fx.Clock + Phase;
    const float Gust = FMath::Sin(3.3f*T) + .47f*FMath::Cos(6.48f*T);
    const float Flicker = .82f + .12f*FMath::Sin(T*13.1f) + .06f*FMath::Cos(T*37.1f);
    const float Detail = Distance<14600 ? 1.f : Distance<27500 ? .53f : .28f;
    const FVector Seat = At + FVector(0,0,81);
    const FVector Wind(98+17*Gust,-171-93*Gust,677+183*Gust);
    if (Fuel>.015f)
    {
        if (Distance < 7600)
            Fx.Glow(Seat+FVector(0,0,117),false,1320*Fuel*Flicker,1710,.145f,true);
        Fx.Layers[Haze].Submit(Seat,FVector(813,697,514)*Flicker*Fuel);
        const int Jets = Distance<14600 ? 9 : 5;
        for (int J=0;J<Jets;++J)
        {
            const float Theta=Phase+2.39996f*J;
            const float Scale=(.75f+.24f*FMath::Sin(T*8+J*2))*Fuel;
            const FVector P=Seat+FVector(FMath::Cos(Theta)*147,FMath::Sin(Theta)*161,-64);
            const FVector Axis=(Wind+FVector(167*FMath::Cos(T*8+J),192*FMath::Sin(T*6-J),0))*Scale;
            const FQuat Aim=Axis.ToOrientationQuat()*FQuat(FVector::ForwardVector,Theta+T);
            Fx.Layers[J%2 ? Flame : Rust].Submit(P+Axis*.34,
                FVector(Axis.Size()*1.17,205*Scale,107*Scale),Aim);
            if (J%2) Fx.Layers[Radiance].Submit(P+Axis*.13,
                FVector(Axis.Size()*.57,139*Scale,101*Scale),Aim);
        }
    }
    for (int I=Fx.Emissions((8 + Fuel*11)*Detail*Heat,Dt);I>0;--I)
    {
        const FVector V = Wind*.85 + Fx.RNG.VRand()*251;
        const FVector P = Seat + Fx.RNG.VRand()*171 + V*.25;
        Fx.Puff(Fx.RNG.FRand()<.53f ? Ash : Char,P,V,Fx.Range(419,834),
            Fx.Range(3.45f,6.66f),.65f,-384);
    }
    for (int I=Fx.Emissions((11 + Fuel*46)*Detail*Heat,Dt);I>0;--I)
    {
        const FVector P = Seat + Fx.RNG.VRand()*154;
        const FVector V = Wind + Fx.RNG.VRand()*Fx.Range(290,1420);
        Fx.Puff(Fx.RNG.FRand()<.34f ? Spark : Cinder,P,V,Fx.Range(3.5f,8.8f),
            Fx.Range(.46f,2.33f),1.21f,-78);
    }
}

void ABarrage::Missile(FVector At)
{
    if (!State) return;
    State->Mix.Trigger(BarrageFX::Launch, At, .61f);
    State->Glow(At, false, 6100, 2490, .31f);
    State->Puff(BarrageFX::Flare,At,FVector::UpVector*790,527,.14f,3,0);
    for (int I=0;I<12;++I)
    {
        const FVector Axis = State->RNG.VRand();
        State->Puff(I%3 ? BarrageFX::Mist : BarrageFX::Ash,At+Axis*51,
            Axis*State->Range(460,1230),State->Range(267,488),State->Range(.72f,1.66f),2,-210);
        State->Puff(BarrageFX::Spark,At,Axis*2680,6.3f,.41f,2,1300);
    }
}

void ABarrage::Shield(FVector At, float Radius)
{
    if (!State) return;
    State->Mix.Trigger(BarrageFX::Capacitor, At, .69f);
    State->Waves.Add(BarrageFX::FRipple{At,Radius,0,true});
    State->Glow(At, true, 3760, Radius * 2.8f, .88f);
}

void ABarrage::Guard(FVector At, float Radius)
{
    using namespace BarrageFX;
    if (!State) return;
    const float T = State->Clock;
    const float R = Radius*(1.f+.009f*FMath::Sin(8.f*T));
    State->Layers[Field].Submit(At,FVector(2.f*R));
    State->Layers[Mantle].Submit(At,FVector(1.87f*R,1.87f*R,1.83f*R));
    const bool Close=FVector::DistSquared(At,State->Camera)<FMath::Square(13000.);
    const int32 Count=Close ? 116 : 42;
    // A sparse drift of droplets clings to the outer film. Vary their paths
    // continuously so that the fine detail follows the mech through a dash.
    for (int K=0;K<Count;++K)
    {
        const float Pulse=.52f+.48f*FMath::Sin(T*6.67f+K*8.43f);
        if (Pulse<.15f) continue;
        const float H=FMath::Sin(K*8.912f+T*.879f);
        const float A=K*2.39996f+T*(.41f+.19f*H);
        const float D=FMath::Sqrt(FMath::Max(0.f,1-H*H));
        const FVector N(D*FMath::Cos(A),D*FMath::Sin(A),H);
        const FVector Tangent=FVector::CrossProduct(N,FVector(.42,-.39,1.)).GetSafeNormal();
        const FVector P=At+N*(R*(1+.026f*Pulse));
        State->Line(Glint,P,P+Tangent*(R*.036*Pulse),R*.0067f*Pulse);
        if (Close && K%9==0)
            State->Layers[Vortex].Submit(P,FVector(R*.061,R*.47,R*.19)*Pulse,N.ToOrientationQuat());
    }
}

void ABarrage::Hammer(FVector At)
{
    if (State) State->Mix.Trigger(BarrageFX::PileDriver,At,1.35f);
}

void ABarrage::Step(FVector At)
{
    if (!State) return;
    State->Mix.Trigger(BarrageFX::Stomp, At, .58f);
    for (int32 I = 0; I < 9; ++I)
    {
        FVector V = State->RNG.VRand() * State->Range(285,1010);
        V.Z = State->Range(75,285);
        State->Puff(BarrageFX::Mist, At, V, State->Range(120,293), State->Range(.48f,1.15f), 2, 163);
    }
}

void ABarrage::Chime(bool bPositive)
{
    if (State)
        State->Mix.Trigger(bPositive ? BarrageFX::Acquired : BarrageFX::Fault, State->Mix.Ear, .26f);
}

float ABarrage::Say(const FString& Name)
{
    if (!State) return 0;
    auto& Mix=State->Mix;
    if (Mix.Spoken<Mix.Speech.Num())
    {
        Mix.Tail.Reset();
        Mix.Tail.Append(Mix.Speech.GetData()+Mix.Spoken,FMath::Min(240,Mix.Speech.Num()-Mix.Spoken));
        Mix.Fade=0;
    }
    Mix.Speech.Reset();
    Mix.Spoken=0;
    if (!Name.IsEmpty()) Mix.LoadPCM(*Name,Mix.Speech);
    return float(Mix.Speech.Num())/BarrageFX::SampleRate;
}

void ABarrage::DialogueGain(float Gain)
{
    if (State) State->Mix.TargetLevel=FMath::Clamp(Gain,0.f,1.f);
}

void ABarrage::Score()
{
    if (State && State->Mix.IntroHead<0 && State->Mix.MusicHead>=State->Mix.Score.Num())
        State->Mix.MusicHead=0;
}

void ABarrage::Prelude()
{
    if (!State || State->Mix.Intro.Num()<2) return;
    auto& Mix=State->Mix;
    Mix.IntroHead=0;
    Mix.IntroLevel=0;
    Mix.Returning=Mix.Skipping=false;
}

void ABarrage::SkipPrelude()
{
    if (State && State->Mix.IntroHead>=0) State->Mix.Skipping=true;
}

void ABarrage::Engine(float Drive, float Boost)
{
    if (!State) return;
    State->Mix.Drive = FMath::Clamp(Drive, 0.f, 1.f);
    State->Mix.Boost = FMath::Clamp(Boost, 0.f, 1.f);
}
