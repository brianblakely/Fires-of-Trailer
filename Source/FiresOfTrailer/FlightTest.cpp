#include "Ashfall.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"

namespace
{
// Use the actual Unreal save serializer, without opening a player slot.
bool ReloadTour(AAshfallMode& M)
{
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(M.Book,Bytes)) return false;
    auto* Copy=Cast<URigLog>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!Copy || Copy->SignedOff!=M.Book->SignedOff || Copy->Operations!=M.Book->Operations ||
        Copy->Recovered!=M.Book->Recovered || Copy->Cycle!=M.Book->Cycle ||
        Copy->Credits!=M.Book->Credits || Copy->Parts!=M.Book->Parts ||
        Copy->Evacuated!=M.Book->Evacuated || Copy->Tier!=M.Book->Tier || Copy->Fit!=M.Book->Fit ||
        Copy->Sensitivity!=M.Book->Sensitivity || Copy->InvertY!=M.Book->InvertY ||
        Copy->Captions!=M.Book->Captions || Copy->VoiceLevel!=M.Book->VoiceLevel) return false;
    M.Book=Copy;
    return true;
}

const TCHAR* CheckOperation(AAshfallMode& M,int32 Job);

// Exercise both menu and field routing even in the headless -nosound build.
const TCHAR* CheckDispatchVoice(AAshfallMode& M,int32 Job)
{
    const FString Contact=M.Contact(Job);
    const FString Briefing=FString::Printf(TEXT("Job%d"),Job);
    M.Silence();
    M.Speak(Briefing,false);
    if (Contact.IsEmpty() || M.Speaker!=Contact || M.Subtitle.IsEmpty() || M.Radio || M.LineLeft<=0)
        return TEXT("Missing dispatch briefing or incorrect speaker");
    const FString Caption=M.Subtitle;
    M.Silence();
    M.Speak(Briefing,true);
    if (M.Speaker!=Contact || M.Subtitle!=Caption || !M.Radio || M.LineLeft<=0)
        return TEXT("Radio and menu briefings disagree");
    M.Silence();
    M.Speak(FString::Printf(TEXT("Paid%d"),Job));
    if (M.Speaker.IsEmpty() || M.Subtitle.IsEmpty() || !M.Radio || M.LineLeft<=0)
        return TEXT("Missing payment transmission");
    M.Silence();
    return nullptr;
}
}

