#include "WorldLife.h"
#include "Ashfall.h"
#include "Barrage.h"
#include "GameFramework/PlayerController.h"

namespace BasinTrade
{
enum EAction { BuyParts, SellParts, Forge, Install, BackUnion, Repair, Fence, Alloy, Tip };
constexpr const TCHAR* UpgradeNames[]={TEXT("Salvage winch"),TEXT("Frost coil"),TEXT("Patch press"),TEXT("Flux return")};
constexpr const TCHAR* Upgrades[]={TEXT("+1 part from each salvage case or wreck."),
    TEXT("Guns cool 30% faster, even while firing."),TEXT("Field patches restore 55 armor instead of 35."),
    TEXT("Recharge 32 energy per second at idle instead of 24.")};
}

FString FWorldLife::Agent(int32 I) const
{
    static const TCHAR* Names[]={TEXT("Beck"),TEXT("Finch"),TEXT("Pike"),TEXT("Ward"),
        TEXT("Jack"),TEXT("Tom"),TEXT("Miles"),TEXT("Union"),TEXT("Holt"),
        TEXT("Poser"),TEXT("Rusk"),TEXT("Bell"),TEXT("Vale")};
    return I>=0 && I<UE_ARRAY_COUNT(Names)?Names[I]:TEXT("");
}

FString FWorldLife::Faction(int32 Owner) const
{
    return Owner==1 ? TEXT("Union") : Owner==2 ? TEXT("Directorate") : TEXT("Independent");
}

TArray<FMarketRow> FWorldLife::Stock(const AAshfallMode& M) const
{
    if (Talking) return Questions(M);
    using namespace BasinTrade;
    TArray<FMarketRow> Rows;
    if (Vendor<0 || Vendor>5) return Rows;
    const auto& B=*M.Book;
    const bool Town=Vendor<4;
    const int32 Control=Town ? B.Claims[Vendor] : 0;
    const int32 Rate=Town ? (Control==1?70:Control==2?125:90) : (Vendor==4?60:75);
    const int32 Sale=Vendor==5?58:Control==1?52:40;
    const bool Supply=(B.Purchases&(1<<Vendor))==0;
    const auto Restock=FString::Printf(TEXT("New shipment in %d s"),FMath::CeilToInt(B.SupplyClock));
    // Store the signed resource changes on the same rows we display. Rebuild
    // the quote immediately before purchase to handle stock and ownership.
    auto Add=[&](int32 Id,FString Label,FString Info,FString Cost,int32 Cash,int32 Parts,int32 Metal,bool Open=true)
    {
        const bool Fits=Open && B.Credits+Cash>=0 && B.Parts+Parts>=0 && B.Scrap+Metal>=0;
        Rows.Add({Label,Info,Cost,Fits,Id,Cash,Parts,Metal});
    };
    Add(BuyParts,TEXT("Buy 3 parts"),Supply ? FString(TEXT("Patch your hull or feed a workshop forge.")) : Restock,
        Supply ? FString::Printf(TEXT("%d CR"),Rate*3) : FString(TEXT("SOLD OUT")),-Rate*3,3,0,Supply);
    Add(SellParts,TEXT("Sell 1 part"),TEXT("Sell a spare from your salvage rack."),
        FString::Printf(TEXT("+%d CR"),Sale),Sale,-1,0);
    if (Town)
    {
        Add(Forge,TEXT("Smelt 1 alloy"),TEXT("Refine scrap parts into a permanent upgrade material."),TEXT("3 PARTS"),0,-3,1);
        const bool Built=(B.Mods&(1<<Vendor))!=0;
        Add(Install,UpgradeNames[Vendor],Upgrades[Vendor],Built?TEXT("FITTED"):TEXT("2 ALLOY  150 CR"),-150,0,-2,!Built);
        const bool Fighting=War.District==Vendor;
        Add(BackUnion,TEXT("Supply the Union"),
            Fighting?TEXT("Battle in progress. Support the Union at the front."):
            Control==1?TEXT("Union control secured. Workshop discounts active."):
            Control==2?TEXT("Dislodge the Directorate. Local prices fall."):
            TEXT("Arm the local crews to secure Union control."),
            Fighting?TEXT("CONTESTED"):Control==1?TEXT("SECURED"):TEXT("4 PARTS"),0,-4,0,!Fighting && Control!=1);
    }
    else
    {
        const bool Available=(B.Traded&(1<<Vendor))==0;
        const int32 Cost=Vendor==4?185:155;
        Add(Alloy,TEXT("Buy 1 alloy"),Available ? FString(TEXT("Ready for any of the four workshops.")) : Restock,
            Available?FString::Printf(TEXT("%d CR"),Cost):FString(TEXT("SOLD OUT")),-Cost,0,1,Available);
        Add(Fence,TEXT("Scrub transponder"),Pursuit?TEXT("Break pursuit before changing your identity."):
            TEXT("Remove 45 heat from your bounty record."),Pursuit?TEXT("IN PURSUIT"):TEXT("280 CR"),-280,0,0,!Pursuit && B.Heat>0);
    }
    Add(Repair,TEXT("Service rig"),TEXT("Restore armor and energy at the service gantry."),TEXT("95 CR"),
        -95,0,0,M.Pilot->HP<M.Pilot->MaxHP || M.Pilot->Energy<99.9f);
    Add(Tip,FString(TEXT("Talk to "))+Agent(Vendor),TEXT("Ask about the district and the people who built it."),TEXT("FREE"),0,0,0);
    return Rows;
}

