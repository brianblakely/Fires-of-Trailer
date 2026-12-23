#include "Ashfall.h"
#include "BasinTerrain.h"
#include "VisorStyles.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "GlobalRenderResources.h"

namespace BasinInset
{
using namespace Visor;
const FLinearColor Union(.095f,.85f,.72f);
const FLinearColor Directorate(1.f,.2f,.115f);
const FLinearColor Witness(.57f,.68f,1.f);

// The IDs are shared with the map. Rows 7–9 are live events with no pilot card.
struct FPilotCard
{
    const TCHAR* Name;
    const TCHAR* Role;
};

static const FPilotCard* PilotCard(int I)
{
    static constexpr FPilotCard Cards[]={
        {TEXT("FRANK BECK"),TEXT("SETTLEMENT")}, {TEXT("ARTHUR FINCH"),TEXT("SETTLEMENT")},
        {TEXT("WALTER PIKE"),TEXT("SETTLEMENT")}, {TEXT("JACK WARD"),TEXT("SETTLEMENT")},
        {TEXT("JACK MERCER"),TEXT("ROAD MERCHANT")}, {TEXT("TOM HALE"),TEXT("ROAD MERCHANT")},
        {}, {}, {},
        {TEXT("POSER"),TEXT("ROAD PATROL")}, {TEXT("CAL RUSK"),TEXT("REGISTRY CLERK")},
        {TEXT("NED BELL"),TEXT("LINEMAN")}, {TEXT("ORRIN VALE"),TEXT("TIMEKEEPER")}
    };
    return I>=0 && I<int(UE_ARRAY_COUNT(Cards)) && Cards[I].Name?&Cards[I]:nullptr;
}

static FLinearColor Claim(int32 Owner)
{
    return Owner==1 ? Union : Owner==2 ? Directorate : Mist;
}

static int32 OwnerAt(const URigLog& Log,int32 I)
{
    return Log.Claims.IsValidIndex(I) ? Log.Claims[I] : 0;
}

static FString ClockLabel(float Time)
{
    const int Sec=FMath::Max(0,FMath::CeilToInt(Time));
    return FString::Printf(TEXT("%02d:%02d"),Sec/60,Sec%60);
}

// A north-up 5 km square. The ring road is 1.6 km from the centre.
constexpr int Side=640, Left=85, Top=130;
static FVector2D Map(FVector At)
{
    return FVector2D(Left+Side*.5+FMath::Clamp(At.Y,-250000.,250000.)*(Side/500000.),
                     Top+Side*.5-FMath::Clamp(At.X,-250000.,250000.)*(Side/500000.));
}

// Sample the same height function used to build the ground. Keep the shade
// lookup immutable so opening the map again never has to resample Perlin noise.
struct FRelief
{
    static constexpr int N=96;
    FLinearColor Tone[N+1][N+1];
    FRelief()
    {
        double Z[N+1][N+1];
        for (int Y=0;Y<=N;++Y)
            for (int X=0;X<=N;++X)
                Z[Y][X]=BasinTerrain::Height(2500.-5000.*Y/N,5000.*X/N-2500.);
        for (int Y=0;Y<=N;++Y)
            for (int X=0;X<=N;++X)
            {
                const double Rise=Z[Y][X]-Z[FMath::Max(0,Y-1)][FMath::Max(0,X-1)];
                const float K=FMath::Clamp(float((Z[Y][X]+Rise*1.7)/95.),0.f,1.f);
                Tone[Y][X]=FLinearColor(.008f+.083f*K,.019f+.126f*K,.028f+.125f*K);
            }
    }
};

// Each district extends to the halfway line separating it from its neighbours.
// Clip the grid by those three bisectors and fill only the surviving polygon.
static TArray<FVector2D> Border(const FVector2D (&Sites)[4],int I)
{
    TArray<FVector2D> Hull={
        FVector2D(Left,Top),FVector2D(Left+Side,Top),
        FVector2D(Left+Side,Top+Side),FVector2D(Left,Top+Side)};
    for (int J=0;J<4 && Hull.Num();++J)
    {
        if (I==J) continue;
        const FVector2D Mid=(Sites[I]+Sites[J])*.5;
        const FVector2D Axis=Sites[J]-Sites[I];
        TArray<FVector2D> Out;
        FVector2D A=Hull.Last();
        double DA=(A-Mid)|Axis;
        for (const auto& B:Hull)
        {
            const double DB=(B-Mid)|Axis;
            if ((DA<=0)!=(DB<=0)) Out.Add(A+(B-A)*(DA/(DA-DB)));
            if (DB<=0) Out.Add(B);
            A=B;
            DA=DB;
        }
        Hull=MoveTemp(Out);
    }
    return Hull;
}
}