// -AshVerify uses a fresh log and the ordinary player Tick path. Leave time
// between actions for the controller to process its buffered input events.
void AAshfallMode::FlightTest()
{
    constexpr int32 PunchFrame=23*4;
    constexpr int32 KneeFrame=64*4;
    constexpr int32 BasinJobs=(1<<10)-1;
    ++Frame;
    const bool CheckStrike=Frame>PunchFrame && Frame<PunchFrame+12;
    const bool CheckCombo=Frame>KneeFrame && Frame<KneeFrame+36;
    if (Frame%4!=0 && !CheckStrike && !CheckCombo) return;
    if (Frame/4>153) {BasinTest();return;}

    auto Fail = [this](const TCHAR* Reason)
    {
        UE_LOG(LogTemp, Error, TEXT("FLIGHT TEST FAIL at step %d (frame %d) | %s"), Frame/4, Frame, Reason);
        FPlatformMisc::RequestExit(false);
    };
    auto Key = [this](FKey K, bool Down)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(
            K, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
    };
    auto Tap = [&](FKey K) { Key(K,true); Key(K,false); };
    auto Travel = [this](FVector At)
    {
        Pilot->Drift = FVector::ZeroVector;
        Pilot->Vertical = 0;
        Pilot->SetActorLocation(At);
    };
    auto Opponent = [this](int32 Site,bool Leader=false) -> ADrifter*
    {
        for (auto& Unit:Band)
            if (Unit->Site==Site && Unit->Ace==Leader && Unit->HP>0) return Unit.Get();
        return nullptr;
    };
    auto InReach = [this](ADrifter& Enemy)
    {
        Enemy.SetActorLocation(Pilot->GetActorLocation()+Pilot->GetActorForwardVector()*900.);
        Enemy.Drift=FVector::ZeroVector;
        Enemy.Vertical=0;
    };
    auto MoveColumn = [&](double Distance)
    {
        const FVector Along=Jobs[5].At.GetSafeNormal2D()*Distance;
        for (auto& H:Haulers)
            if (H->HP>0) H->SetActorLocation(H->GetActorLocation()+Along);
        Travel(Destination()+FVector(0,-1400,0));
        Contracts(1.f/30);
    };

    // At 30 fps inspect every frame around contact, including the final
    // windup frame. Hold the moving patrol at 9 m without pre-stunning it.
    if (CheckStrike)
    {
        ADrifter& Target=*Band[0];
        if (Pilot->Pulse<=0)
        {
            if (Frame>=PunchFrame+3) return Fail(TEXT("F did not start the pile driver"));
        }
        else if (!FMath::IsNearlyEqual(Pilot->Pulse+(3.f-Pilot->Pile),.68f,.034f))
            return Fail(TEXT("Pile driver windup duration"));

        if (Pilot->Pulse<=0 || Pilot->Pulse>.68f-.225f)
        {
            if (Target.HP!=Target.MaxHP || Target.Stun>0)
                return Fail(TEXT("Pile driver struck before contact"));
            InReach(Target);
        }
        else if (Target.HP!=Target.MaxHP-98 || Target.Stun<=1.7f)
            return Fail(TEXT("Pile driver contact damage or stun"));
        return;
    }
    if (CheckCombo)
    {
        // Use the drydock ace so both strikes can land without overkill.
        // Queue F on the first frame of knee contact, before recovery allows it.
        auto* Ace=Opponent(3,true);
        if (!Ace) return Fail(TEXT("Lost combo target"));
        InReach(*Ace);
        if (Frame>=KneeFrame+3 && Pilot->KneeLock<=0)
            return Fail(TEXT("X did not launch the knee"));
        if (Pilot->KneeLock<=0 || Pilot->Knee>.51f)
        {
            if (Ace->HP!=Ace->MaxHP || Ace->Stun>0 || Pilot->Chain>0)
                return Fail(TEXT("Knee landed during windup"));
            if (Pilot->Knee>.51f && Pilot->Knee<.62f && (Pilot->Ground || Pilot->Vertical<=0))
                return Fail(TEXT("Knee did not leave the ground"));
        }
        else if (Pilot->Pulse>.455f || Pilot->Pulse<=0)
        {
            if (Ace->HP!=Ace->MaxHP-54 || Ace->Stun<=0 || Pilot->Chain<=0)
                return Fail(TEXT("Knee contact damage or combo window"));
            if (FMath::IsNearlyEqual(Pilot->Chain,1.38f))
            {
                if (Pilot->Knee<=.34f || HitStop<=0) return Fail(TEXT("Knee impact timing"));
                Tap(EKeys::F);
            }
            if (Pilot->Pulse>0 && Pilot->Knee>=.34f)
                return Fail(TEXT("Buffered strike bypassed knee recovery"));
        }
        else if (Ace->HP!=Ace->MaxHP-54-159 || Pilot->Chain>0 || Ace->Stun<=1.6f)
            return Fail(TEXT("Buffered pile driver damage, stun or chain consumption"));
        return;
    }

    // One operation per test step so the world can retire actors between contracts.
    constexpr int32 FirstRoute=113;
    const int32 Job=10+Frame/4-FirstRoute;
    if (Job>=10 && Job<40)
    {
        if (const TCHAR* Reason=CheckOperation(*this,Job))
        {
            UE_LOG(LogTemp,Error,TEXT("Contract %d (%s) | active %d, stage %d, credits %d"),
                   Job+1,*Jobs[Job].Name,Active,Ops.Step,Book->Credits);
            return Fail(Reason);
        }
        return;
    }
    switch (Frame/4)
    {
    case 1:
        if (!PC || !Book || State!=EPhase::Title || Active!=0 || Automated ||
            Pilot->Bones.Num()!=13 || Jobs.Num()!=40 || Book->Operations || Remaining(0)!=2 || SalvageField.Num()!=24 ||
            !Haulers.IsEmpty() || Ambush || Remaining(10) ||
            Band.Num()!=22 || Remaining(8)!=3 || Tanks.Num()!=3 || Beacons.Num()!=3 || CoreClear())
            return Fail(TEXT("Unexpected initial world"));
        for (const auto& Bone : Pilot->Bones)
            if (!Bone.Value || !Bone.Value->GetStaticMesh()) return Fail(TEXT("Missing rig mesh"));
        Tap(EKeys::SpaceBar);
        break;
    case 2:
        if (State!=EPhase::Memory) return Fail(TEXT("Prologue did not start"));
        Tap(EKeys::Enter);
        break;
    case 3:
        if (State!=EPhase::Pilot) return Fail(TEXT("Could not enter pilot mode"));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,6.f,1));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY,IE_Axis,3.f,1));
        Key(EKeys::W,true);
        break;
    case 4:
        if (FMath::IsNearlyEqual(Pilot->Look.Yaw,6.5) || FMath::IsNearlyEqual(Pilot->Look.Pitch,-7.))
            return Fail(TEXT("Mouse look"));
        if (Pilot->Boost || Pilot->GetActorLocation().Size2D()<=0)
            return Fail(TEXT("Walking from the depot"));
        Key(EKeys::LeftShift,true);
        Key(EKeys::SpaceBar,true);
        Key(EKeys::LeftMouseButton,true);
        Tap(EKeys::Q);
        Tap(EKeys::C);
        break;
    case 5:
        if (!Pilot->Boost || Pilot->Energy>=100 || Pilot->Vertical<=0 || Pilot->Drift.X<=0)
            return Fail(TEXT("Boost or lift"));
        if (Pilot->Heat<=0 || Pilot->Launch<=0) return Fail(TEXT("Cannon or missiles"));
        if (!Pilot->Cockpit || !Pilot->IsHidden()) return Fail(TEXT("Cockpit view"));
        Key(EKeys::W,false);
        Key(EKeys::LeftShift,false);
        Key(EKeys::SpaceBar,false);
        Key(EKeys::LeftMouseButton,false);
        Key(EKeys::RightMouseButton,true);
        Tap(EKeys::C);
        break;
    case 6:
        if (Pilot->IsHidden() || Pilot->Cockpit || !Pilot->Guard) return Fail(TEXT("Chase view or shield"));
        Damage(Pilot,25,Destination());
        if (Pilot->HP!=100) return Fail(TEXT("Shield did not absorb damage"));
        Key(EKeys::RightMouseButton,false);
        break;
    case 7:
    {
        auto* Freight=SalvageField.FindByPredicate([](const FSalvage& Item){return Item.ID==0;});
        if (!Freight) return Fail(TEXT("Missing depot freight"));
        Travel(Freight->Where+FVector(0,0,215));
        Tap(EKeys::E);
        break;
    }
    case 8:
        if (Book->Parts!=2 || Book->Recovered!=1) return Fail(TEXT("Freight salvage"));
        Damage(Pilot,25,Destination());
        if (Pilot->HP!=75) return Fail(TEXT("Hull damage"));
        Tap(EKeys::R);
        break;
    case 9:
        if (Book->Parts!=1 || Pilot->HP!=100) return Fail(TEXT("Field repair"));
        for (const auto& Enemy : Band)
        {
            if (Enemy->Site!=0) continue;
            if (!Destination().Equals(Enemy->Center())) return Fail(TEXT("Rail patrol waypoint"));
            Damage(Enemy,1000,Pilot->Center());
        }
        break;
    case 10:
    {
        if (Book->SignedOff!=1 || Book->Credits!=300) return Fail(TEXT("Railhead payment"));
        const auto* Wreck = SalvageField.FindByPredicate([](const FSalvage& Item){return Item.ID<0;});
        if (!Wreck) return Fail(TEXT("No wreck dropped"));
        Travel(Wreck->Where+FVector(0,0,215));
        Tap(EKeys::E);
        break;
    }
    case 11:
        if (Book->Parts!=4) return Fail(TEXT("Wreck salvage"));
        Tap(EKeys::G);
        break;
    case 12:
        if (Book->Tier!=1 || Pilot->HP!=120 || Book->Credits!=100 || Book->Parts!=0)
            return Fail(TEXT("Refit cost or armor"));
        Tap(EKeys::Tab);
        break;
    case 13:
        if (State!=EPhase::Board) return Fail(TEXT("Dispatch board"));
        Tap(EKeys::Two);
        break;
    case 14:
        if (State!=EPhase::Pilot || Active!=1 || !Destination().Equals(Jobs[1].At))
            return Fail(TEXT("Recorder waypoint"));
        Travel(Destination());
        break;
    case 15:
        if (!Cargo || Destination().Size2D()>=100) return Fail(TEXT("Recorder return waypoint"));
        Travel(Destination());
        break;
    case 16:
        if (Cargo || Book->SignedOff!=3) return Fail(TEXT("Recorder delivery"));
        Select(2);
        Contracts(1.f);
        if (Progress!=0 || !Destination().Equals(Jobs[2].At)) return Fail(TEXT("Floodgate radius"));
        Travel(Destination());
        Contracts(24.f);
        if (Progress!=24 || Active!=2) return Fail(TEXT("Floodgate timer"));
        Contracts(1.f);
        if (Book->SignedOff!=7) return Fail(TEXT("Floodgate completion"));
        Select(3);
        for (const auto& Enemy : Band)
            if (Enemy->Ace && Enemy->Center().Equals(Destination())) Damage(Enemy,1000,Pilot->Center());
        break;
    case 17:
    case 18:
    case 19:
        if (Book->SignedOff!=15) return Fail(TEXT("Command rig bounty"));
        if (Frame/4==17) Select(4);
        Travel(Destination()+FVector(0,0,215));
        Tap(EKeys::E);
        break;
    case 20:
        if (!CoreClear() || Book->SignedOff!=31 || Book->Credits!=2280 || Book->Parts!=6 || Active!=-1)
            return Fail(TEXT("Relay salvage or final balance"));
        Damage(Pilot,1000,Jobs[4].At);
        break;
    case 21:
        if (State!=EPhase::Lost) return Fail(TEXT("Destruction"));
        Tap(EKeys::Enter);
        break;
    case 22:
        if (State!=EPhase::Pilot || Pilot->HP!=120 || Pilot->GetActorLocation().Size2D()>100 ||
            Book->SignedOff!=31 || Band.Num()!=10 || Remaining(0)!=0 ||
            Remaining(5)!=2 || Remaining(6)!=2 || Remaining(7)!=3 || Remaining(8)!=3)
            return Fail(TEXT("Rebuild or contract persistence"));
        Tap(EKeys::N);
        break;
    case 23:
        if (Book->Cycle!=2 || Active!=0 || Book->SignedOff || Book->Recovered ||
            Book->Tier!=1 || Remaining(0)!=2 || SalvageField.Num()!=24 || Band.Num()!=22)
            return Fail(TEXT("New tour"));
        InReach(*Band[0]);
        Tap(EKeys::F);
        break;
    case 26:
        if (Band[0]->HP!=Band[0]->MaxHP-98 || Band[0]->Stun<=1.7f)
            return Fail(TEXT("Pile driver did not land exactly once"));
        Damage(Band[0],Band[0]->HP,Pilot->Center());
        break;
    case 27:
        if (Band[0]->HP!=0 || Band[0]->Collapse<=0 || Band[0]->GetActorEnableCollision() ||
            Band[0]->Bones["Head"]->GetAttachParent() || Band[0]->Bones["ForeR"]->GetAttachParent())
            return Fail(TEXT("Wreck breakup"));
        break;
    case 34:
        if (Band[0]->Collapse<.9f || Band[0]->Bones["Hip"]->GetRelativeLocation().Z>-220 ||
            Remaining(0)!=1 || SalvageField.Num()!=25)
            return Fail(TEXT("Wreck collapse or salvage drop"));
        Book->SignedOff=31;
        Active=-1;
        ResetRig();
        Populate();
        break;
    case 35:
        if (!CoreClear() || Band.Num()!=10 || Remaining(9)) return Fail(TEXT("Core-only evacuation roster"));
        Tap(EKeys::V);
        break;
    case 36:
    case 37:
        if (Wave!=Frame/4-35 || Remaining(9)!=2 || Remaining(5)!=2) return Fail(TEXT("Evacuation drop"));
        for (auto& Unit:Band) if (Unit->Site==9) Damage(Unit,1000,Pilot->Center());
        Reinforcements=0;
        break;
    case 38:
        if (State!=EPhase::Departure || !Book->Evacuated || Wave || Book->Credits!=3130)
            return Fail(TEXT("Evacuation completion"));
        Tap(EKeys::Enter);
        break;
    case 39:
        if (State!=EPhase::Pilot || Book->Credits!=3130 || Remaining(9) || Remaining(5)!=2)
            return Fail(TEXT("Return to free roam"));
        Tap(EKeys::Tab);
        break;
    case 40:
        if (State!=EPhase::Board || Page!=0 || Book->Fit || Pilot->Fit)
            return Fail(TEXT("Depot loadout page"));
        Tap(EKeys::B);
        break;
    case 41:
        if (Book->Fit!=1 || Pilot->Fit!=1 || State!=EPhase::Board || Pilot->Kit.IsEmpty())
            return Fail(TEXT("Shrike equipment"));
        Tap(EKeys::B);
        break;
    case 42:
        if (Book->Fit!=2 || Pilot->Fit!=2 || Pilot->Kit.IsEmpty()) return Fail(TEXT("Siege equipment"));
        Damage(Pilot,25,Jobs[5].At);
        if (!FMath::IsNearlyEqual(Pilot->HP,Pilot->MaxHP-19.5f)) return Fail(TEXT("Siege armor reduction"));
        Tap(EKeys::B);
        Tap(EKeys::Z);
        break;
    case 43:
        if (Book->Fit!=3 || Pilot->Fit!=3 || Page!=1 || State!=EPhase::Board ||
            Pilot->Struts.Num()!=23 || Pilot->Bones["ThighL"]->IsVisible())
            return Fail(TEXT("Bastion chassis or frontier page"));
        for (const auto& Joint:Pilot->Struts)
            if (!Joint || !Joint->IsRegistered() || Joint->GetNumSections()<1)
                return Fail(TEXT("Bastion joint has no renderable section"));
        Lance(*Pilot,nullptr,true,.43f);
        if (!FMath::IsNearlyEqual(Pilot->Capacitor,.43f/.87f) || Pilot->Discharge || Pilot->Heat)
            return Fail(TEXT("Lance charge rate or early discharge"));
        Lance(*Pilot,nullptr,false,.03f);
        if (Pilot->Capacitor || Pilot->Discharge || Pilot->Heat)
            return Fail(TEXT("Releasing fire should cancel a partial charge"));
        Tap(EKeys::B);
        Tap(EKeys::Six);
        break;
    case 44:
        if (Book->Fit || Pilot->Fit || !Pilot->Struts.IsEmpty() || !Pilot->Bones["ThighL"]->IsVisible() ||
            Pilot->Kit.IsEmpty() || Pilot->Packed!=3)
            return Fail(TEXT("Equipment wrap or rack restoration"));
        if (State!=EPhase::Pilot || Active!=5 || Progress || !InFrontier() || Beacons.Num()!=3)
            return Fail(TEXT("Tower contract selection"));
        for (int I=0;I<3;++I)
        {
            const FVector Point=TargetPoint(I);
            if (Stage!=I || !Point.Equals(Destination()) || !Beacons[I] ||
                !Point.Equals(Beacons[I]->GetActorLocation())) return Fail(TEXT("Tower position or sequence"));
            Travel(Point+FVector(770,0,0));
            Contracts(1.f);
            if (Progress!=1 || Stage!=I) return Fail(TEXT("Tower linked too early"));
            Travel(Point+FVector(2500,0,0));
            Contracts(.5f);
            if (!FMath::IsNearlyEqual(Progress,.65f)) return Fail(TEXT("Tower range decay"));
            Travel(Point+FVector(770,0,0));
            Contracts(1.36f);
        }
        if (Stage || Progress || Active!=-1 || Book->Credits!=3970 || Book->SignedOff!=63)
            return Fail(TEXT("Tower completion"));
        Tap(EKeys::Tab);
        break;
    case 45:
        if (State!=EPhase::Board) return Fail(TEXT("Dispatch after towers"));
        Tap(EKeys::Seven);
        break;
    case 46:
    case 47:
    {
        const bool Second=Frame/4==47;
        auto* Thief=Opponent(6);
        if (Active!=6 || !Thief || !Destination().Equals(Thief->Center()) ||
            Remaining(6)!=(Second ? 1 : 2) || Book->Credits!=3970 ||
            (Book->Recovered&0x3000)!=(Second ? 0x1000 : 0))
            return Fail(TEXT("Flight core progression"));
        Damage(Thief,1000,Pilot->Center());
        const auto* Core=SalvageField.FindByPredicate([Second](const FSalvage& Item)
            {return Item.ID==(Second ? 13 : 12);});
        if (!Core || !Destination().Equals(Core->Where)) return Fail(TEXT("Thief dropped the wrong core"));
        Travel(Core->Where+FVector(0,0,215));
        Tap(EKeys::E);
        break;
    }
    case 48:
        if (Active!=-1 || (Book->Recovered&0x3000)!=0x3000 || Book->SignedOff!=127 ||
            Book->Credits!=4935 || Book->Parts!=10 || Pilot->Packed!=4)
            return Fail(TEXT("Core delivery payout or rack capacity"));
        Travel({0,0,466});
        Select(7);
        if (Active!=7 || Cracked || Tanks.Num()!=3 || Integrity.Num()!=3)
            return Fail(TEXT("Fuel cell contract"));
        for (int I=0;I<3;++I)
        {
            if (!Tanks[I] || !Tanks[I]->GetActorLocation().Equals(Destination()))
                return Fail(TEXT("Fuel cell waypoint"));
            const FVector Point=Destination();
            BlastTank(Point+FVector(0,0,2000),100);
            if (Integrity[I]!=60) return Fail(TEXT("Fuel splash range"));
            HitTank(Tanks[I],15);
            if (Integrity[I]!=45 || Cracked!=I) return Fail(TEXT("Partial tank damage"));
            BlastTank(Point,52);
            BlastTank(Point,52);
            if (Tanks[I] || Cracked!=I+1) return Fail(TEXT("Duplicate or missing detonation"));
            Contracts(.1f);
            if (I<2 && Active!=7) return Fail(TEXT("Early fuel payment"));
        }
        if (Active!=-1 || Book->SignedOff!=255 || Book->Credits!=5955)
            return Fail(TEXT("Fuel contract completion"));
        break;
    case 49:
    {
        Select(8);
        auto* Boss=Opponent(8,true);
        if (Active!=8 || !Boss || Remaining(8)!=3) return Fail(TEXT("Commander roster"));
        for (int Links=2;Links>0;--Links)
        {
            auto* Escort=Opponent(8);
            if (!Escort || !Destination().Equals(Escort->Center())) return Fail(TEXT("Shield link waypoint"));
            Damage(Boss,1000,Pilot->Center());
            if (Boss->HP!=Boss->MaxHP) return Fail(TEXT("Commander vulnerable before shield links cut"));
            Damage(Escort,1000,Pilot->Center());
            if (Remaining(8)!=Links) return Fail(TEXT("Shield link removal"));
        }
        if (!Destination().Equals(Boss->Center())) return Fail(TEXT("Commander waypoint after shield drop"));
        Damage(Boss,1000,Pilot->Center());
        if (Remaining(8)) return Fail(TEXT("Commander immune without shield links"));
        break;
    }
    case 50:
        if (!CoreClear() || Book->SignedOff!=511 || Book->Credits!=7435 || !Book->Evacuated || Active!=-1)
            return Fail(TEXT("Nine-contract completion"));
        Select(8);
        if (Active!=-1 || Book->Credits!=7435) return Fail(TEXT("Mission paid twice"));
        Tap(EKeys::Tab);
        break;
    case 51:
        if (State!=EPhase::Board) return Fail(TEXT("Dispatch after Crownfall"));
        Tap(EKeys::Zero);
        break;
    case 52:
        if (State!=EPhase::Pilot || Active!=9 || Haulers.Num()!=3 || Stage || Progress || Ambush ||
            Remaining(10) || !Destination().Equals(Haulers[0]->GetActorLocation()))
            return Fail(TEXT("Long haul key, rendezvous or premature departure"));
        for (int I=0;I<Haulers.Num();++I)
            if (Haulers[I]->Packed!=(5+I)/2 || Haulers[I]->Kit.IsEmpty())
                return Fail(TEXT("Lifter cargo rack"));
        MoveColumn(0);
        if (Stage!=1 || Ambush || Remaining(10)) return Fail(TEXT("Escort rendezvous"));
        MoveColumn(8100);
        if (Ambush!=1 || Remaining(10)!=2 || Progress<.15f || Progress>.18f)
            return Fail(TEXT("First raider wave"));
        Tap(EKeys::Tab);
        break;
    case 53:
    {
        auto* Raider=Opponent(10);
        if (State!=EPhase::Board || Page!=1 || Row!=4 || !Raider || Haulers.Num()!=3)
            return Fail(TEXT("Dispatch did not retain the fifth frontier row"));
        Pinned=Lock=Raider;
        // Keep a neutral round in flight to catch indiscriminate cleanup.
        const FVector Above=Pilot->Center()+FVector(0,0,33000);
        Rounds.Reset();
        Rounds.Add(FShell{Above,FVector::UpVector,Raider,Pilot,3,false});
        Rounds.Add(FShell{Above,FVector::UpVector,Pilot,Haulers[1],3,false});
        Rounds.Add(FShell{Above,FVector::UpVector,Pilot,nullptr,3,false});
        Tap(EKeys::BackSpace);
        break;
    }
    case 54:
        if (State!=EPhase::Pilot || Active!=-1 || Stage || Progress || Ambush || !Haulers.IsEmpty() ||
            Remaining(10) || Pinned || Lock || Rounds.Num()!=1 || Rounds[0].Target || Rounds[0].Source!=Pilot)
            return Fail(TEXT("Escort cancellation left targets or shells behind"));
        Select(9);
        if (Haulers.Num()!=3) return Fail(TEXT("Escort reissue"));
        MoveColumn(0);
        MoveColumn(8100);
        for (auto& H:Haulers) Damage(H,1000,Pilot->Center());
        Contracts(.03f);
        if (Active!=-1 || Stage || Progress || Ambush || !Haulers.IsEmpty() || Remaining(10) ||
            Book->Credits!=7435 || Book->Parts!=10 || Book->SignedOff!=511)
            return Fail(TEXT("Losing every hauler did not abort without payment"));
        Select(9);
        if (Haulers.Num()!=3 || Progress) return Fail(TEXT("Fresh escort after losing cargo"));
        MoveColumn(0);
        break;
    case 55:
    {
        MoveColumn(8100);
        if (Ambush!=1 || Remaining(10)!=2) return Fail(TEXT("Missing ambush on escort retry"));
        MoveColumn(26500);
        if (Ambush!=1 || Remaining(10)!=2) return Fail(TEXT("Overlapping escort waves"));
        for (auto& R:Band) if (R->Site==10) Damage(R,1000,Pilot->Center());
        Contracts(.03f);
        if (Ambush!=2 || Remaining(10)!=3 || !Band.ContainsByPredicate([](const auto& R)
            {return R->HP>0 && R->Site==10 && R->Fit==3 && R->Struts.Num()==23;}))
            return Fail(TEXT("Missing Bastion in second ambush"));
        Damage(Haulers[0],1000,Pilot->Center());
        if (!Destination().Equals(Haulers[1]->GetActorLocation())) return Fail(TEXT("Escort lead handover"));
        MoveColumn(18100);
        if (Active!=9 || Progress!=1 || Book->Credits!=7435) return Fail(TEXT("Paid with live raiders"));
        for (auto& R:Band) if (R->Site==10) Damage(R,1000,Pilot->Center());
        Travel({0,0,466});
        Contracts(.03f);
        if (Active!=9 || Book->Credits!=7435) return Fail(TEXT("Paid while away from the column"));
        MoveColumn(0);
        break;
    }
    case 56:
        if (Active!=-1 || !Haulers.IsEmpty() || Stage || Ambush || Progress || Remaining(10) ||
            Book->Credits!=9135 || Book->Parts!=14 || Book->SignedOff!=BasinJobs || !Book->Evacuated)
            return Fail(TEXT("Ten contracts and two surviving lifters"));
        Select(9);
        if (Active!=-1 || !Haulers.IsEmpty() || Book->Credits!=9135) return Fail(TEXT("Escort paid twice"));
        Damage(Pilot,1000,Jobs[9].At);
        break;
    case 57:
        if (State!=EPhase::Lost) return Fail(TEXT("Pilot destruction after frontier"));
        Tap(EKeys::Enter);
        break;
    case 58:
        if (State!=EPhase::Pilot || Book->SignedOff!=BasinJobs || !Book->Evacuated ||
            !Band.IsEmpty() || !Tanks.IsEmpty() || !Beacons.IsEmpty())
            return Fail(TEXT("Completed frontier repopulated on rebuild"));
        Tap(EKeys::N);
        break;
    case 59:
        if (Book->Evacuated || Book->Cycle!=3 || Book->SignedOff || Wave || Book->Recovered ||
            Band.Num()!=22 || Tanks.Num()!=3 || Beacons.Num()!=3 || SalvageField.Num()!=24)
            return Fail(TEXT("Next tour after evacuation"));
        Key(EKeys::D,true);
        Tap(EKeys::LeftControl);
        break;
    case 60:
        Key(EKeys::D,false);
        if (Pilot->Evade<=0 || Pilot->EvadeCool<=0 || Pilot->Energy!=87 ||
            (Pilot->Juke|Pilot->GetActorRightVector())<.99)
            return Fail(TEXT("Directional Ctrl dodge"));
        Tap(EKeys::LeftControl);
        break;
    case 61:
        if (Pilot->Evade>=.3f || Pilot->Energy!=87 || Pilot->EvadeCool<=0 ||
            (Pilot->GetActorLocation()|Pilot->GetActorRightVector())<200.)
            return Fail(TEXT("Dodge displacement or cooldown"));
        break;
    case 64:
    {
        if (Pilot->Evade>0) return Fail(TEXT("Dodge did not end"));
        auto* Ace=Opponent(3,true);
        if (!Ace) return Fail(TEXT("Missing melee target"));
        Travel({0,0,466});
        InReach(*Ace);
        Tap(EKeys::X);
        break;
    }
    case 73:
    {
        auto* Ace=Opponent(3,true);
        if (!Ace || Ace->HP!=Ace->MaxHP-213 || Pilot->Chain || MeleeBuffer)
            return Fail(TEXT("Knee and buffered strike did not land exactly once each"));
        ResetRig();
        Travel({56700,-56000,466});
        break;
    }
    case 74:
        if (Rupture<0 || Broken) return Fail(TEXT("Furnace release warning"));
        Furnace(5.f);
        if (Broken!=22 || Pilot->HP!=Pilot->MaxHP) return Fail(TEXT("Furnace centre lane"));
        ResetRig();
        Populate();
        Tap(EKeys::Gamepad_Special_Right);
        break;
    case 75:
        if (State!=EPhase::Board) return Fail(TEXT("Pad dispatch"));
        Tap(EKeys::Gamepad_LeftShoulder);
        break;
    case 76:
        if (Page!=1 || Row!=0) return Fail(TEXT("Outer jobs page"));
        Tap(EKeys::Gamepad_DPad_Down);
        break;
    case 77:
        if (Row!=1) return Fail(TEXT("Job selection"));
        Tap(EKeys::Gamepad_FaceButton_Bottom);
        break;
    case 78:
        if (Active!=6 || State!=EPhase::Pilot) return Fail(TEXT("Pad contract acceptance"));
        Band[0]->SetActorLocation({3900,315,466});
        Pilot->Look=FRotator(0,4,0);
        Tap(EKeys::Gamepad_RightThumbstick);
        break;
    case 79:
        if (Pinned!=Band[0]) return Fail(TEXT("Target tracking"));
        Damage(Pinned,9999,Pilot->Center());
        if (Pinned) return Fail(TEXT("Target release"));
        Tap(EKeys::Gamepad_FaceButton_Right);
        break;
    case 80:
        if (Pilot->Evade<=0) return Fail(TEXT("Controller dodge"));
        ResetRig();
        Populate();
        break;
    case 81:
        Equip(3);
        if (Pilot->Fit!=3 || Pilot->Struts.Num()!=23) return Fail(TEXT("Bastion redeployment"));
        Key(EKeys::LeftMouseButton,true);
        break;
    case 82:
    case 84:
    case 87:
        if (Pilot->Capacitor<=0 || Pilot->Capacitor>=1 || Pilot->Discharge || Pilot->Heat)
            return Fail(TEXT("Held lance input or premature shot"));
        break;
    case 89:
        Key(EKeys::LeftMouseButton,false);
        if (Pilot->Capacitor || Pilot->Discharge<.77f || Pilot->Heat<51 || Pilot->Heat>53)
            return Fail(TEXT("Single charged shot, heat or cooldown"));
        Lance(*Pilot,nullptr,true,.15f);
        if (Pilot->Capacitor || Pilot->Heat>53) return Fail(TEXT("Lance bypassed cooldown"));
        break;
    case 90:
    {
        ResetRig();
        auto* Target=Opponent(0);
        if (!Target) return Fail(TEXT("Missing lance target"));
        Target->SetActorLocation(Pilot->GetActorLocation()+Pilot->GetActorForwardVector()*3300.);
        Target->Guard=false;
        Lance(*Pilot,Target,true,.88f);
        if (Target->HP!=0 || Pilot->Heat!=53 || Pilot->Discharge<=0 || Pilot->Drift.Size2D()<600.)
            return Fail(TEXT("Lance contact damage or recoil"));
        ResetRig();
        Travel({0,0,3400});
        Pilot->Ground=false;
        Pilot->Vertical=-870;
        Key(EKeys::LeftShift,true);
        break;
    }
    case 92:
        Key(EKeys::LeftShift,false);
        if (Pilot->Ground || Pilot->Vertical!=0 || Pilot->GetActorLocation().Z<3300 || Pilot->Energy>=100)
            return Fail(TEXT("Bastion hover failed"));
        Tap(EKeys::P);
        break;
    case 93:
        if (!PauseUI.Open() || PauseUI.Row!=FPauseMenu::Resume) return Fail(TEXT("Pause input"));
        Tap(EKeys::Down);
        break;
    case 94:
        if (PauseUI.Row!=FPauseMenu::Sensitivity) return Fail(TEXT("Pause navigation"));
        Tap(EKeys::Right);
        break;
    case 95:
        if (!FMath::IsNearlyEqual(Book->Sensitivity,1.1f)) return Fail(TEXT("Look sensitivity"));
        Tap(EKeys::Down);
        break;
    case 96: Tap(EKeys::Enter); break;
    case 97:
        if (!Book->InvertY || Pilot->Vertical!=0) return Fail(TEXT("Pause settings and clock"));
        Tap(EKeys::Gamepad_Special_Left);
        break;
    case 98:
        if (PauseUI.Open() || Pilot->Vertical>=0) return Fail(TEXT("Pad resume"));
        ResetRig();
        Select(9);
        break;
    case 99:
    {
        // Drive the haulers over the actual causeway from start to finish.
        // Stand the pilot off to the side and remove each interception patrol.
        for (int Step=0;Step<1700 && Active==9;++Step)
        {
            Travel(Destination()+FVector(0,2230,0));
            Contracts(1.f/30.f);
            for (auto& R:Band) if (R->Site==10 && R->HP>0) Damage(R,1000,Pilot->Center());
        }
        if (Active==9 || !(Book->SignedOff&(1<<9)))
        {
            UE_LOG(LogTemp,Error,TEXT("Haulers stopped at %s, %.1f percent"),*Destination().ToString(),Progress*100);
            return Fail(TEXT("North road traversal"));
        }
        // Retire the basin patrols so operation reinforcements and cleanup
        // can be checked independently of what the pilot did in tour three.
        Book->SignedOff=BasinJobs;
        Book->Evacuated=true;
        ResetRig();
        Populate();
        TSet<FString> Titles;
        for (int32 I=0;I<Jobs.Num();++I)
        {
            const FJob& Entry=Jobs[I];
            if (Entry.Name.IsEmpty() || Titles.Contains(Entry.Name) || Entry.Brief.IsEmpty() ||
                Entry.Area.IsEmpty() || Entry.At.ContainsNaN() || Entry.Pay<=0)
                return Fail(TEXT("Incomplete or duplicate dispatch record"));
            Titles.Add(Entry.Name);
            if (Paid(I)!=(I<10)) return Fail(TEXT("Basin payments leaked into operations"));
            if (I>=10 && Available(I)!=(I%10!=9)) return Fail(TEXT("Chapter prerequisites"));
            if (const TCHAR* Reason=CheckDispatchVoice(*this,I))
            {
                UE_LOG(LogTemp,Error,TEXT("Contract %d (%s) | speaker %s"),I+1,*Entry.Name,*Speaker);
                return Fail(Reason);
            }
        }
        Tap(EKeys::Tab);
        break;
    }
    case 100:
        if (State!=EPhase::Board || Chapter) return Fail(TEXT("Basin board after redeploy"));
        Tap(EKeys::Left);
        break;
    case 101:
        if (Chapter!=3 || Page || Row) return Fail(TEXT("Previous chapter wrap"));
        Tap(EKeys::V);
        break;
    case 102:
        if (State!=EPhase::Board || Radio || Speaker.IsEmpty() || Subtitle.IsEmpty())
            return Fail(TEXT("Clean menu briefing"));
        Tap(EKeys::Zero);
        break;
    case 103:
        if (State!=EPhase::Board || Active!=-1 || Available(39) || Book->Operations)
            return Fail(TEXT("Finale accepted without prerequisites"));
        Tap(EKeys::Gamepad_DPad_Right);
        break;
    case 104:
        if (Chapter) return Fail(TEXT("Next chapter wrap"));
        Tap(EKeys::Gamepad_DPad_Right);
        break;
    case 105:
        if (Chapter!=1 || Page || Row) return Fail(TEXT("Pad chapter navigation"));
        Tap(EKeys::Gamepad_RightThumbstick);
        break;
    case 106:
        if (State!=EPhase::Board || Radio || Speaker.IsEmpty() || Subtitle.IsEmpty())
            return Fail(TEXT("Gamepad briefing"));
        Tap(EKeys::Gamepad_FaceButton_Bottom);
        break;
    case 107:
        if (State!=EPhase::Pilot || Active!=10 || Ops.Step || Objective().IsEmpty())
            return Fail(TEXT("Pad operation acceptance"));
        if (!Radio || Speaker.IsEmpty() || Subtitle.IsEmpty())
            return Fail(TEXT("Radio acknowledgement after menu briefing"));
        Tap(EKeys::Tab);
        break;
    case 108:
        if (State!=EPhase::Board || Chapter!=1 || Page || Row)
            return Fail(TEXT("Lost active operation selection"));
        Tap(EKeys::Six);
        break;
    case 109:
        if (State!=EPhase::Pilot || Active!=15 || Ops.Step || Book->Operations)
            return Fail(TEXT("Chapter-relative hotkey or operation switch"));
        Tap(EKeys::Tab);
        break;
    case 110:
        if (State!=EPhase::Board || Chapter!=1 || Page!=1 || Row)
            return Fail(TEXT("Wrong second-page operation"));
        Tap(EKeys::BackSpace);
        break;
    case 111:
        if (State!=EPhase::Pilot || Active!=-1 || Book->Operations || !Band.IsEmpty())
            return Fail(TEXT("Operation cancellation"));
        // Exercise sparse flags on both sides of the old signed 32-bit
        // boundary, then restore the fixture before playing the routes.
        Book->SignedOff=(1<<4)|(1<<8);
        SetPaid(10);
        SetPaid(32);
        SetPaid(39);
        if (!ReloadTour(*this)) return Fail(TEXT("Sparse tour save round trip"));
        for (int32 I=0;I<40;++I)
            if (Paid(I)!=(I==4 || I==8 || I==10 || I==32 || I==39)) return Fail(TEXT("Operation bit aliasing"));
        Book->SignedOff=BasinJobs;
        Book->Operations=0;
        Tap(EKeys::Tab);
        break;
    case 112:
        if (State!=EPhase::Board || Chapter!=1 || Page!=1 || Row)
            return Fail(TEXT("Dispatch lost browsing position in free roam"));
        Tap(EKeys::Tab);
        break;
    case FirstRoute+30:
        if (Book->SignedOff!=BasinJobs || Book->Operations!=(1<<30)-1 || !Book->Evacuated ||
            !ReloadTour(*this)) return Fail(TEXT("Forty-contract tour save"));
        ResetRig();
        Populate();
        if (!Band.IsEmpty() || !Haulers.IsEmpty() || !Tanks.IsEmpty() || !Beacons.IsEmpty())
            return Fail(TEXT("Completed operations repopulated on reload"));
        for (int32 I=0;I<40;++I) if (!Paid(I)) return Fail(TEXT("Missing signed contract after reload"));
        Tap(EKeys::N);
        break;
    case FirstRoute+31:
        if (Active!=0 || Book->Cycle!=4 || Book->Operations || Book->SignedOff || Book->Evacuated ||
            Available(19) || Available(29) || Available(39) || !Available(10) || !Available(20) || !Available(30))
            return Fail(TEXT("Operations did not reset with tour"));
        Tap(EKeys::P);
        break;
    case FirstRoute+32:
    case FirstRoute+33:
    case FirstRoute+34:
    case FirstRoute+35:
        Tap(EKeys::Down);
        break;
    case FirstRoute+36:
        if (PauseUI.Row!=FPauseMenu::Voice) return Fail(TEXT("Voice slider navigation"));
        Tap(EKeys::Left);
        break;
    case FirstRoute+37:
        if (!FMath::IsNearlyEqual(Book->VoiceLevel,.95f)) return Fail(TEXT("Voice volume adjustment"));
        Tap(EKeys::Gamepad_DPad_Down);
        break;
    case FirstRoute+38:
        if (PauseUI.Row!=FPauseMenu::Subtitles) return Fail(TEXT("Captions navigation"));
        Tap(EKeys::Gamepad_FaceButton_Bottom);
        break;
    case FirstRoute+39:
        if (Book->Captions) return Fail(TEXT("Captions toggle"));
        Tap(EKeys::P);
        break;
    case FirstRoute+40:
        if (PauseUI.Open() || !ReloadTour(*this)) return Fail(TEXT("Voice preferences after resume"));
        UE_LOG(LogTemp,Display,TEXT("Campaign verified, testing basin"));
        ReleaseJob();
        Book=NewObject<URigLog>(this);
        Book->Credits=2000;
        Book->Parts=16;
        Book->SignedOff=BasinJobs;
        Book->Evacuated=true;
        ResetRig();
        Populate();
        Silence();
        WorldLife.Init(*this);
        State=EPhase::Pilot;
        Clean=false;
        Elapsed=100;
        break;
    }
}

