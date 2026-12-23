#include "Ashfall.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Runs after the campaign flight test with an isolated in-memory pilot.
// Use normal input processing for both menus and the actual combat / world
// clock for encounters. Travel between regions and long timers are accelerated.
void AAshfallMode::BasinTest()
{
    auto& Life=WorldLife;
    auto& War=Life.War;
    const int Step=Frame/4-153;
    auto Fail=[&](const TCHAR* Why)
    {
        UE_LOG(LogTemp,Error,TEXT("FLIGHT TEST FAIL basin %d | %s"),Step,Why);
        FPlatformMisc::RequestExit(false);
    };
    auto Tap=[&](FKey Key)
    {
        for (bool Down:{true,false})
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    };
    auto Travel=[&](FVector P,float Yaw=0)
    {
        Pilot->SetActorLocationAndRotation(P,FRotator(0,Yaw,0));
        Pilot->Look=FRotator(-9,Yaw,0);
        Pilot->Drift=FVector::ZeroVector;
        Pilot->Vertical=0;
    };
    auto Reload=[&]()
    {
        TArray<uint8> Data;
        if (!UGameplayStatics::SaveGameToMemory(Book,Data)) return false;
        auto* Copy=Cast<URigLog>(UGameplayStatics::LoadGameFromMemory(Data));
        if (!Copy || Copy->Claims!=Book->Claims || Copy->WarTurn!=Book->WarTurn ||
            Copy->Assault!=Book->Assault || Copy->BattleHP!=Book->BattleHP || Copy->WarClock!=Book->WarClock ||
            Copy->Support!=Book->Support || Copy->Heat!=Book->Heat || Copy->Rescues!=Book->Rescues ||
            Copy->SignalClock!=Book->SignalClock || Copy->SupplyClock!=Book->SupplyClock ||
            Copy->Hunters!=Book->Hunters || Copy->Scrap!=Book->Scrap || Copy->Mods!=Book->Mods ||
            Copy->PursuitClock!=Book->PursuitClock || Copy->RoadTime!=Book->RoadTime ||
            Copy->BypassTime!=Book->BypassTime || Copy->Purchases!=Book->Purchases ||
            Copy->Traded!=Book->Traded || Copy->Heard!=Book->Heard ||
            Copy->PoserDefeatedCycle!=Book->PoserDefeatedCycle) return false;
        Book=Copy;
        return true;
    };
    auto Clear=[&](int Site)
    {
        for (auto& Unit:Band) if (Unit->Site==Site && Unit->HP>0)
        {
            Unit->Guard=false;
            Damage(Unit,5000,Pilot->Center());
        }
    };
    if (FParse::Param(FCommandLine::Get(),TEXT("AshBasinShots")) &&
        (Step==3 || Step==5 || Step==7 || Step==9 || Step==12 || Step==14 || Step==16 || Step==20 || Step==24 || Step==27 || Step==32 ||
         Step==37 || Step==39 || Step==40 || Step==43 || Step==45 || Step==47 || Step==49 || Step==51 || Step==53 || Step==55 || Step==58))
    {
        const FString Path=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/
            FString::Printf(TEXT("Basin-%02d.png"),Step));
        FScreenshotRequest::RequestScreenshot(Path,false,false);
    }
    switch (Step)
    {
    case 1:
        if (!Life.Enabled || Book->Claims.Num()!=4 || !Life.Visible(4) || Life.Visible(8) ||
            Book->RoadTime<=0 || Book->BypassTime<=0) return Fail(TEXT("Initial migration and caravans"));
        for (int32 I=0;I<6;++I)
            if (Life.Point(*this,I).ContainsNaN() || Life.Name(I).IsEmpty() || Life.Agent(I).IsEmpty())
                return Fail(TEXT("Missing contact"));
        Tap(EKeys::M);
        break;
    case 2:
        if (State!=EPhase::Basin || Life.Row!=0) return Fail(TEXT("Map shortcut"));
        Tap(EKeys::Down);break;
    case 3:
        if (Life.Row!=1) return Fail(TEXT("Map navigation"));
        break;
    case 4:
        Tap(EKeys::Gamepad_FaceButton_Bottom);break;
    case 5:
        if (State!=EPhase::Pilot || Life.Pin!=1 || !Destination().Equals(Life.Stations.Location(1)))
            return Fail(TEXT("Tracking"));
        Life.Pin=0;
        Travel(Life.Point(*this,0)+FVector(2150,-1180,0),151);
        break;
    case 7:
        if (Life.Nearby!=0) return Fail(TEXT("Settlement approach"));
        break;
    case 8:
        Tap(EKeys::I);
        break;
    case 9:
        if (State!=EPhase::Contact || Life.Vendor!=0 || Speaker!=TEXT("Beck") || Radio)
            return Fail(TEXT("Clean NPC dialogue"));
        break;
    case 10:
        Tap(EKeys::V);break;
    case 11:
        if (!Life.Talking || Subtitle!=Script.FindRef(TEXT("Talk0")).Value || Radio) return Fail(TEXT("Conversation"));
        Tap(EKeys::BackSpace);
        break;
    case 12:
        if (Life.Talking || Life.Vendor!=0) return Fail(TEXT("Return to workshop"));
        Life.Choice=2; Life.Buy(*this);
        if (Book->Parts!=13 || Book->Scrap!=1) return Fail(TEXT("Forge recipe"));
        Life.Choice=3;
        Life.Buy(*this);
        if (Book->Scrap!=1 || Book->Mods!=0) return Fail(TEXT("Unaffordable recipe charged"));
        Life.Choice=2; Life.Buy(*this);
        Life.Choice=3; Life.Buy(*this); Life.Buy(*this);
        if (Book->Mods!=1 || Book->Parts!=10 || Book->Scrap || Book->Credits!=1850)
            return Fail(TEXT("Installed twice or incorrect payment"));
        Life.Choice=4;
        Life.Buy(*this);
        if (Book->Claims[0]!=1 || Book->Heat!=14 || Life.Stock(*this)[0].Credits!=-210)
            return Fail(TEXT("Supply effect on ownership, warrant, prices"));
        Tap(EKeys::BackSpace);
        break;
    case 13:
        if (State!=EPhase::Pilot) return Fail(TEXT("Contact exit"));
        Life.Pin=4;
        Travel(Life.Point(*this,4)+FVector(-1600,-950,0),30);
        break;
    case 14:
        if (Life.Nearby!=4) return Fail(TEXT("Merchant approach"));
        break;
    case 15:
        Tap(EKeys::Gamepad_DPad_Right);
        break;
    case 16:
    {
        if (State!=EPhase::Contact || Life.Vendor!=4 || Speaker!=TEXT("Jack") || Radio)
            return Fail(TEXT("Trader interaction"));
        const float A=Book->RoadTime, B=Book->BypassTime;
        Life.Stations.Tick(*this,.1f);
        if (A!=Book->RoadTime || Book->BypassTime<=B) return Fail(TEXT("Independent caravan clocks"));
        break;
    }
    case 17:
        Life.Buy(*this); Life.Buy(*this);
        if (Book->Credits!=1670 || Book->Parts!=9 || !Book->Purchases)
            return Fail(TEXT("Trader balance or restock limit"));
        Life.Choice=1; Life.Buy(*this);
        if (Book->Credits!=1710 || Book->Parts!=8 || !Reload())
            return Fail(TEXT("Trade persistence"));
        Tap(EKeys::Gamepad_FaceButton_Right);
        break;
    case 18:
        Silence(); Toast=0;
        Book->SupplyClock=.01f;
        Book->SignalClock=.01f;
        Travel({0,0,466},-173);
        break;
    case 19:
        if (!Life.Visible(6) || !Life.Survivor.IsValid() || !Radio || Book->Purchases)
            return Fail(TEXT("Distress or restock clock"));
        Life.Pin=6;
        Travel(Life.Crash+FVector(1800,0,0),180);
        break;
    case 20:
        if (!Remaining(13)) return Fail(TEXT("Missing ambush"));
        break;
    case 21:
        Pilot->Guard=true;
        Life.Tick(*this,.05f);
        if (Life.Link!=0) return Fail(TEXT("Premature rescue"));
        Clear(13);
        for (int I=0;I<94;++I) Life.Tick(*this,.033f);
        Pilot->Guard=false;
        if (Life.Visible(6) || Book->Rescues!=1 || Book->Scrap!=1 || Book->Credits!=1950 ||
            Life.Pin!=-1 || Life.Survivor.IsValid()) return Fail(TEXT("Recovery payment or cleanup"));
        Dialogue(15);
        if (!Radio || CurrentCue!=TEXT("AirOut")) return Fail(TEXT("Pilot checks on survivor"));
        Dialogue(15);
        if (!Radio || CurrentCue!=TEXT("AirBack")) return Fail(TEXT("Survivor answers"));
        Silence();
        Life.StartCall(*this);
        Life.Mayday=.01f;
        Life.Tick(*this,.033f);
        if (Book->Rescues!=1 || Life.Visible(6)) return Fail(TEXT("Expired beacon"));
        Travel({0,0,466},-175);
        break;
    case 22:
        Silence(); War.Begin(*this,0);
        if (Remaining(12)!=2 || War.Allies.Num()!=2 || War.District!=0) return Fail(TEXT("War deployment"));
        Life.Pin=7;
        Travel(War.Muster+FVector(8050,1280,0),-170);
        break;
    case 24:
        if (!War.Friendly(War.Allies[0].Get())) return Fail(TEXT("Friendly identification"));
        break;
    case 25:
    {
        ADrifter* Red=nullptr;
        for (auto& Unit:Band) if (Unit->Site==12) Red=Unit;
        if (!Red || !War.Prey(*this,*Red)) return Fail(TEXT("Lost war target"));
        Damage(Red,60,Pilot->Center());
        War.Stop(*this);
        if (Remaining(12) || Book->BattleHP.Num()!=4 || Book->Support<40 || !Reload())
            return Fail(TEXT("Battle snapshot"));
        War.Tick(*this,.03f);
        if (War.District!=0 || Remaining(12)!=2) return Fail(TEXT("Battle restore"));
        Clear(12);
        War.Tick(*this,.03f);
        if (Book->Credits!=2310 || Book->Heat!=44 || War.District>=0 || Book->WarTurn!=1)
            return Fail(TEXT("War resolution"));
        War.Begin(*this,0);
        for (auto& A:War.Allies) Damage(A.Get(),5000,Pilot->Center());
        Travel(War.Muster+FVector(37800,0,0));
        War.Tick(*this,.03f);
        if (Book->Claims[0]!=2 || War.District>=0) return Fail(TEXT("Lost territory"));
        War.Begin(*this,3);War.Tick(*this,121.f);
        if (War.District>=0 || Book->WarTurn!=3) return Fail(TEXT("Remote resolution"));
        break;
    }
    case 26:
        Life.Wanted(*this,45);
        Silence();
        Book->PursuitClock=.01f;
        Travel({0,0,466},120);
        break;
    case 27:
        if (Life.HunterCount(*this)!=2 || !Life.Visible(8) || !Radio)
            return Fail(TEXT("Elite warrant"));
        Dialogue(15);
        if (CurrentCue!=TEXT("Debt") || !Radio) return Fail(TEXT("Hunter motive"));
        break;
    case 28:
        Clear(14); Life.Tick(*this,.033f);
        if (Life.Visible(8) || Book->Heat || Book->Hunters!=1 || Book->Credits!=2810 || Book->Scrap!=3)
            return Fail(TEXT("Hunter rewards"));
        Life.Wanted(*this,70); Life.StartHunt(*this);
        Travel({163000,14600,466});
        for (int I=0;I<95;++I) Life.Tick(*this,.033f);
        if (Life.Visible(8) || Book->Heat!=40 || Book->Hunters!=1 || !Reload())
            return Fail(TEXT("Evasion"));
        Tap(EKeys::Tab);
        break;
    case 29:
        if (State!=EPhase::Board) return Fail(TEXT("Dispatch after a pursuit"));
        Tap(EKeys::Gamepad_LeftThumbstick);
        break;
    case 30:
        if (State!=EPhase::Basin) return Fail(TEXT("Controller map shortcut"));
        Tap(EKeys::Gamepad_FaceButton_Right);
        break;
    case 31:
        if (State!=EPhase::Pilot || Life.Pin!=-1) return Fail(TEXT("Unpin"));
        ResetRig();
        State=EPhase::Title;
        Active=0;
        break;
    case 33:
        Tap(EKeys::F);
        break;
    case 34:
        if (State!=EPhase::Pilot || Active!=-1 || Life.Pin!=0 || !Radio) return Fail(TEXT("Free roam deployment"));
        Select(10);
        if (Active!=10 || !Destination().Equals(Ops.Target(*this))) return Fail(TEXT("Pin obscured contract"));
        break;
    case 35:
        if (Active!=10 || Life.Pin!=0 || !Life.Visible(4)) return Fail(TEXT("Basin and operation coexistence"));
        ReleaseJob();
        Silence();
        Life.Pin=-1;
        Book->WarClock=Book->SignalClock=240;
        for (int V=9;V<Life.ContactCount;++V)
            if (!Life.Visible(V) || Life.Name(V).IsEmpty() || Life.Agent(V).IsEmpty() ||
                Life.Point(*this,V).IsNearlyZero()) return Fail(TEXT("Missing pilot on map"));
        Travel(Life.Point(*this,10)+FVector(330,1870,0),-100);
        break;
    case 37:
        if (Life.Nearby!=10) return Fail(TEXT("Approach registry"));
        Tap(EKeys::I);
        break;
    case 38:
        if (!Life.Talking || Life.Vendor!=10 || Speaker!=TEXT("Rusk") || Radio) return Fail(TEXT("Rusk greeting"));
        Tap(EKeys::Enter);
        break;
    case 39:
        if (CurrentCue!=TEXT("AskTags") || Radio || Replies.Num()!=1) return Fail(TEXT("Voiced question"));
        Dialogue(15);
        if (CurrentCue!=TEXT("ReplyTags") || Book->Heard.Num()) return Fail(TEXT("Premature answer"));
        Tap(EKeys::Gamepad_RightThumbstick);
        break;
    case 40:
        if (CurrentCue!=TEXT("AskTags") || Book->Heard.Num()) return Fail(TEXT("Replay and interruption"));
        Dialogue(15); Dialogue(15);
        if (Life.Stock(*this).Num()<2 || Life.Stock(*this)[1].Price!=TEXT("FOLLOW UP")) return Fail(TEXT("No follow-up"));
        Life.Choice=1; Life.Buy(*this); Dialogue(15); Dialogue(15);
        if (!Book->Heard.Contains(FName("Reed")) || !Reload()) return Fail(TEXT("Registry story persistence"));
        Tap(EKeys::BackSpace);
        break;
    case 41:
        if (Life.Talking || !Replies.IsEmpty()) return Fail(TEXT("Interview exit"));
        Travel(Life.Point(*this,12)+FVector(1880,220,0),-173);
        break;
    case 43:
        if (Life.Nearby!=12) return Fail(TEXT("Approach clock"));
        Tap(EKeys::Gamepad_DPad_Right);
        break;
    case 44:
        if (Life.Vendor!=12 || Life.Stock(*this).Num()!=2 || Speaker!=TEXT("Vale")) return Fail(TEXT("New lead at clock"));
        Tap(EKeys::Gamepad_DPad_Down);
        break;
    case 45:
        Life.Buy(*this); Dialogue(15);
        if (CurrentCue!=TEXT("ReplyChute") || Radio) return Fail(TEXT("Cross-contact reply"));
        Dialogue(15);
        Tap(EKeys::Gamepad_FaceButton_Right);
        break;
    case 46:
        Travel(Life.Point(*this,11)+FVector(-1880,-245,0),7.4f);
        break;
    case 47:
        if (Life.Nearby!=11) return Fail(TEXT("Approach lineman"));
        Tap(EKeys::I);
        break;
    case 48:
        if (Life.Vendor!=11 || Speaker!=TEXT("Bell") || Life.Stock(*this).Num()!=2) return Fail(TEXT("Phone contact"));
        Life.Choice=1; Life.Buy(*this); Dialogue(15); Dialogue(15);
        if (!Book->Heard.Contains(FName("Six")) || !Reload()) return Fail(TEXT("Fault reel"));
        Life.Choice=2; Life.Buy(*this); Dialogue(15);
        break;
    case 49:
        if (CurrentCue!=TEXT("ReplyHear")) return Fail(TEXT("Fault reel second reply"));
        Tap(EKeys::Tab);
        break;
    case 50:
        if (!Replies.IsEmpty() || Book->Heard.Contains(FName("Hear"))) return Fail(TEXT("Interrupted reply committed"));
        Life.Pin=9;
        Travel(Life.Point(*this,9),-90);
        break;
    case 51:
        if (!Life.Poser.Watching || Life.Poser.Hostile || Remaining(FPoser::Site) || !Radio || Speaker!=TEXT("Poser"))
            return Fail(TEXT("Poser sight or orders"));
        Travel(FPoser::Start(),-90);
        break;
    case 52:
        Travel((FPoser::Start()+FPoser::End())*.5,-90);
        break;
    case 53:
        if (!Life.Poser.Watching || Life.Poser.Hostile) return Fail(TEXT("Walking the paint"));
        Travel(FPoser::End(),-108);
        break;
    case 54:
        if (!Life.Poser.Passed || Life.Nearby!=9 || CurrentCue!=TEXT("PoserClear")) return Fail(TEXT("Clear crossing"));
        Tap(EKeys::I);
        break;
    case 55:
        if (Life.Vendor!=9 || !Life.Talking || Radio || Speaker!=TEXT("Poser")) return Fail(TEXT("Poser off duty"));
        Tap(EKeys::BackSpace);
        break;
    case 56:
        Travel({0,0,466});
        break;
    case 57:
    {
        // The three stacked containers conceal a detour on the north side.
        const FVector Hidden=FPoser::Start()+FVector(2300,-6900,0);
        Travel(Hidden,-90); Life.Tick(*this,.033f);
        if (!Life.Poser.Rig.IsValid() || Life.Poser.Hostile ||
            !Blocked(Life.Poser.Rig->Center(),Pilot->Center())) return Fail(TEXT("Poser saw through freight"));
        Travel(FPoser::Start()+FVector(650,-9800,0),-104);
        break;
    }
    case 58:
        if (!Life.Poser.Hostile || Remaining(FPoser::Site)!=1 || CurrentCue!=TEXT("PoserFire"))
            return Fail(TEXT("Visible deviation did not provoke Poser"));
        break;
    case 62:
    {
        auto* Guard=Life.Poser.Rig.Get();
        if (!Guard || Guard->HP!=36 || Guard->Guard || (Guard->Burst==0 && Guard->Think<1.f))
            return Fail(TEXT("Poser failed to fire"));
        const int32 Cases=SalvageField.Num();
        for (int I=0;I<3;++I) Damage(Guard,12,Pilot->Center());
        if (Life.Visible(9) || Life.Pin==9 || Remaining(FPoser::Site) || SalvageField.Num()!=Cases+1 ||
            !Radio || CurrentCue!=TEXT("PoserDown") || !Reload()) return Fail(TEXT("Poser defeat and salvage"));
        ResetRig(); Populate();
        Travel(FPoser::Start(),-90);
        break;
    }
    case 63:
    {
        if (Life.Visible(9) || Life.Poser.Rig.IsValid()) return Fail(TEXT("Defeated patrol returned"));
        // Exercise the complete conversation graph from a blank history,
        // including all six original contacts and event-dependent dialogue.
        Book->Heard.Reset();
        Book->Heat=65;
        Life.Claim(*this,0,1);
        for (int32 Job:{1,5,35,38}) SetPaid(Job);
        const int32 Credits=Book->Credits, Parts=Book->Parts;
        for (int Pass=0;Pass<6;++Pass)
        {
            const int32 Count=Book->Heard.Num();
            for (int V:{0,1,2,3,4,5,9,10,11,12})
            {
                Life.OpenContact(*this,V);
                if (V<6) Life.Discuss(*this);
                for (const auto& Topic:Life.Questions(*this))
                {
                    if (Topic.Price==TEXT("HEARD")) continue;
                    Life.Ask(*this,Topic.Action);
                    if (LineLeft<=0 || Radio || Speaker!=TEXT("Reed") || Subtitle!=Topic.Label)
                        return Fail(TEXT("Invalid spoken question"));
                    Dialogue(30);
                    if (LineLeft<=0 || Radio || Speaker!=Life.Agent(V) || Subtitle.IsEmpty())
                        return Fail(TEXT("Invalid answer or voice"));
                    Dialogue(30);
                }
            }
            if (Book->Heard.Num()==Count) break;
        }
        if (Book->Heard.Num()!=33 || Book->Credits!=Credits || Book->Parts!=Parts || !Reload())
            return Fail(TEXT("Incomplete or costly conversation graph"));
        ++Book->Cycle;
        ResetRig(); Populate();
        if (!Life.Visible(9)) return Fail(TEXT("No patrol on new tour"));
        State=EPhase::Pilot;
        Travel(FPoser::Start(),-90);
        Life.Tick(*this,.033f);
        if (!Life.Poser.Rig.IsValid()) return Fail(TEXT("No observer"));
        Life.Poser.Rig->SetActorRotation(FRotator(0,-90,0));
        Travel(FPoser::Start()+FVector(700,-4000,0),-90);
        Life.Tick(*this,.033f);
        if (Life.Poser.Hostile || Life.Poser.Watching) return Fail(TEXT("Observer has rear vision"));
        Life.Poser.Rig->SetActorRotation(FRotator(0,90,0));
        Travel(FPoser::Start()+FVector(0,-4000,0),90);
        Life.Tick(*this,.033f);
        if (!Life.Poser.Watching || Life.Poser.Hostile) return Fail(TEXT("Looking back caused attack"));
        Pilot->Boost=true;
        Life.Tick(*this,.033f);
        if (!Life.Poser.Hostile) return Fail(TEXT("Boost ignored"));
        UE_LOG(LogTemp,Display,TEXT("PILOTS PASS | Rusk, Vale, Bell, Poser, replies, cover, crossing, combat, save"));
        UE_LOG(LogTemp,Display,TEXT("BASIN PASS | markets, upgrades, rescues, war, bounty, persistence"));
        UE_LOG(LogTemp,Display,TEXT("FLIGHT TEST PASS"));
        FPlatformMisc::RequestExit(false);
        break;
    }
    }
}
