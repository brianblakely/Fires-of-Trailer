#include "Ashfall.h"
#include "Barrage.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void AAshfallMode::LoadDialogue()
{
    TArray<FString> Lines;
    const FString Path=FPaths::ProjectContentDir()/TEXT("Mix/Dialogue.tsv");
    FFileHelper::LoadFileToStringArray(Lines,*Path);
    for (const FString& Line : Lines)
    {
        TArray<FString> Fields;
        if (Line.ParseIntoArray(Fields,TEXT("\t"))==3)
            Script.Add(Fields[0],MakeTuple(Fields[1],Fields[2]));
    }
    UE_LOG(LogTemp,Display,TEXT("Ashfall | %d dialogue lines"),Script.Num());
}

FString AAshfallMode::Contact(int32 Job) const
{
    auto* Line=Script.Find(FString::Printf(TEXT("Job%d"),Job));
    return Line ? Line->Key : FString();
}

void AAshfallMode::Silence()
{
    Replies.Reset();
    CurrentCue.Reset();
    Speaker.Reset();
    Subtitle.Reset();
    LineLeft=0;
    FX->Say(FString());
}

void AAshfallMode::Speak(FString Clip,bool OverRadio)
{
    Replies.Reset();
    CurrentCue=Clip;
    auto* Line=Script.Find(Clip);
    if (!Line)
    {
        UE_LOG(LogTemp,Error,TEXT("Unknown dialogue cue %s"),*Clip);
        Silence();
        return;
    }
    Speaker=Line->Key;
    Subtitle=Line->Value;
    Radio=OverRadio;
    FX->DialogueGain(Book->VoiceLevel);
    LineLeft=FX->Say((OverRadio ? TEXT("Air"):TEXT("VO"))+Clip);
}

void AAshfallMode::ContinueWith(FString Cue)
{
    if (LineLeft>0) Replies.Add(MoveTemp(Cue));
}

void AAshfallMode::Dialogue(float Dt)
{
    FX->DialogueGain(Book->VoiceLevel);
    CallCooldown=FMath::Max(0.f,CallCooldown-Dt);
    if (LineLeft>0 && (LineLeft-=Dt)<=0)
    {
        if (State==EPhase::Contact && WorldLife.Talking && CurrentCue.StartsWith(TEXT("Reply")))
            WorldLife.HeardReply(*this,CurrentCue);
        if (!Replies.IsEmpty())
        {
            TArray<FString> Rest=MoveTemp(Replies);
            Speak(Rest[0],Radio);
            Rest.RemoveAt(0);
            Replies=MoveTemp(Rest);
        }
        else
        {
            CurrentCue.Reset();
            Speaker.Reset();
            Subtitle.Reset();
        }
    }
    // Narration follows the sequence clock, independently of time dilation
    // from hits. The cinematic captions are laid out by AVisor::Story.
    constexpr float MemoryAt[]={1,5,10,16,24,30.5f,35.5f};
    constexpr float LeaveAt[]={0,4.5f,9.5f};
    if (State==EPhase::Memory && StoryLine<UE_ARRAY_COUNT(MemoryAt) && Elapsed>=MemoryAt[StoryLine])
        Speak(FString::Printf(TEXT("Memory%d"),StoryLine++),false);
    if (State==EPhase::Departure && StoryLine<UE_ARRAY_COUNT(LeaveAt) && Elapsed>=LeaveAt[StoryLine])
        Speak(FString::Printf(TEXT("Leave%d"),StoryLine++),false);
}

void AAshfallMode::FieldCall()
{
    if (State!=EPhase::Pilot || LineLeft>0) return;
    if (!Called)
    {
        const TCHAR* Cue=nullptr;
        if (Active==1 && Cargo) Cue=TEXT("Recorder");
        if (Active==9 && Ambush>0 && Remaining(10)>0) Cue=TEXT("Ambush");
        if (Active==8 && Remaining(8)==1) Cue=TEXT("ShieldDown");
        if (Active>=10 && Remaining(FOperations::Site)>0)
        {
            if (Active==19 && Ops.Step==2) Cue=TEXT("Chief");
            if (Active==29 && Ops.Step==4) Cue=TEXT("Captain");
            if (Active==39 && Ops.Step==5) Cue=TEXT("Marshal");
        }
        if (Cue)
        {
            Speak(Cue);
            Called=true;
            return;
        }
    }
    if (Pilot->HP<Pilot->MaxHP*.25f && Pilot->HP>0 && CallCooldown<=0)
    {
        Speak(TEXT("Critical"));
        CallCooldown=70.f;
    }
}