namespace
{
// Feed ordinary contract ticks, moving directly between the objective markers
// and resolving combat with Damage(). Do not edit the operation state machine.
const TCHAR* CheckOperation(AAshfallMode& M,int32 Job)
{
    const int32 Credits=M.Book->Credits;
    const int32 Before=M.Book->Operations;
    const int32 Finale=Job/10*10+9;
    if (M.Active!=-1 || !M.Available(Job) || M.Paid(Job) || M.Available(Finale)!=(Job==Finale))
        return TEXT("Incorrect operation or finale availability");
    M.Select(Job);
    if (M.Active!=Job || M.State!=EPhase::Pilot || M.Ops.Step!=0)
        return TEXT("Operation dispatch");

    constexpr float Dt=1.f/30;
    auto& Rig=*M.Pilot;
    if (Job==12)
    {
        // Abort the ambush while missiles still have live references.
        Rig.SetActorLocation(M.Destination());
        M.Contracts(Dt);
        if (M.Remaining(FOperations::Site)!=2 || M.Ops.Step!=0)
            return TEXT("Missing siding patrol or premature clearance");
        M.Lock=M.Pinned=M.Band[0];
        const FVector Origin=Rig.Center();
        M.Rounds.Add(FShell{Origin,FVector::UpVector,M.Lock,&Rig,3,true});
        M.Rounds.Add(FShell{Origin,FVector::UpVector,&Rig,M.Lock,3,true});
        M.Rounds.Add(FShell{Origin,FVector::UpVector,&Rig,nullptr,3,false});
        M.ReleaseJob();
        if (M.Active!=-1 || !M.Band.IsEmpty() || M.Lock || M.Pinned ||
            M.Rounds.Num()!=1 || M.Rounds[0].Missile || M.Book->Operations!=Before)
            return TEXT("Ambush cancellation left references or deleted unrelated fire");
        M.Rounds.Reset();
        M.Select(Job);
    }
    int32 Highest=-1;
    bool Retried=false;
    for (int32 Tick=0;Tick<3600 && M.Active==Job;++Tick)
    {
        const int32 Step=M.Ops.Step;
        const EOpAction Kind=M.Ops.Kind();
        const FVector At=M.Destination();
        if (At.ContainsNaN() || !At.Equals(M.Ops.Target(M)) || M.Paid(Job) || Credits!=M.Book->Credits)
            return TEXT("Invalid destination or premature payment");
        Rig.HP=Rig.MaxHP;
        Rig.Ground=Kind!=EOpAction::Lift;
        Rig.Guard=true;
        Rig.Pulse=Kind==EOpAction::Strike ? .44f : 0.f;
        Rig.Drift=FVector::ZeroVector;
        Rig.Vertical=0;
        Rig.SetActorLocation(At);
        if (Step>Highest)
        {
            if (Step!=Highest+1 || M.Objective().IsEmpty() || M.Ops.Order(M).IsEmpty())
                return TEXT("Skipped or unlabelled stage");
            Highest=Step;
            // Accelerated contract ticks do not advance the voice clock.
            // Finish any previous line before the boss arrives on air.
            const TCHAR* Boss=Job==19 && Step==2 ? TEXT("Chief") :
                              Job==29 && Step==4 ? TEXT("Captain") :
                              Job==39 && Step==5 ? TEXT("Marshal") : nullptr;
            if (Boss)
            {
                M.Silence();
                M.Contracts(Dt);
                const auto* Line=M.Script.Find(Boss);
                if (!Line || !M.Radio || !M.Called || M.LineLeft<=0 ||
                    M.Subtitle!=Line->Value || M.Speaker!=Line->Key)
                    return TEXT("Missing commander transmission at contact");
                continue;
            }
            // A valid position alone must not satisfy a special action.
            if (Kind==EOpAction::Hold || Kind==EOpAction::Guard ||
                Kind==EOpAction::Lift || Kind==EOpAction::Strike)
            {
                Rig.Guard=false;
                Rig.Ground=true;
                Rig.Pulse=0;
                Rig.Drift=FVector(900,0,0);
                for (int32 I=0;I<300 && M.Active==Job && M.Ops.Step==Step;++I)
                    M.Contracts(Dt);
                if (M.Active!=Job || M.Ops.Step!=Step) return TEXT("Bypassed required pilot action");
                continue;
            }
            if (Kind==EOpAction::Shelling && Job==10)
            {
                Rig.Guard=false;
                for (int32 I=0;I<30;++I) M.Contracts(Dt);
                if (Rig.HP>=Rig.MaxHP || M.Ops.Step!=Step)
                    return TEXT("Stationary rig escaped the artillery strike");
                Rig.Guard=true;
                const float AfterStrike=Rig.HP;
                for (int32 I=0;I<120;++I) M.Contracts(Dt);
                if (Rig.HP!=AfterStrike || M.Ops.Step!=Step)
                    return TEXT("Shielded rig took artillery damage");
                continue;
            }
        }
        if (!Retried && Step==2 && (Job==11 || Job==12))
        {
            if (Kind!=(Job==11 ? EOpAction::Carry : EOpAction::Race))
                return TEXT("Missing cargo or timed stage");
            Rig.SetActorLocation(At+FVector(25000,0,0));
            if (Job==11)
            {
                Rig.Guard=false;
                M.Damage(&Rig,60,At);
            }
            for (int32 I=0;I<3600 && M.Active==Job && M.Ops.Step==Step;++I)
                M.Contracts(Dt);
            if (M.Active!=Job || M.Ops.Step!=Step-1 || M.Paid(Job))
                return TEXT("Cargo damage or timeout did not roll back to checkpoint");
            Retried=true;
            continue;
        }
        for (auto& Enemy:M.Band)
        {
            if (Enemy->Site!=FOperations::Site || Enemy->HP<=0) continue;
            Enemy->Guard=false;
            M.Damage(Enemy,10000,Rig.Center());
        }
        M.Contracts(Dt);
    }
    if (Highest<3 || M.Active!=-1 || !M.Paid(Job) ||
        M.Book->Operations!=(Before|(1<<(Job-10))) || M.Book->Credits!=Credits+M.Jobs[Job].Pay)
        return TEXT("Operation incomplete or incorrect payout");
    if (!M.Band.IsEmpty() || M.Pinned || M.Lock)
        return TEXT("Operation hostile references after completion");
    M.Select(Job);
    if (M.Active!=-1 || M.Book->Credits!=Credits+M.Jobs[Job].Pay)
        return TEXT("Operation replayed after payment");
    if (Job==Finale)
    {
        if (!ReloadTour(M)) return TEXT("Chapter save round trip");
        UE_LOG(LogTemp,Display,TEXT("Completed chapter %d through contract %d"),Job/10+1,Job+1);
    }
    M.ResetRig();
    return nullptr;
}
}