void AVisor::Basin()
{
    using namespace BasinInset;
    const auto& Life=Field->WorldLife;
    const auto& Log=*Field->Book;
    const FVector Here=Field->Pilot->GetActorLocation();
    const int Selected=FMath::Clamp(Life.Row,0,FWorldLife::ContactCount-1);
    auto ContactColor=[&](int I)
    {
        if (I<4) return Claim(OwnerAt(Log,I));
        if (I<6 || (I==9 && !Life.Poser.Hostile)) return Ochre;
        if (I>=10) return Witness;
        return I==6?Ice:Directorate;
    };
    Box(800-W*.5f,450-H*.5f,W,H,Fade(Ink,.95f));
    Box(85,46,7,43,Ice);
    Type(TEXT("BASIN MAP"),108,40,49,Frost);
    Type(TEXT("MODS"),489,43,17,Mist,1,true);
    for (int I=0;I<4;++I)
        Box(408+I*21,71,18,11,(Log.Mods&(1<<I))?Ice:Fade(Mist,.25f));
    Type(TEXT("RESCUES"),671,43,17,Mist,1,true);
    Type(FString::FromInt(Log.Rescues),671,64,24,Frost,1,true);
    Type(TEXT("HUNTS WON"),898,43,17,Mist,1,true);
    Type(FString::FromInt(Log.Hunters),898,64,24,Frost,1,true);
    Type(TEXT("ALLOY"),1062,43,17,Mist,1,true);
    Type(FString::FromInt(Log.Scrap),1062,64,24,Ice,1,true);
    const FLinearColor Threat=Log.Heat>0?Directorate:Mist;
    Type(TEXT("BOUNTY HEAT"),1180,46,18,Threat,0,true);
    Type(FString::Printf(TEXT("%d / 100"),Log.Heat),1515,43,21,Frost,1,true);
    for (int I=0;I<20;++I)
    {
        Box(1180+I*17,77,14,7,Fade(Mist,.23f));
        Box(1180+I*17,77,14*FMath::Clamp((Log.Heat-I*5)*.2f,0.f,1.f),7,Threat);
    }
    Box(85,105,1430,1,Fade(Mist,.39f));
    static const FRelief Relief;
    constexpr int N=FRelief::N;
    auto Screen=[&](FVector2D P){ return (P+FVector2D(W*.5-800,H*.5-450))*Scale; };
    FCanvasTriangleItem Mesh(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,GWhiteTexture);
    Mesh.BlendMode=SE_BLEND_Translucent;
    Mesh.TriangleList.Reset(N*N*2+24);
    auto Face=[&](FVector2D A,FVector2D B,FVector2D C,FLinearColor CA,FLinearColor CB,FLinearColor CC)
    {
        auto& T=Mesh.TriangleList.AddDefaulted_GetRef();
        T.V0_Pos=Screen(A); T.V1_Pos=Screen(B); T.V2_Pos=Screen(C);
        T.V0_Color=CA; T.V1_Color=CB; T.V2_Color=CC;
        T.V0_UV=T.V1_UV=T.V2_UV=FVector2D::ZeroVector;
    };
    for (int Y=0;Y<N;++Y) for (int X=0;X<N;++X)
    {
        const FVector2D A(Left+Side*double(X)/N,Top+Side*double(Y)/N);
        const FVector2D B=A+FVector2D(double(Side)/N,0),D=A+FVector2D(0,double(Side)/N),C=B+D-A;
        auto& Z=Relief.Tone;
        Face(A,B,C,Z[Y][X],Z[Y][X+1],Z[Y+1][X+1]);
        Face(C,D,A,Z[Y+1][X+1],Z[Y+1][X],Z[Y][X]);
    }
    FVector2D Sites[4];
    for (int I=0;I<4;++I) Sites[I]=Map(Life.Point(*Field,I));
    TArray<FVector2D> Regions[4];
    for (int I=0;I<4;++I)
    {
        auto& Hull=Regions[I];
        Hull=Border(Sites,I);
        const auto Tint=Fade(Claim(OwnerAt(Log,I)),I==Selected?.14f:.047f);
        for (int K=2;K<Hull.Num();++K)
            Face(Hull[0],Hull[K-1],Hull[K],Tint,Tint,Tint);
    }
    Canvas->DrawItem(Mesh);
    for (int I=0;I<4;++I)
    {
        const auto& Hull=Regions[I];
        for (int J=0;J<Hull.Num();++J)
        {
            const auto A=Hull[J], B=Hull[(J+1)%Hull.Num()];
            Line(A.X,A.Y,B.X,B.Y,Fade(Claim(OwnerAt(Log,I)),I==Selected?.75f:.26f),1.2f);
        }
    }
    for (int I=0;I<=10;++I)
    {
        Box(Left+I*64,Top,1,Side,Fade(Mist,.145f));
        Box(Left,Top+I*64,Side,1,Fade(Mist,.145f));
        Box(Left+I*64,Top,1,7,Fade(Frost,.55f));
        Box(Left,Top+I*64,7,1,Fade(Frost,.55f));
    }
    const FVector2D Depot=Map(FVector::ZeroVector);
    for (int I=5;I<=8;++I)
    {
        const auto End=Map(Field->Jobs[I].At);
        Line(Depot.X,Depot.Y,End.X,End.Y,Fade(Frost,.38f),2.5f);
    }
    const double Loop=160000.*Side/500000.;
    for (int S : {-1,1})
    {
        Line(Depot.X-Loop,Depot.Y+S*Loop,Depot.X+Loop,Depot.Y+S*Loop,Fade(Frost,.31f),2.5f);
        Line(Depot.X+S*Loop,Depot.Y-Loop,Depot.X+S*Loop,Depot.Y+Loop,Fade(Frost,.31f),2.5f);
    }

    const auto Player=Map(Here);
    const bool Pinned=Life.Pin>=0 && Life.Visible(Life.Pin);
    auto Track=[&](FVector2D End,FLinearColor C)
    {
        const double Len=(End-Player).Size();
        const FVector2D Unit=(End-Player).GetSafeNormal();
        for (double D=10;D<Len;D+=15)
        {
            const auto From=Player+Unit*D, To=Player+Unit*FMath::Min(Len,D+9.);
            Line(From.X,From.Y,To.X,To.Y,C,2.5f);
        }
    };
    if (Pinned && Life.Pin!=Selected) Track(Map(Life.Point(*Field,Life.Pin)),Fade(Ice,.52f));
    if (Life.Visible(Selected)) Track(Map(Life.Point(*Field,Selected)),Ice);
    if (Life.War.District>=0)
    {
        const auto Site=Map(Life.War.Muster);
        Ring(Site.X,Site.Y,32,Fade(Directorate,.48f),0,360,3);
        Ring(Site.X,Site.Y,37,Fade(Directorate,.35f));
    }
    if (Life.Visible(9) && (Selected==9 || Life.Pin==9))
    {
        const auto A=Map(FPoser::Start()), B=Map(FPoser::End());
        Line(A.X,A.Y,B.X,B.Y,ContactColor(9),3);
        Ring(B.X,B.Y,5,ContactColor(9),0,360,2);
    }

    Type(TEXT("N"),Left+35,Top+36,18,Frost,.5f,true);
    Line(Left+28,Top+33,Left+35,Top+18,Frost,2);
    Line(Left+42,Top+33,Left+35,Top+18,Frost,2);
    Box(Left+15,Top+Side-19,64,2,Frost);
    for (int I=0;I<3;++I) Box(Left+15+32*I,Top+Side-24,2,7,Frost);
    Type(TEXT("500 M"),Left+47,Top+Side-47,16,Frost,.5f,true);

    // Near-depot contacts can be only a few pixels apart. Move their labels
    // onto independent tracks, retaining the exact position with a leader.
    TArray<FVector2D,TInlineAllocator<FWorldLife::ContactCount+4>> Busy;
    Busy.Add(Player);
    Busy.Emplace(Left+35,Top+37);
    Busy.Emplace(Left+47,Top+Side-30);
    if ((Player-Depot).Size()>20)
    {
        Busy.Add(Depot);
        Diamond(Depot.X,Depot.Y,6,Frost);
    }
    for (int Pass=-1;Pass<FWorldLife::ContactCount;++Pass)
    {
        if (Pass==Selected) continue;
        const int I=Pass<0?Selected:Pass;
        if (!Life.Visible(I)) continue;
        const auto Anchor=Map(Life.Point(*Field,I));
        FVector2D Badge=Anchor;
        for (int K=0;K<=64;++K)
        {
            if (K)
            {
                const double Angle=PI*.25*(K-1);
                Badge=Anchor+FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*(47.*(1+(K-1)/8));
            }
            if (Badge.X<Left+24 || Badge.Y<Top+24 || Badge.X>Left+Side-24 || Badge.Y>Top+Side-24) continue;
            if (!Busy.ContainsByPredicate([&](FVector2D Used){return (Used-Badge).Size()<44.;})) break;
        }
        Busy.Add(Badge);
        const FLinearColor Accent=ContactColor(I);
        if (!Badge.Equals(Anchor))
        {
            Line(Badge.X,Badge.Y,Anchor.X,Anchor.Y,Fade(Accent,.84f),1.4f);
            Box(Anchor.X-2,Anchor.Y-2,4,4,Accent);
        }
        const bool Focus=Selected==I;
        Box(Badge.X-15,Badge.Y-15,30,30,Focus?Ice:Ink);
        Box(Badge.X-15,Badge.Y+12,30,3,Accent);
        Type(FString::FromInt(I+1),Badge.X,Badge.Y-11,I>=9?18:20,Focus?Ink:Frost,.5f,true);
        if (Life.Pin==I) Diamond(Badge.X,Badge.Y,21,Ice);
        if (Focus) for (int Q=0;Q<4;++Q) Ring(Badge.X,Badge.Y,22,Ice,Q*90-21,Q*90+21,2);
    }
    const FVector Fwd=FRotator(0,Field->Pilot->Look.Yaw,0).Vector();
    const FVector2D Dir(Fwd.Y,-Fwd.X);
    Ring(Player.X,Player.Y,7,Ink,0,360,5);
    Ring(Player.X,Player.Y,7,Ice,0,360,3);
    Line(Player.X,Player.Y,Player.X+Dir.X*18,Player.Y+Dir.Y*18,Ice,3);

    Type(TEXT("CONTACTS"),782,127,17,Mist,0,true);
    Type(TEXT("STATUS"),1160,127,17,Mist,0,true);
    Type(TEXT("RANGE"),1515,127,17,Mist,1,true);
    for (int I=0;I<FWorldLife::ContactCount;++I)
    {
        const float Y=157+I*37+(I>=4?6:0)+(I>=6?6:0)+(I>=10?6:0);
        const bool Focus=Selected==I, Live=Life.Visible(I);
        FLinearColor Accent=ContactColor(I);
        if (!Live) Accent=Fade(Mist,.64f);
        Box(782,Y,733,35,Focus?Fade(Ice,.13f):Fade(Mist,.035f));
        Box(782,Y,3,35,Focus?Ice:Accent);
        Box(798,Y+4,34,27,Focus?Ice:Fade(Accent,.12f));
        Type(FString::FromInt(I+1),815,Y+8,18,Focus?Ink:Accent,.5f,true);
        const FString Name=Life.Name(I).ToUpper();
        Type(Name,849,Y+6,Fit(*this,*MonoFont,Scale,Name,22,249),Live?Frost:Mist);
        if (Live && Life.HasLead(*Field,I)) Type(TEXT("NEW"),1090,Y+9,16,Ochre,1,true);
        if (Life.Pin==I) Diamond(1118,Y+17,9,Ice);
        FString Status=TEXT("QUIET");
        if (I<4) Status=Life.War.District==I?FString(TEXT("CONTESTED")):Life.Faction(OwnerAt(Log,I)).ToUpper();
        else if (I<6) Status=TEXT("TRADER");
        else if (I==6 && Live) Status=ClockLabel(Life.Mayday);
        else if (I==7) Status=Live?ClockLabel(Life.War.Seconds):TEXT("IN ")+ClockLabel(Log.WarClock);
        else if (I==8 && Live) Status=FString::Printf(TEXT("%d TRACKING"),Life.HunterCount(*Field));
        else if (I==9) Status=!Live?TEXT("DOWN"):Life.Poser.Hostile?TEXT("HOSTILE"):
            Life.Poser.Passed?TEXT("CLEARED"):Life.Poser.Watching?TEXT("WATCHING"):TEXT("ROAD PATROL");
        else if (I>=10 && Live)
        {
            if (const auto* Card=PilotCard(I)) Status=Card->Role;
        }
        Type(Status,1160,Y+8,Fit(*this,*MonoFont,Scale,Status,18,188,true),Accent,0,true);
        Type(Live?RangeLabel(FVector::Distance(Here,Life.Point(*Field,I))):FString(TEXT("--")),
             1500,Y+8,18,Live?Frost:Mist,1,true);
    }
    Box(782,674,733,96,Fade(Ice,.06f));
    const bool Warning=Field->Toast>0 && !Field->GoodToast;
    const FString Info=Warning?Field->Message:Life.Detail(*Field,Selected);
    const FString Who=Selected<6 || Selected>=10?Life.Agent(Selected).ToUpper():Life.Name(Selected).ToUpper();
    Type(Who,800,687,Fit(*this,*MonoFont,Scale,Who,21,435,true),Ice,0,true);
    if (Selected==Life.Pin) Type(TEXT("TRACKED"),1497,687,19,Ice,1,true);
    Type(Info,800,725,Fit(*this,*MonoFont,Scale,Info,22,698),Warning?Directorate:Frost);

    Box(85,795,1430,1,Fade(Mist,.39f));
    Type(TEXT("UP / DOWN    SELECT"),85,822,20,Frost,0,true);
    Type(TEXT("ENTER / A    TRACK"),462,822,20,Life.Visible(Selected)?Ice:Mist,0,true);
    Type(TEXT("BACKSPACE / B    CLEAR"),856,822,20,Pinned?Frost:Mist,0,true);
    Type(TEXT("M / MENU    RETURN"),1515,822,20,Ochre,1,true);
}

