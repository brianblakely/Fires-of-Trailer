#include "Ashfall.h"

namespace Talk
{
// Persistent keys deliberately do not depend on menu order. The actual words
// come from the same recordings and captions as the rest of the campaign.
enum class EWhen { Always, Recorder, Union, Broadcast, Saved, Archive, Heat, Down, Towers };
struct FQuestion
{
    int32 Pilot;
    const TCHAR* Key;
    const TCHAR* Topic;
    const TCHAR* Requires=nullptr;
    EWhen When=EWhen::Always;
};

constexpr FQuestion Lines[]={
    {0,TEXT("Gloves"),TEXT("The old work crews")},
    {0,TEXT("Laugh"),TEXT("The furnace recording"),nullptr,EWhen::Recorder},
    {0,TEXT("Rent"),TEXT("Union control"),nullptr,EWhen::Union},
    {1,TEXT("Winter"),TEXT("Frostgate")},
    {1,TEXT("Repeat"),TEXT("The repeater"),TEXT("Winter")},
    {1,TEXT("Broadcast"),TEXT("After the broadcast"),nullptr,EWhen::Broadcast},
    {2,TEXT("Fare"),TEXT("The water trains")},
    {2,TEXT("Reservoir"),TEXT("The pumps"),TEXT("Fare")},
    {2,TEXT("Owed"),TEXT("After a rescue"),nullptr,EWhen::Saved},
    {3,TEXT("Salute"),TEXT("Directorate service")},
    {3,TEXT("Cap"),TEXT("Changing sides"),TEXT("Salute")},
    {3,TEXT("Orders"),TEXT("The archive"),nullptr,EWhen::Archive},
    {4,TEXT("Price"),TEXT("The parts trade")},
    {4,TEXT("Seed"),TEXT("Kiln orchards"),TEXT("Price")},
    {4,TEXT("Warrant"),TEXT("Bounty hunters"),nullptr,EWhen::Heat},
    {5,TEXT("Lights"),TEXT("The bypass")},
    {5,TEXT("Lamps"),TEXT("The night train"),TEXT("Lights")},
    {5,TEXT("Poser"),TEXT("The south road"),nullptr,EWhen::Down},
    {9,TEXT("Road"),TEXT("The painted line")},
    {9,TEXT("Paint"),TEXT("The old crossing"),TEXT("Road")},
    {9,TEXT("Edge"),TEXT("The last span"),TEXT("Paint")},
    {10,TEXT("Tags"),TEXT("Roll Call")},
    {10,TEXT("Reed"),TEXT("The high line crew"),TEXT("Tags")},
    {10,TEXT("Names"),TEXT("The voice on the towers"),nullptr,EWhen::Towers},
    {10,TEXT("Return"),TEXT("The pay chute"),TEXT("Chute")},
    {11,TEXT("Wire"),TEXT("The phone lines")},
    {11,TEXT("Call"),TEXT("The last subscriber"),TEXT("Wire")},
    {11,TEXT("Six"),TEXT("The missing minutes"),TEXT("Chute")},
    {11,TEXT("Hear"),TEXT("The fault reel"),TEXT("Six")},
    {12,TEXT("Clock"),TEXT("The shift clock")},
    {12,TEXT("Wage"),TEXT("The last payroll"),TEXT("Clock")},
    {12,TEXT("Chute"),TEXT("Reed's tag"),TEXT("Reed")},
    {12,TEXT("Handle"),TEXT("The fault reel"),TEXT("Hear")},
};

static bool Available(const FQuestion& Q,const AAshfallMode& M)
{
    const auto& Book=*M.Book;
    if (Book.Heard.Contains(FName(Q.Key))) return true;
    if (Q.Requires && !Book.Heard.Contains(FName(Q.Requires))) return false;
    switch (Q.When)
    {
    case EWhen::Recorder: return M.Paid(1);
    case EWhen::Union: return Book.Claims.IsValidIndex(0) && Book.Claims[0]==1;
    case EWhen::Broadcast: return M.Paid(38);
    case EWhen::Saved: return Book.Rescues>0;
    case EWhen::Archive: return M.Paid(35);
    case EWhen::Heat: return Book.Heat>=60;
    case EWhen::Down: return Book.PoserDefeatedCycle==Book.Cycle;
    case EWhen::Towers: return M.Paid(5);
    default: return true;
    }
}
}

bool FWorldLife::HasLead(const AAshfallMode& M,int32 I) const
{
    for (const auto& Q:Talk::Lines)
        if (Q.Pilot==I && (Q.Requires || Q.When!=Talk::EWhen::Always) &&
            !M.Book->Heard.Contains(FName(Q.Key)) && Talk::Available(Q,M)) return true;
    return false;
}

TArray<FMarketRow> FWorldLife::Questions(const AAshfallMode& M) const
{
    TArray<FMarketRow> Rows;
    for (int32 I=0;I<int32(UE_ARRAY_COUNT(Talk::Lines));++I)
    {
        const auto& Q=Talk::Lines[I];
        if (Q.Pilot!=Vendor || !Talk::Available(Q,M)) continue;
        const bool Known=M.Book->Heard.Contains(FName(Q.Key));
        const TCHAR* Status=Known?TEXT("HEARD"):Q.Requires?TEXT("FOLLOW UP"):
            Q.When==Talk::EWhen::Always?TEXT("ASK"):TEXT("NEW");
        const FString Cue=FString(TEXT("Ask"))+Q.Key;
        Rows.Add({M.Script.FindRef(Cue).Value,Q.Topic,Status,true,I});
    }
    return Rows;
}

void FWorldLife::Ask(AAshfallMode& M,int32 Index)
{
    if (Index<0 || Index>=int32(UE_ARRAY_COUNT(Talk::Lines))) return;
    const auto& Q=Talk::Lines[Index];
    if (Q.Pilot!=Vendor || !Talk::Available(Q,M)) return;
    M.Toast=0;
    LastCue=FString(TEXT("Ask"))+Q.Key;
    M.Speak(LastCue,false);
    M.ContinueWith(FString(TEXT("Reply"))+Q.Key);
}

void FWorldLife::HeardReply(AAshfallMode& M,const FString& Cue)
{
    // Cutting off the question or leaving mid-answer never advances a lead.
    const FString Key=Cue.Mid(5);
    const FName Id(*Key);
    if (M.Book->Heard.Contains(Id)) return;
    const auto Before=Questions(M);
    const int32 Selected=Before.IsValidIndex(Choice)?Before[Choice].Action:-1;
    M.Book->Heard.Add(Id);
    M.Save();
    const auto After=Questions(M);
    for (int I=0;I<After.Num();++I)
        if (After[I].Action==Selected) { Choice=I; break; }
    FString Leads;
    for (const auto& Q:Talk::Lines)
    {
        if (Q.Pilot==Vendor || !Q.Requires || Key!=Q.Requires) continue;
        if (!Leads.IsEmpty()) Leads+=TEXT("   /   ");
        Leads+=Agent(Q.Pilot)+TEXT(" at ")+Name(Q.Pilot);
    }
    if (!Leads.IsEmpty()) M.Notice(TEXT("New lead   /   ")+Leads);
}