void FWorldLife::Buy(AAshfallMode& M)
{
    using namespace BasinTrade;
    const TArray<FMarketRow> Rows=Stock(M);
    if (!Rows.IsValidIndex(Choice)) return;
    const FMarketRow& Offer=Rows[Choice];
    if (Talking) { Ask(M,Offer.Action); return; }
    if (!Offer.Ready) {M.Notice(TEXT("Unavailable  /  check stock and supplies"),false);return;}
    if (Offer.Action==Tip) {Discuss(M); return;}
    auto& B=*M.Book;
    B.Credits+=Offer.Credits;
    B.Parts+=Offer.Parts;
    B.Scrap+=Offer.Alloy;
    switch (Offer.Action)
    {
    case BuyParts:B.Purchases|=1<<Vendor;break;
    case Alloy:B.Traded|=1<<Vendor;break;
    case Repair:M.Pilot->HP=M.Pilot->MaxHP;M.Pilot->Energy=100;break;
    case Install:B.Mods|=1<<Vendor;break;
    case Fence:Wanted(M,-45);break;
    case BackUnion:
        Wanted(M,14);
        Claim(M,Vendor,B.Claims[Vendor]==2?0:1);
        break;
    }
    M.Notice(Offer.Label+TEXT("  /  complete"));
    M.Pilot->LoadRack(B.Parts);
    M.Save();
}

void FWorldLife::OpenContact(AAshfallMode& M,int32 Who)
{
    Vendor=Who;
    Talking=Who>=9;
    Choice=0;
    M.State=EPhase::Contact;
    M.Toast=0;
    M.FX->Engine(0,0);
    M.FX->Chime();
    LastCue=FString::Printf(TEXT("Greet%d"),Who);
    M.Speak(LastCue,false);
}

void FWorldLife::Discuss(AAshfallMode& M)
{
    Talking=true;
    TradeChoice=Choice;
    Choice=0;
    M.Toast=0;
    LastCue=FString::Printf(TEXT("Talk%d"),Vendor);
    M.Speak(LastCue,false);
}

bool FWorldLife::Menu(AAshfallMode& M)
{
    auto Tap=[&](FKey Key){return M.PC->WasInputKeyJustPressed(Key);};
    const bool Map=Tap(EKeys::M) || (M.State==EPhase::Board && Tap(EKeys::Gamepad_LeftThumbstick));
    if (M.State!=EPhase::Basin && M.State!=EPhase::Contact)
    {
        const bool Talk=M.State==EPhase::Pilot && !M.Wave && Nearby>=0 &&
            (Tap(EKeys::I) || Tap(EKeys::Gamepad_DPad_Right));
        if (!Map && !Talk) return false;
        M.Silence();
        M.Previewed=-1;
        M.Toast=0;
        if (Talk) OpenContact(M,Nearby);
        else
        {
            M.FX->Engine(0,0);
            M.FX->Chime();
            Row=Visible(Pin)?Pin:Visible(6)?6:Visible(7)?7:0;
            M.State=EPhase::Basin;
        }
        return true;
    }
    const bool Board=M.State==EPhase::Basin;
    const bool Back=Tap(EKeys::BackSpace) || Tap(EKeys::Gamepad_FaceButton_Right);
    const bool Confirm=Tap(EKeys::Enter) || Tap(EKeys::Gamepad_FaceButton_Bottom);
    const int Step=int(Tap(EKeys::Down)||Tap(EKeys::Gamepad_DPad_Down)||Tap(EKeys::S))-
        int(Tap(EKeys::Up)||Tap(EKeys::Gamepad_DPad_Up)||Tap(EKeys::W));
    if (Step)
    {
        M.Toast=0;
        if (Board) Row=(Row+ContactCount+Step)%ContactCount;
        else
        {
            const int Count=Stock(M).Num();
            if (Count>0) Choice=(Choice+Count+Step)%Count;
        }
        M.FX->Chime();
    }
    if (!Board)
    {
        if (Back && Talking && Vendor<6)
        {
            Talking=false;
            Choice=TradeChoice;
            M.Silence();
            M.Toast=0;
            M.FX->Chime();
            return true;
        }
        if (Tap(EKeys::V) || Tap(EKeys::Gamepad_RightThumbstick))
        {
            if (Talking)
            {
                M.Speak(LastCue,false);
                if (LastCue.StartsWith(TEXT("Ask"))) M.ContinueWith(TEXT("Reply")+LastCue.Mid(3));
            }
            else Discuss(M);
        }
        else if (Confirm) Buy(M);
    }
    if (Confirm && Board)
    {
        if (!Visible(Row)) {M.Notice(TEXT("No current signal"),false);return true;}
        Pin=Row;
        M.Notice(FString(TEXT("Tracking  /  "))+Name(Pin));
    }
    if (Back && Board) Pin=-1;
    if (Back || (Board && Confirm) || Map || Tap(EKeys::Tab) || Tap(EKeys::Gamepad_Special_Right))
    {
        Vendor=-1;
        Talking=false;
        LastCue.Reset();
        M.Silence();
        M.State=EPhase::Pilot;
        M.FX->Chime();
    }
    return true;
}