void AVisor::Contact()
{
    using namespace BasinInset;
    const auto& Life=Field->WorldLife;
    const auto& Log=*Field->Book;
    const int V=Life.Vendor;
    const auto* Card=PilotCard(V);
    if (!Card) return;
    const bool TradingPost=V<6;
    const bool Talking=Life.Talking || !TradingPost;
    const int OwnerIndex=OwnerAt(Log,V);
    const FLinearColor Accent=V>=10?Witness:V>=4?Ochre:Claim(OwnerIndex);
    const FString Name=Life.Name(V).ToUpper();
    const FString Speaker=Card->Name;
    const auto Stock=Life.Stock(*Field);
    Box(800-W*.5f,450-H*.5f,W,H,Fade(Ink,.94f));
    Box(85,43,7,42,Accent);
    Type(Name,107,36,Fit(*this,*MonoFont,Scale,Name,48,621),Frost);
    if (Talking) Type(TEXT("CONVERSATION"),1515,50,25,Accent,1,true);
    else Type(FString::Printf(TEXT("%02d ALLOY     %02d PARTS      %05d CR"),Log.Scrap,Log.Parts,Log.Credits),
              1515,50,25,Frost,1,true);
    Box(85,109,1430,1,Fade(Mist,.38f));
    Box(85,134,390,484,Fade(Accent,.047f));
    Box(85,134,390,3,Accent);
    Type(TradingPost?Card->Role:TEXT("PILOT"),110,160,18,Accent,0,true);
    Type(FString::Printf(TEXT("ID  %02d"),V+1),450,160,18,Mist,1,true);
    // Nested radio rings and a contact's initials identify the other pilot.
    const float CX=280,CY=303;
    for (int I=0;I<36;++I) Ring(CX,CY,92,Fade(Accent,.56f),I*10,I*10+3,3.f);
    Ring(CX,CY,79,Fade(Accent,.44f));
    for (int I=0;I<4;++I) Ring(CX,CY,79,Accent,90*I-16,90*I+16,3.f);
    const int32 Gap=Speaker.Find(TEXT(" "));
    const FString Initials=Gap>0?Speaker.Left(1)+Speaker.Mid(Gap+1,1):Speaker.Left(2);
    Type(Initials,CX,CY-33,61,Frost,.5f,true);
    Type(Speaker,CX,421,Fit(*this,*MonoFont,Scale,Speaker,31,350),Frost,.5f);
    Type(TradingPost?Life.Faction(OwnerIndex).ToUpper():FString(Card->Role),CX,464,20,Accent,.5f,true);
    Box(110,519,340,1,Fade(Mist,.38f));
    if (Talking)
    {
        Type(TEXT("REPLIES HEARD"),110,542,18,Mist,0,true);
        int Heard=0;
        for (int I=0;I<Stock.Num();++I)
        {
            const bool Known=Stock[I].Price==TEXT("HEARD");
            if (Known) ++Heard;
            const float Width=346.f/Stock.Num();
            Box(110+I*Width,578,Width-6,7,Known?Accent:Fade(Accent,.2f));
        }
        Type(FString::Printf(TEXT("%d / %d"),Heard,Stock.Num()),450,542,18,Frost,1,true);
        Type(TEXT("QUESTIONS"),513,137,18,Mist,0,true);
        Type(TEXT("STATUS"),1492,137,18,Mist,1,true);
    }
    else
    {
        Type(TEXT("ARMOR"),110,542,18,Mist,0,true);
        Type(FString::Printf(TEXT("%.0f / %.0f"),Field->Pilot->HP,Field->Pilot->MaxHP),450,542,18,Frost,1,true);
        Type(TEXT("BOUNTY HEAT"),110,574,18,Mist,0,true);
        Type(FString::Printf(TEXT("%d / 100"),Log.Heat),450,574,18,Log.Heat>0?Directorate:Frost,1,true);
    }

    for (int I=0;I<Stock.Num();++I)
    {
        const auto& Item=Stock[I];
        const bool Focus=I==Life.Choice;
        const float Y=Talking?178+74*I:134+70*I;
        const float Height=Talking?70:66;
        Box(513,Y,1002,Height,Focus?Fade(Ice,.124f):Fade(Mist,.039f));
        if (Focus)
        {
            Box(513,Y,4,Height,Ice);
            Line(494,Y+25,502,Y+33,Ice,2);
            Line(502,Y+33,494,Y+41,Ice,2);
        }
        if (Talking)
        {
            const bool Follow=Item.Price==TEXT("FOLLOW UP");
            const bool Known=Item.Price==TEXT("HEARD");
            const FLinearColor Tint=Known?Mist:Follow?Ochre:Ice;
            const float X=Follow?576.f:541.f;
            if (Follow)
            {
                Line(543,Y+10,543,Y+24,Ochre,2);
                Line(543,Y+24,561,Y+24,Ochre,2);
                Line(555,Y+18,561,Y+24,Ochre,2);
                Line(555,Y+30,561,Y+24,Ochre,2);
            }
            Type(Item.Label,X,Y+7,Fit(*this,*MonoFont,Scale,Item.Label,25,1322-X),Focus||!Known?Frost:Mist);
            Type(Item.Detail,X,Y+39,Fit(*this,*MonoFont,Scale,Item.Detail,19,1322-X),Focus?Frost:Mist);
            Box(1346,Y+20,146,30,Fade(Tint,.105f));
            Type(Item.Price,1419,Y+25,Fit(*this,*MonoFont,Scale,Item.Price,18,134,true),Tint,.5f,true);
            continue;
        }
        Type(Item.Label,541,Y+6,Fit(*this,*MonoFont,Scale,Item.Label,25,535),Item.Ready||Focus?Frost:Mist);
        Type(Item.Price,1492,Y+9,Fit(*this,*MonoFont,Scale,Item.Price,21,389,true),Item.Ready?Ochre:Mist,1,true);
        Type(Item.Detail,541,Y+37,Fit(*this,*MonoFont,Scale,Item.Detail,19,935),Focus?Frost:Mist);
    }
    if (Field->Toast>0)
        Type(Field->Message,800,633,Fit(*this,*MonoFont,Scale,Field->Message,22,1410),
             Field->GoodToast?Ice:Directorate,.5f);
    Box(85,674,1430,1,Fade(Mist,.39f));
    Type(TEXT("UP / DOWN   SELECT"),85,695,19,Frost,0,true);
    if (Talking)
    {
        Type(TEXT("ENTER / A   ASK"),388,695,19,Ice,0,true);
        Type(TEXT("V / RS   REPLAY"),652,695,19,Frost,0,true);
        if (TradingPost)
        {
            Type(TEXT("BACKSPACE / B   MARKET"),914,695,19,Frost,0,true);
            Type(TEXT("TAB / MENU   LEAVE"),1515,695,19,Ochre,1,true);
        }
        else Type(TEXT("BACKSPACE / B   LEAVE"),1515,695,19,Ochre,1,true);
        return;
    }
    Type(TEXT("ENTER / A   CONFIRM"),481,695,19,Stock.IsValidIndex(Life.Choice)&&Stock[Life.Choice].Ready?Ice:Mist,0,true);
    Type(TEXT("V / RS   TALK"),864,695,19,Frost,0,true);
    Type(TEXT("BACKSPACE / B   RETURN"),1515,695,19,Ochre,1,true);
}

void AVisor::WorldOverlay()
{
    using namespace BasinInset;
    const auto& Life=Field->WorldLife;
    const auto& Log=*Field->Book;
    const FVector Here=Field->Pilot->GetActorLocation();
    const bool Pinned=!Field->Wave && Life.Pin>=0 && Life.Visible(Life.Pin);
    Type(TEXT("M   MAP"),1221,76,17,Ice,0,true);
    Type(TEXT("TAB   DISPATCH"),1543,76,17,Ochre,1,true);
    if (Field->Wave) return;

    // Reveal the nearest untracked contact on the compass. Clamp bearings
    // outside its arc to a turn cue on the shorter side of the compass.
    auto CanTalk=[&](int I)
    {
        return PilotCard(I) && Life.Visible(I) && (I!=9 || (Life.Poser.Passed && !Life.Poser.Hostile));
    };
    int Nearby=-1;
    double Closest=22500;
    for (int I=0;I<FWorldLife::ContactCount;++I)
    {
        if (I==Life.Pin || !CanTalk(I)) continue;
        const double D=FVector::Distance(Here,Life.Point(*Field,I));
        if (D<Closest) { Closest=D; Nearby=I; }
    }
    if (Nearby>=0)
    {
        const FVector To=Life.Point(*Field,Nearby)-Here;
        const double Bearing=FRotator::NormalizeAxis(To.Rotation().Yaw-Field->Pilot->Look.Yaw);
        const float X=800+5*FMath::Clamp(Bearing,-43.,43.);
        const float Turn=Bearing>43 ? 1 : Bearing<-43 ? -1 : 0;
        const FLinearColor C=Nearby>=10?Witness:Nearby<4?Ice:Ochre;
        Box(X-98,106,196,25,Fade(Ink,.77f));
        if (Turn)
        {
            Line(X+Turn*94,118,X+Turn*88,112,C,2);
            Line(X+Turn*94,118,X+Turn*88,124,C,2);
        }
        else
        {
            Line(X-6,106,X,100,C,2);
            Line(X+6,106,X,100,C,2);
        }
        const FString Label=Life.Name(Nearby).ToUpper()+TEXT("  ")+RangeLabel(Closest);
        Type(Label,X,109,Fit(*this,*MonoFont,Scale,Label,17,162,true),C,.5f,true);
    }

    // A compact event strip sits above the play area. Show only current
    // contacts so the cockpit stays clear while the basin is quiet.
    float Y=Field->Pilot->Cockpit?137.f:112.f;
    auto Strip=[&](FString Label,FString Value,FLinearColor Tint)
    {
        Box(1209,Y,335,26,Fade(Ink,.73f));
        Box(1542,Y,2,26,Tint);
        Type(Label,1220,Y+3,Fit(*this,*MonoFont,Scale,Label,17,202,true),Tint,0,true);
        Type(Value,1530,Y+3,Fit(*this,*MonoFont,Scale,Value,17,98,true),Frost,1,true);
        Y+=28;
    };
    if (Life.Visible(8) && Life.Chase>0)
        Strip(TEXT("BREAK PURSUIT"),ClockLabel(3.f-Life.Chase),Ice);
    else if (Life.Visible(8))
        Strip(TEXT("HUNTERS"),FString::Printf(TEXT("%d"),Life.HunterCount(*Field)),Directorate);
    else if (Log.Heat>0) Strip(TEXT("HEAT"),FString::Printf(TEXT("%d / 100"),Log.Heat),Ochre);
    if (Life.Visible(6)) Strip(TEXT("DISTRESS"),ClockLabel(Life.Mayday),Ice);
    if (Life.War.District>=0)
        Strip(Life.Name(Life.War.District).ToUpper()+TEXT("  /  WAR"),ClockLabel(Life.War.Seconds),Directorate);
    if (Pinned)
        Strip(FString::Printf(TEXT("%d  %s"),Life.Pin+1,*Life.Name(Life.Pin).ToUpper()),
              RangeLabel(FVector::Distance(Here,Life.Point(*Field,Life.Pin))),Ice);

    // Leave the 607 salvage prompt and the 690 message line undisturbed.
    FString Action;
    if (CanTalk(Life.Nearby))
    {
        if (Life.Nearby==9) Action=TEXT("I / D-PAD RIGHT    TALK TO POSER");
        else Action=FString::Printf(TEXT("I / D-PAD RIGHT    TALK TO %s    /    %s"),
                 *Life.Agent(Life.Nearby).ToUpper(),*Life.Name(Life.Nearby).ToUpper());
    }
    if (Life.Visible(6) && FVector::Distance(Here,Life.Crash)<12000 &&
        (Action.IsEmpty() || Life.Link>0 || Life.Pin==6))
    {
        const int Guard=Field->Remaining(13);
        if (Guard>0) Action=FString::Printf(TEXT("DISTRESS    /    CLEAR THE AMBUSH    %d LEFT"),Guard);
        else Action=FString::Printf(TEXT("RESCUE    /    SHIELD WITHIN 23 M    %02d%%"),
                                    FMath::Clamp(int32(Life.Link*100.f/3.f),0,100));
    }
    if (Action.IsEmpty() && Life.War.District>=0 &&
        FVector::Dist2D(Here,Life.War.Muster)<20500 && (!Pinned || Life.Pin!=7 || Field->Active>=0))
        Action=Life.War.Order(*Field);
    if (Action.IsEmpty() && Life.Poser.Watching && !Life.Poser.Hostile && !Life.Poser.Passed)
        Action=TEXT("POSER    /    WALK THE PAINTED LINE");
    if (!Action.IsEmpty())
    {
        const float TopY=Field->Near>=0?651.f:610.f;
        Box(512,TopY,576,33,Fade(Ink,.91f));
        Box(512,TopY,3,33,Ice);
        Type(Action,800,TopY+6,Fit(*this,*MonoFont,Scale,Action,19,542,true),Ice,.5f,true);
    }
}
