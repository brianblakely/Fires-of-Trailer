#include "Ashfall.h"
#include "VisorStyles.h"
#include "CanvasItem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GlobalRenderResources.h"

namespace Visor
{
FLinearColor Fade(FLinearColor C, float Alpha)
{
    C.A *= FMath::Clamp(Alpha,0.f,1.f);
    return C;
}

FString RangeLabel(double Cm)
{
    return Cm < 100000 ? FString::Printf(TEXT("%.0f M"),Cm*.01)
                       : FString::Printf(TEXT("%.2f KM"),Cm*.00001);
}

static void SetFace(UFont& Face,float Scale,float Height,bool Mono)
{
    Face.LegacyFontName=Mono ? TEXT("Mono") : (Height>=25 ? TEXT("Bold") : TEXT("Regular"));
    Face.LegacyFontSize=FMath::Clamp(FMath::RoundToInt(Height*Scale*.78f),12,96);
}

// Use the same glyph metrics as Type. A long job title must fit inside the
// cockpit display as well as in the wider dispatch list.
float Fit(const AVisor& HUD,UFont& Face,float Scale,const FString& Text,
          float Height,float Limit,bool Mono)
{
    for (int Pass=0; Pass<3; ++Pass)
    {
        SetFace(Face,Scale,Height,Mono);
        float Width=0,Em=0;
        HUD.GetTextSize(Text,Width,Em,&Face);
        if (Em<=0 || Width*Height<=Limit*Em) break;
        Height=Limit*Em/Width*.985f;
    }
    return Height;
}
}

// Draw in a centred 1600 × 900 safe region, including on ultrawide displays.
void AVisor::Type(FString S, float X, float Y, float Height, FLinearColor C, float Align, bool Mono)
{
    if (S.IsEmpty() || C.A <= 0) return;
    // Canvas scales cached glyphs. Rasterize close to the requested size in
    // our own runtime font, leaving the engine's shared UI fonts untouched.
    UFont* Face = MonoFont.Get();
    Visor::SetFace(*Face,Scale,Height,Mono);
    float Width = 0, Em = 0;
    GetTextSize(S,Width,Em,Face);
    if (Em <= 0) return;
    const float Factor = Height*Scale/Em;
    const float Left = FMath::RoundToFloat((X+W*.5f-800)*Scale - Width*Factor*Align);
    const float Top = FMath::RoundToFloat((Y+H*.5f-450)*Scale);
    if (C.GetLuminance()>.1f)
        DrawText(S,FLinearColor(0,0,0,.66f*C.A),Left+1,Top+1,Face,Factor);
    DrawText(S,C,Left,Top,Face,Factor);
}

void AVisor::Box(float X,float Y,float Width,float Height,FLinearColor C)
{
    if (C.A>0 && Width>0 && Height>0)
        DrawRect(C,(X+W*.5f-800)*Scale,(Y+H*.5f-450)*Scale,Width*Scale,Height*Scale);
}

void AVisor::Line(float X,float Y,float XX,float YY,FLinearColor C,float Thickness)
{
    // Canvas lines discard alpha. A rotated white tile preserves translucent sights.
    const float Dx=XX-X, Dy=YY-Y;
    const float Len=FMath::Sqrt(Dx*Dx+Dy*Dy);
    if (Len<.001f || C.A<=0) return;
    const float Weight=FMath::Max(Thickness*Scale,.85f);
    FCanvasTileItem Stroke(FVector2D((X+W*.5f-800)*Scale,(Y+H*.5f-450)*Scale-Weight*.5f),
                           FVector2D(Len*Scale,Weight),C);
    Stroke.PivotPoint=FVector2D(0,.5);
    Stroke.Rotation=FRotator(0,FMath::RadiansToDegrees(FMath::Atan2(Dy,Dx)),0);
    Stroke.BlendMode=SE_BLEND_Translucent;
    Canvas->DrawItem(Stroke);
}

void AVisor::Ring(float X,float Y,float R,FLinearColor C,float From,float To,float Thickness)
{
    const int32 N=FMath::Max(2,FMath::CeilToInt(FMath::Abs(To-From)/9));
    float LastX=0,LastY=0;
    for (int32 I=0; I<=N; ++I)
    {
        const float A=FMath::DegreesToRadians(From+(To-From)*I/N);
        const float PX=X+R*FMath::Cos(A), PY=Y+R*FMath::Sin(A);
        if (I) Line(LastX,LastY,PX,PY,C,Thickness);
        LastX=PX;
        LastY=PY;
    }
}

void AVisor::Diamond(float X,float Y,float R,FLinearColor C)
{
    for (float Side : {-1.f,1.f})
    {
        Line(X,Y+R*Side,X-R,Y,C,1.8f);
        Line(X,Y+R*Side,X+R,Y,C,1.8f);
    }
}

void AVisor::DrawHUD()
{
    Super::DrawHUD();
    if (!Canvas || Canvas->ClipX<=0 || Canvas->ClipY<=0) return;
    Field=GetWorld()->GetAuthGameMode<AAshfallMode>();
    if (!Field || !Field->Pilot || !Field->Book) return;
    Scale=FMath::Min(Canvas->ClipX/1600.f,Canvas->ClipY/900.f);
    W=Canvas->ClipX/Scale;
    H=Canvas->ClipY/Scale;
    if (!MonoFont)
    {
        MonoFont=NewObject<UFont>(this);
        MonoFont->FontCacheType=EFontCacheType::Runtime;
        MonoFont->RuntimeFontSource=ERuntimeFontSource::CoreStyleDefault;
    }
    if (Field->PauseUI.Open()) { PauseView(); return; }
    switch (Field->State)
    {
        case EPhase::Pilot: if (!Field->Clean) Overlay(); break;
        case EPhase::Board: Board(); break;
        case EPhase::Basin: Basin(); break;
        case EPhase::Contact: Contact(); break;
        default: Story(); break;
    }
    const bool Briefing=Field->State==EPhase::Board || Field->State==EPhase::Contact;
    if (Field->Book->Captions && !Field->Subtitle.IsEmpty() && (Briefing || Field->State==EPhase::Pilot))
    {
        using namespace Visor;
        // Keep a clear channel between the two banks of instruments. Balance
        // two-line captions at the nearest word boundary to the midpoint.
        FString First=Field->Subtitle, Second;
        const float MaxWidth=Briefing?1140.f:704.f;
        auto Size=[&](const FString& S){return Fit(*this,*MonoFont,Scale,S,24,MaxWidth);};
        if (Size(First)<24)
        {
            const int32 Mid=First.Len()/2;
            for (int32 I=0; I<Mid; ++I)
            {
                const int32 Split=First[Mid-I]==' ' ? Mid-I : Mid+I;
                if (First[Split]!=' ') continue;
                Second=First.Mid(Split+1);
                First.LeftInline(Split);
                break;
            }
        }
        const float Font=FMath::Min(Size(First),Second.IsEmpty()?24.f:Size(Second));
        const float Y=Second.IsEmpty()?775.f:746.f;
        const float Left=800-MaxWidth*.5f-18;
        const FLinearColor Signal=Field->Radio?Ice:Ochre;
        Box(Left,Y,MaxWidth+36,850-Y,Fade(Ink,.91f));
        Box(Left,Y,3,850-Y,Signal);
        for (int32 I=0; I<4; ++I) Box(Left+18+I*6,Y+22-3*I,4,4+3*I,Signal);
        const TCHAR* Source=Field->Radio?TEXT("RADIO"):Field->State==EPhase::Contact?TEXT("CONTACT"):TEXT("BRIEFING");
        Type(FString(Source)+TEXT("    /    ")+Field->Speaker.ToUpper(),
             800,Y+8,17,Signal,.5f,true);
        Type(First,800,Y+35,Font,Frost,.5f);
        if (!Second.IsEmpty()) Type(Second,800,Y+64,Font,Frost,.5f);
    }
    // The anamorphic streak follows the actual position of the emitter.
    if (Field->Automated && Field->DemoTime>=99 && Field->DemoTime<107)
    {
        const auto& Head=Field->Pilot->Bones["Head"]->GetComponentTransform();
        const FVector Image=Project(Head.TransformPosition({116.9,-9.,8.}));
        const float X=Image.X/Scale-W*.5f+800, Y=Image.Y/Scale-H*.5f+450;
        const float Surge=FMath::Exp(-FMath::Square((Field->DemoTime-102.36f)*5.9f));
        const float Zoom=1.-FMath::SmoothStep(103.f,105.6f,Field->DemoTime);
        const float Core=7+53*Zoom*Zoom*Zoom;
        for (int I=0;I<76;++I)
        {
            const float U=I/76.f, Radius=(1090+Surge*400)*U+3;
            const float A=.021f*FMath::Square(1.f-U)+Surge*.014f;
            auto Light=[&](float R,float Height,float Gain)
            {
                // Feather both ends of the streak. Leave the white-hot core exposed.
                const float Gap=Core*(.48f+U);
                const FLinearColor Tint(1,.025f,.013f,Gain);
                Box(X-R,Y-.5f*Height,R-Gap,Height,Tint);
                Box(X+Gap,Y-.5f*Height,R-Gap,Height,Tint);
            };
            Light(Radius,2,A);
            Light(Radius*.86f,6,A*.5f);
            Light(Radius*.41f,16,A*.26f);
        }
    }
}

void AVisor::Story()
{
    using namespace Visor;
    const float T=Field->Elapsed;
    const float Left=800-W*.5f, Top=450-H*.5f;
    if (Field->State==EPhase::Departure)
    {
        Box(Left,Top,W,81-Top,FLinearColor::Black);
        Box(Left,819,W,81-Top,FLinearColor::Black);
        Type(TEXT("LAST LIFT    /    DEPARTURE"),68,30,17,Mist,0,true);
        Type(TEXT("ENTER   SKIP"),1536,30,17,Mist,1,true);
        const TCHAR* LineOfStory=T<4.5f ? TEXT("At dawn the relay answered. Five lifters were on their way.") :
              T<9.5f ? TEXT("The last one carried a machine with my father's call sign.") :
                      TEXT("For the first time since the fire, we were building something.");
        if (Field->Book->Captions) Type(LineOfStory,800,844,27,Fade(Frost,FMath::Min(T,15-T)*2),.5f);
        return;
    }
    if (Field->State==EPhase::Memory)
    {
        if (Field->Automated) return;
        Box(Left,Top,W,81-Top,FLinearColor::Black);
        Box(Left,819,W,81-Top,FLinearColor::Black);
        Type(TEXT("ENTER   SKIP"),1536,30,17,Fade(Mist,.83f),1,true);
        if (!Field->Book->Captions) return;
        struct FCue { float In,Out; const TCHAR* Text; };
        static const FCue Cues[]={
            {1,4.8f,TEXT("My father built the high lines.")},
            {5,9.8f,TEXT("From the cockpit of a thirty-foot rig, he lifted every beam.")},
            {10,15,TEXT("He was still on shift when the horizon caught fire.")},
            {16,21,TEXT("I heard him seal the hatch. Then the radio went dead.")},
            {24,29.9f,TEXT("Years later, I dug his rig out of the ash.")},
            {30.5f,35,TEXT("It took parts from six wrecks to make it walk.")},
            {35.5f,39.8f,TEXT("I take contracts to keep it walking.")}
        };
        for (const FCue& Cue : Cues)
            if (T>=Cue.In && T<=Cue.Out)
                Type(Cue.Text,800,844,27,Fade(Frost,3*FMath::Min(T-Cue.In,Cue.Out-T)),.5f);
        return;
    }
    if (Field->State==EPhase::Lost)
    {
        Box(Left,Top,W,H,Fade(Ink,.78f));
        Type(TEXT("S I G N A L   L O S T"),800,341,24,Iris,.5f,true);
        Type(TEXT("RIG DISABLED"),800,381,69,Frost,.5f);
        Box(658,491,284,50,Ochre);
        Type(TEXT("ENTER    REDEPLOY"),800,505,22,Ink,.5f,true);
        return;
    }

    // Hand-cut stencil wordmark. The two open A's repeat the sight chevron.
    for (int I=0; I<105; ++I)
    {
        const float U=I/104.f;
        Box(450+I*11.f,Top,11.1f,H,Fade(Ink,.83f*U*U*(3-2*U)));
    }
    Box(1605,Top,W*.5f-805,H,Fade(Ink,.83f));
    const float X=903, Y=295, Width=548;
    auto Stem=[&](float A,float B,float CW,float CH)
    {
        Box(X+A,Y+B,CW,CH,Frost);
    };
    auto Peak=[&](float A)
    {
        for (int I=0; I<92; ++I)
        {
            const float Edge=34-I*.374f;
            Stem(A+Edge,I,17,1.03f);
            Stem(A+68-Edge,I,17,1.03f);
        }
        Stem(A+30,61,25,12);
    };
    Peak(0);
    Stem(97,0,60,15);
    Stem(92,5,16,42);
    Stem(92,39,59,14);
    Stem(141,45,16,42);
    Stem(92,77,60,15);
    Stem(171,0,17,92);
    Stem(188,38,34,15);
    Stem(222,0,17,92);
    Stem(255,0,17,92);
    Stem(272,0,46,15);
    Stem(272,38,37,15);
    Peak(309);
    for (float L : {405.f,479.f})
    {
        Stem(L,0,17,92);
        Stem(L+17,77,52,15);
    }
    const float Mid=X+Width*.5f;
    Box(X,427,93,1.4f,Fade(Ochre,.86f));
    Box(X+Width-93,427,93,1.4f,Fade(Ochre,.86f));
    Type(TEXT("F I R E S   O F   T R A I L E R"),Mid,416,20,Ochre,.5f,true);
    // A compact optical alignment mark and a fine red flare through the pupil.
    const float Pulse=.79f+.18f*FMath::Sin(2*T);
    for (int I=0; I<70; ++I)
        Box(Mid-210+I*6.f,242,6,1.2f,Fade(Iris,Pulse*(1-FMath::Abs(35-I)/35.f)));
    Ring(Mid,242,14,Fade(Frost,.8f),22,158,1.5f);
    Ring(Mid,242,14,Fade(Frost,.8f),202,338,1.5f);
    Ring(Mid,242,6,Fade(Iris,Pulse),0,360,5);
    Box(Mid-1,241,2,2,Frost);

    Box(X,531,Width,57,Fade(Frost,.94f));
    Box(X,531,7,57,Ochre);
    Type(TEXT("DEPLOY"),X+29,545,29,Ink);
    Type(TEXT("ENTER / A"),X+Width-47,550,20,Ink,1,true);
    Line(X+Width-30,554,X+Width-24,560,Ink,2);
    Line(X+Width-30,566,X+Width-24,560,Ink,2);
    Box(X,596,Width,53,Fade(Ink,.58f));
    Type(TEXT("CATACLYSM"),X+29,610,25,Frost);
    Type(TEXT("SPACE / Y"),X+Width-47,613,20,Mist,1,true);
    if (Field->WorldLife.Enabled)
    {
        Box(X,657,Width,53,Fade(Ink,.66f));
        Type(TEXT("FREE ROAM"),X+29,671,25,Ice);
        Type(TEXT("F / X"),X+Width-47,674,20,Ice,1,true);
    }
    Type(FString::Printf(TEXT("CYCLE %02d       /       KESTREL  MK.%d"),
        Field->Book->Cycle,Field->Book->Tier+1),Mid,749,17,Fade(Mist,.93f),.5f,true);
}

void AVisor::Board()
{
    using namespace Visor;
    const auto& Log=*Field->Book;
    const FVector Here=Field->Pilot->GetActorLocation();
    Box(800-W*.5f,450-H*.5f,W,H,Fade(Ink,.93f));
    Box(85,50,7,43,Ochre);
    Type(TEXT("CONTRACT DISPATCH"),108,44,49,Frost);
    const int32 Start=Field->Chapter*10+Field->Page*5;
    const int32 Selected=Start+Field->Row;
    static const TCHAR* Chapters[]={TEXT("ASHFALL"),TEXT("LIFELINE"),
                                  TEXT("COUNTERSTRIKE"),TEXT("INHERITANCE")};
    int32 Total=0;
    for (int32 C=0; C<int32(UE_ARRAY_COUNT(Chapters)); ++C)
    {
        const bool Focus=C==Field->Chapter;
        const float X=85+C*360;
        Box(X,115,350,48,Focus?Ochre:Fade(Mist,.098f));
        const FLinearColor Accent=Focus?Ink:(Field->Active>=0 && Field->Active/10==C?Ochre:Frost);
        int32 Paid=0;
        for (int32 J=0; J<10; ++J)
        {
            const int32 Index=C*10+J;
            const bool Done=Field->Paid(Index);
            Paid+=Done;
            Box(X+J*35,166,33,3,Done?Ice:(Field->Active==Index?Ochre:Fade(Mist,.25f)));
        }
        Total+=Paid;
        Type(FString::Printf(TEXT("%02d"),C+1),X+16,130,18,Focus?Ink:Mist,0,true);
        Type(Chapters[C],X+58,127,23,Accent,0,true);
        Type(FString::Printf(TEXT("%d/10"),Paid),X+334,130,18,Focus?Ink:(Paid==10?Ice:Mist),1,true);
    }
    Type(FString::Printf(TEXT("TOUR %02d    /    %02d OF %d PAID"),Log.Cycle,Total,Field->Jobs.Num()),1063,60,21,Ice,1,true);
    Type(FString::Printf(TEXT("%02d PARTS    %05d CR"),Log.Parts,Log.Credits),1515,57,26,Frost,1,true);
    Type(TEXT("LEFT / RIGHT   CHAPTER"),85,186,18,Frost,0,true);
    Type(FString::Printf(TEXT("Z / LB   PAGE %d OF 2"),Field->Page+1),415,186,18,Ochre,0,true);
    Type(TEXT("RANGE"),800,186,18,Mist,1,true);
    Type(TEXT("PAY"),914,186,18,Mist,1,true);
    Type(TEXT("STATUS"),1049,186,18,Mist,1,true);
    // Use the live objective on return legs and moving targets.
    auto Location=[&](int32 I){ return Field->Active==I?Field->Destination():Field->Jobs[I].At; };
    for (int32 I=Start; I<FMath::Min(Start+5,Field->Jobs.Num()); ++I)
    {
        const FJob& Job=Field->Jobs[I];
        const bool Paid=Field->Paid(I), Active=I==Field->Active;
        const bool Locked=!Paid && !Field->Available(I);
        const float Y=217+88*(I-Start);
        const FLinearColor Accent=Paid||Locked?Mist:(Active?Ochre:Frost);
        if (I==Selected)
        {
            Box(85,Y,981,87,Fade(Ice,.105f));
            Line(62,Y+35,72,Y+45,Ice,2);
            Line(72,Y+45,62,Y+55,Ice,2);
        }
        if (Active)
        {
            Box(85,Y,981,87,Fade(Ochre,.1f));
            Box(85,Y,4,87,Ochre);
        }
        else Box(85,Y,981,1,Fade(Mist,.22f));
        Box(106,Y+23,42,43,I==Selected?Ice:Active?Ochre:Fade(Mist,.17f));
        Type(FString::FromInt((I+1)%10),127,Y+31,27,I==Selected||Active?Ink:Accent,.5f,true);
        const FString Name=Job.Name.ToUpper();
        Type(Name,172,Y+12,Fit(*this,*MonoFont,Scale,Name,26,282),Accent);
        Type(Job.Area.ToUpper(),469,Y+16,19,Active?Ochre:Mist,0,true);
        const FString Brief=Locked ? FString(TEXT("Complete the other nine contracts in this chapter to unlock.")) : Job.Brief;
        Type(Brief,172,Y+49,Fit(*this,*MonoFont,Scale,Brief,20,520),Paid?Mist:Frost);
        Type(RangeLabel(FVector::Distance(Here,Location(I))),800,Y+32,19,Mist,1,true);
        Type(FString::Printf(TEXT("%d CR"),Job.Pay),914,Y+32,19,Accent,1,true);
        Type(Paid?TEXT("PAID"):Locked?TEXT("LOCKED"):Active?TEXT("ACTIVE"):TEXT("OPEN"),1049,Y+32,19,
             Paid?Ice:Accent,1,true);
    }
    // Zoom in on the inner jobs. Clamp off-map bearings to the grid edge.
    Type(Field->Chapter?TEXT("BASIN NETWORK"):Start?TEXT("OUTER DISTRICTS"):TEXT("INNER BASIN"),1115,186,19,Mist,0,true);
    Type(Start?TEXT("5.0 KM"):TEXT("2.4 KM"),1515,186,18,Mist,1,true);
    Box(1115,217,400,276,Fade(Mist,.064f));
    auto Map=[&](FVector P)
    {
        const double S=132./FMath::Max(Start?250000.:120000.,FMath::Max(FMath::Abs(P.X),FMath::Abs(P.Y)));
        return FVector2D(1315+P.Y*S,350-P.X*S);
    };
    for (int I=-4; I<=4; ++I)
    {
        Box(1315+I*33,218,1,264,Fade(Mist,.17f));
        Box(1183,350+I*33,264,1,Fade(Mist,.17f));
    }
    Type(TEXT("N"),1149,232,17,Frost,.5f,true);
    Line(1144,231,1149,223,Mist,1.4f);
    Line(1154,231,1149,223,Mist,1.4f);
    if (Start)
    {
        for (int I=5;I<9;++I)
        {
            const FVector2D Road=Map(Field->Jobs[I].At);
            Line(1315,350,Road.X,Road.Y,Fade(Mist,.34f),2);
        }
        for (int Side:{-1,1})
        {
            Line(1230,350+Side*85,1400,350+Side*85,Fade(Ice,.17f),2);
            Line(1315+Side*85,265,1315+Side*85,435,Fade(Ice,.17f),2);
        }
    }
    const FVector2D Player=Map(Here);
    const bool AtBase=(Player-FVector2D(1315,350)).Size()<13;
    if (!AtBase) Diamond(1315,350,6,Mist);
    Type(TEXT("BASE"),1327,341,16,AtBase?Ice:Mist,0,true);
    if (Field->Jobs.IsValidIndex(Selected))
    {
        const auto Preview=Map(Location(Selected));
        Line(Player.X,Player.Y,Preview.X,Preview.Y,Fade(Ice,.72f),1.5f);
    }
    // Contracts can share a site. Offset overlapping markers in small rings,
    // with leader lines back to the actual locations.
    TArray<FVector2D,TInlineAllocator<8>> Occupied;
    Occupied.Add(Player);
    Occupied.Add(FVector2D(1315,350));
    Occupied.Add(FVector2D(1350,350));
    for (int32 I=Start; I<FMath::Min(Start+5,Field->Jobs.Num()); ++I)
    {
        const FVector2D Site=Map(Location(I));
        const bool Active=Field->Active==I;
        const FLinearColor Mark=I==Selected?Ice:Active?Ochre:Field->Paid(I)?Fade(Ice,.55f):Frost;
        if (Active && I!=Selected) Line(Player.X,Player.Y,Site.X,Site.Y,Fade(Ochre,.7f),1.4f);
        FVector2D Badge=Site;
        for (int N=0; N<=24; ++N)
        {
            if (N>0)
            {
                const double A=(N-1)*PI*.25;
                Badge=Site+FVector2D(FMath::Cos(A),FMath::Sin(A))*(36.*(1+(N-1)/8));
            }
            if (Badge.X<1135 || Badge.X>1495 || Badge.Y<236 || Badge.Y>474) continue;
            if (!Occupied.ContainsByPredicate([&](FVector2D P){ return (P-Badge).Size()<34; })) break;
        }
        Occupied.Add(Badge);
        if (!Badge.Equals(Site)) Line(Site.X,Site.Y,Badge.X,Badge.Y,Mark);
        Box(Badge.X-11,Badge.Y-11,22,22,I==Selected?Ice:Ink);
        Diamond(Badge.X,Badge.Y,16,Mark);
        Type(FString::FromInt((I+1)%10),Badge.X,Badge.Y-8,17,I==Selected?Ink:Mark,.5f,true);
    }
    Ring(Player.X,Player.Y,8,Ink,0,360,4);
    Ring(Player.X,Player.Y,6,Ice,0,360,3);
    const FVector Forward=FRotator(0,Field->Pilot->Look.Yaw,0).Vector();
    Line(Player.X,Player.Y,Player.X+Forward.Y*17,Player.Y-Forward.X*17,Ice,2);

    const TCHAR* Equipment=Log.Fit==3 ? TEXT("BASTION") : Log.Fit==1 ? TEXT("SHRIKE") : Log.Fit==2 ? TEXT("SIEGE") : TEXT("KESTREL");
    Type(FString::Printf(TEXT("%s   /   MK.%d"),Equipment,Log.Tier+1),1115,518,24,Frost,0,true);
    Type(FString::Printf(TEXT("%.0f / %.0f HP"),Field->Pilot->HP,Field->Pilot->MaxHP),1515,518,21,Mist,1,true);
    if (Log.Tier<3)
    {
        const int32 Parts=4+Log.Tier*2, Pay=200+Log.Tier*100;
        Type(TEXT("+20 armor    /    +25% cannon damage"),1115,554,20,Mist);
        const bool Ready=Log.Parts>=Parts && Log.Credits>=Pay;
        Box(1115,597,400,57,Ready?Ochre:Fade(Mist,.11f));
        Type(TEXT("G/X  REFIT"),1134,615,20,Ready?Ink:Ochre,0,true);
        Type(FString::Printf(TEXT("%d PARTS    %d CR"),Parts,Pay),1496,615,21,Ready?Ink:Frost,1,true);
    }
    else Type(TEXT("FRAME FULLY RESTORED"),1115,560,20,Ice,0,true);

    Box(85,664,1430,1,Fade(Mist,.49f));
    Type(TEXT("UP / DOWN   SELECT"),85,689,19,Frost,0,true);
    if (Field->Jobs.IsValidIndex(Selected))
    {
        const FString Caller=Field->Contact(Selected).ToUpper();
        Type(FString::Printf(TEXT("V / RS    BRIEFING    /    %s"),*Caller),368,689,19,Ice,0,true);
        if (Field->Wave) Type(TEXT("LAST LIFT ACTIVE"),1049,689,20,Ochre,1,true);
        else if (Field->Paid(Selected)) Type(TEXT("PAID"),1049,689,20,Ice,1,true);
        else if (!Field->Available(Selected)) Type(TEXT("LOCKED"),1049,689,20,Mist,1,true);
        else Type(Field->Active==Selected?TEXT("ENTER / A   RESUME"):TEXT("ENTER / A   ACCEPT"),
                  1049,689,20,Ochre,1,true);
    }
    if (Field->WorldLife.Enabled) Type(TEXT("M / LS  MAP"),1115,689,19,Ice,0,true);
    Type(TEXT("TAB / MENU   RETURN"),1515,689,19,Ochre,1,true);
    if (Log.Captions && !Field->Subtitle.IsEmpty()) return;
    Type(TEXT("B / Y   SWITCH KIT     BACKSPACE / B   FREE ROAM     1 - 0   TAKE CONTRACT BY NUMBER"),
         85,737,18,Frost,0,true);
    Type(TEXT("WASD  MOVE    SHIFT  BOOST    SPACE  LIFT    CTRL  DODGE    C  COCKPIT    H  VISOR    E  SALVAGE    R  PATCH"),85,766,18,Mist,0,true);
    Type(Log.Fit==3?TEXT("HOLD LMB  LANCE    SHIFT  HOVER IN FLIGHT    RMB  SHIELD    Q  MISSILES    X + F  COMBO    T  TRACK"):
         TEXT("LMB  CANNON    RMB  SHIELD    Q  MISSILES    X  KNEE    F  EMP PUNCH    X + F  COMBO    T  TRACK"),85,795,18,Mist,0,true);
    if (Field->Toast>0) Type(Field->Message,85,829,23,Field->GoodToast?Ice:Iris);
    else if (Field->Wave) Type(TEXT("LAST LIFT    /    DEPOT DEFENCE"),85,829,21,Ochre,0,true);
    else if (Field->CoreClear() && !Log.Evacuated)
        Type(TEXT("RETURN TO YOUR RIG AND LAND AT THE DEPOT    /    V OR D-PAD LEFT   CALL LAST LIFT"),85,829,19,Ochre,0,true);
    if (Field->CoreClear() && !Field->Wave && Field->Active<0)
        Type(TEXT("N / RB   NEW TOUR"),1515,829,19,Ochre,1,true);
}

void AVisor::Radar()
{
    using namespace Visor;
    const ADrifter& Rig=*Field->Pilot;
    const FVector Here=Rig.GetActorLocation();
    const float Heading=FRotator::ClampAxis(Rig.Look.Yaw);
    static const TCHAR* Points[]={TEXT("N"),TEXT("NE"),TEXT("E"),TEXT("SE"),TEXT("S"),TEXT("SW"),TEXT("W"),TEXT("NW")};
    for (int D=0; D<360; D+=5)
    {
        const float Delta=FRotator::NormalizeAxis(D-Heading);
        if (FMath::Abs(Delta)>49) continue;
        const float X=800+Delta*5;
        const float A=FMath::Min(1.f,(49-FMath::Abs(Delta))*.14f);
        Box(X,53,1.5f,D%15==0?11:5,Fade(Frost,.82f*A));
        if (D%45==0) Type(Points[D/45],X,32,17,Fade(Frost,A),.5f,true);
    }
    Line(793,72,800,65,Ochre,2);
    Line(807,72,800,65,Ochre,2);
    Type(FString::Printf(TEXT("%03d"),FMath::RoundToInt(Heading)%360),800,76,17,Frost,.5f,true);

    // Keep marks inside the usable field of view. A contact behind the rig
    // moves to the side requiring the shortest turn, never into the sight.
    auto Mark=[&](FVector At,float& X,float& Y)
    {
        const FVector P=Project(At);
        if (P.Z<=0)
        {
            const float Bearing=FRotator::NormalizeAxis((At-Here).Rotation().Yaw-Heading);
            X=Bearing<0?73:1527;
            Y=450;
            return false;
        }
        const float DX=P.X/Scale-W*.5f, DY=P.Y/Scale-H*.5f;
        const float Limit=FMath::Max3(1.f,FMath::Abs(DX)/727.f,FMath::Abs(DY)/275.f);
        X=800+DX/Limit;
        Y=450+DY/Limit;
        return Limit<=1;
    };

    const FVector Goal=Field->Destination();
    const auto& Life=Field->WorldLife;
    const bool HasPin=Life.Enabled && !Field->Wave && Life.Pin>=0 && Life.Visible(Life.Pin);
    const bool Mission=Field->Active>=0 || Field->Wave || (!HasPin && Field->CoreClear() && !Field->Book->Evacuated &&
        Here.Size2D()>=3300);
    float MissionX=0,MissionY=0;
    if (Mission)
    {
        float X,Y;
        const bool InView=Mark(Goal,X,Y);
        // Dock the objective above a contact rather than covering its armor gauge.
        if (InView && (Field->Active==0 || Field->Active==3 || Field->Active==6 || Field->Active==8 ||
                       (Field->Active>=10 && Field->Lock && Field->Lock->Center().Equals(Goal,300.)) || Field->Wave)) Y-=54;
        Diamond(X,Y,13,Fade(Ink,.9f));
        Diamond(X,Y,11,Ochre);
        Box(X-2,Y-2,4,4,Ochre);
        const auto Label=RangeLabel(FVector::Distance(Here,Goal));
        Box(X-42,Y-38,84,20,Fade(Ink,.57f));
        Type(Label,X,Y-37,17,Frost,.5f,true);
        MissionX=X;
        MissionY=Y;
    }
    if (HasPin)
    {
        const FVector Waypoint=Life.Point(*Field,Life.Pin);
        float X,Y;
        const bool InView=Mark(Waypoint,X,Y);
        if (InView && (Life.Pin>=6 || (FMath::Abs(X-800)<82 && FMath::Abs(Y-450)<70)))
            Y=FMath::Max(188.f,Y-85);
        if (Mission && FMath::Abs(MissionX-X)<112 && FMath::Abs(MissionY-Y)<60)
            Y+=Y>450?-68:68;
        Box(X-47,Y-40,94,22,Fade(Ink,.86f));
        Type(RangeLabel(FVector::Distance(Here,Waypoint)),X,Y-38,17,Ice,.5f,true);
        Box(X-12,Y-12,24,24,Ink);
        for (float S:{-1.f,1.f}) for (float T:{-1.f,1.f})
        {
            Box(X+S*9-4,Y+T*12-1,8,2,Ice);
            Box(X+S*12-1,Y+T*9-4,2,8,Ice);
        }
        Type(FString::FromInt(Life.Pin+1),X,Y-9,18,Ice,.5f,true);
    }
    // Poser has no targeting reticle while neutral. Identify the pilot
    // only where the player can actually see him, above the road marker.
    const auto* Patrol=Life.Poser.Rig.Get();
    if (Life.Enabled && Patrol && Patrol->HP>0 && Patrol!=Field->Lock.Get() &&
        FVector::Distance(Patrol->Center(),Here)<27000)
    {
        float X,Y;
        if (Mark(Patrol->Center()+FVector(0,0,510),X,Y) && !Field->Blocked(Rig.Center(),Patrol->Center()))
        {
            const FLinearColor Tint=Life.Poser.Hostile?Iris:Ochre;
            const bool Offset=(FMath::Abs(X-800)<80 && FMath::Abs(Y-450)<80) || (HasPin && Life.Pin==9);
            const float Side=Offset?(X>1450?-1.f:1.f):0.f;
            const float TagX=X+Side*80;
            if (Offset) Line(TagX-Side*35,Y-10,X,Y,Fade(Tint,.8f),1.4f);
            Box(TagX-35,Y-32,70,21,Fade(Ink,.8f));
            Type(TEXT("POSER"),TagX,Y-30,16,Tint,.5f,true);
            Box(TagX-35,Y-11,70,2,Tint);
        }
    }
    if (Life.Enabled && Life.War.District>=0)
    {
        for (const auto& Ally:Life.War.Allies)
        {
            const ADrifter* Unit=Ally.Get();
            if (!Unit || Unit->HP<=0 || FVector::Distance(Unit->Center(),Here)>35000) continue;
            float X,Y;
            if (!Mark(Unit->Center(),X,Y)) continue;
            Line(X-9,Y-8,X,Y-15,Ice,2.5f);
            Line(X+9,Y-8,X,Y-15,Ice,2.5f);
            Box(X-20,Y-24,40,3,Ink);
            Box(X-20,Y-24,40*Unit->HP/Unit->MaxHP,3,Ice);
        }
    }
    for (const auto& Cache : Field->SalvageField)
    {
        const double Distance=FVector::Distance(Here,Cache.Where);
        if (Distance>11500 || ((Field->Active==4 || Field->Active==6) && Goal.Equals(Cache.Where,2))) continue;
        float X,Y;
        if (!Mark(Cache.Where+FVector(0,0,130),X,Y) && Distance>5300) continue;
        const FLinearColor Color=Cache.ID>=9 && Cache.ID<14?Ice:Frost;
        Box(X-10,Y-10,20,20,Fade(Ink,.63f));
        Box(X-6,Y-1,12,2,Color);
        Box(X-1,Y-6,2,12,Color);
        if (Distance<6200 && Distance>1450)
            Type(RangeLabel(Distance),X,Y+14,16,Color,.5f,true);
    }
    for (const auto& Entry : Field->Band)
    {
        const ADrifter* Unit=Entry.Get();
        if (!IsValid(Unit) || Unit->HP<=0) continue;
        const bool Locked=Field->Lock.Get()==Unit;
        const double D=FVector::Distance(Unit->Center(),Here);
        if (D>35000 && !Locked) continue;
        float X,Y;
        const bool InView=Mark(Unit->Center(),X,Y);
        if (InView && Field->Pinned==Unit) Type(TEXT("TRACK"),X,Y+45,15,Ice,.5f,true);
        if (!InView && D>16500 && !Locked) continue;
        if (Locked && InView)
        {
            for (int I=0; I<4; ++I)
                Ring(X,Y,28,Iris,21+90*I,69+90*I,2.6f);
            Box(X-30,Y+34,60,5,Fade(Ink,.84f));
            Box(X-29,Y+35,58*Unit->HP/Unit->MaxHP,3,Iris);
            // Keep the status on the outside of the sight, even during a crossing.
            const bool Hunter=Life.Enabled && Unit->Site==14;
            const bool Poser=Unit->Site==FPoser::Site;
            if (Unit->Guard || Unit->Stun>0 || Unit->Ace || Hunter || Poser)
            {
                const float TagX=X+(X<775 || X>1470 ? -75:75);
                Box(TagX-37,Y-10,74,20,Fade(Ink,.64f));
                Type(Unit->Guard?TEXT("SHIELD"):Unit->Stun>0?TEXT("STUN"):Hunter?TEXT("HUNTER"):
                     Poser?TEXT("POSER"):TEXT("COMMAND"),
                     TagX,Y-8,16,Unit->Guard?Ice:Hunter?Ochre:Poser?Iris:Frost,.5f,true);
            }
        }
        else
        {
            Line(X-9,Y-11,X,Y-5,Iris,2.5f);
            Line(X+9,Y-11,X,Y-5,Iris,2.5f);
            if (Unit->Ace) Diamond(X,Y,16,Iris);
        }
    }
}

void AVisor::Overlay()
{
    using namespace Visor;
    const auto& Rig=*Field->Pilot;
    const auto& Log=*Field->Book;
    const float Left=800-W*.5f, Top=450-H*.5f;
    // Linear edge falloff keeps the instruments legible against snow and fire.
    for (int I=0; I<52; ++I)
    {
        const float A=I/52.f;
        Box(Left,900-Top-4*I-4,W,4.1f,Fade(Ink,.75f*(1-A*A)));
        Box(Left,Top+3*I,W,3.1f,Fade(Ink,.69f*(1-A)));
    }
    if (Rig.Cockpit)
    {
        // Cast alloy brow, two laminated panes and the console below them.
        // Layer the peripheral ribs behind the flight symbology so the centre
        // remains unobstructed while the canopy closes around the pilot.
        const FLinearColor Carbon(.002f,.003f,.004f), Edge(.115f,.143f,.157f);
        const FLinearColor Metal(.029f,.04f,.047f), Shade(.009f,.013f,.016f);
        const FLinearColor Lamp=Rig.HP<Rig.MaxHP*.32f?Iris:Ochre;
        Box(Left,Top,W,21-Top,Carbon);
        Box(Left,880,W,20-Top,Carbon);
        Box(Left,21,15-Left,859,Carbon);
        Box(1585,21,15-Left,859,Carbon);
        Box(15,21,1570,859,FLinearColor(.05f,.15f,.18f,.048f));
        for (const bool Right : {false,true})
        {
            const auto X=[Right](float V){return Right?1600-V:V;};
            auto Pad=[&](float A,float B,float Width,float Height,FLinearColor C)
            {
                Box(X(A)-(Right?Width:0),B,Width,Height,C);
            };
            auto Rail=[&](float A,float B,float C,float D,float Size,FLinearColor Tint)
            {
                Line(X(A),B,X(C),D,Tint,Size);
            };
            // A trapezoid with a separate top and bottom finish for each facet.
            auto Panel=[&](float A,float B,float C,float D,float Y0,float Y1,FLinearColor Upper,FLinearColor Lower)
            {
                auto V=[&](float PX,float PY)
                {
                    return FVector2D((X(PX)-Left)*Scale,(PY-Top)*Scale);
                };
                FCanvasTriangleItem Tile(V(A,Y0),V(B,Y0),V(C,Y1),GWhiteTexture);
                Tile.TriangleList[0].V0_Color=Tile.TriangleList[0].V1_Color=Upper;
                Tile.TriangleList[0].V2_Color=Lower;
                Tile.BlendMode=SE_BLEND_Translucent;
                Canvas->DrawItem(Tile);
                Tile.SetPoints(V(C,Y1),V(D,Y1),V(A,Y0));
                Tile.TriangleList[0].V0_Color=Tile.TriangleList[0].V1_Color=Lower;
                Tile.TriangleList[0].V2_Color=Upper;
                Canvas->DrawItem(Tile);
            };
            Panel(0,580,437,0,0,121,Metal,Carbon);
            Panel(0,449,435,0,117,128,Metal,Edge);
            Panel(0,173,29,0,128,350,Shade,Carbon);
            Panel(0,27,148,0,503,716,Carbon,Metal);
            Panel(0,323,391,0,716,750,Edge,Shade);
            Panel(0,391,456,0,750,900,Shade,Carbon);
            Panel(389,443,633,451,751,900,Metal,Carbon);
            Panel(424,503,668,609,850,900,Shade,Metal);
            Panel(0,20,20,0,325,525,Carbon,Metal);
            Rail(170,130,25,351,11,Carbon);
            Rail(178,130,30,353,3,Edge);
            Rail(24,507,147,716,12,Carbon);
            Rail(31,507,154,716,3,Edge);
            Rail(48,259,114,157,9,Metal);
            Rail(34,554,99,663,8,Shade);
            Rail(437,125,564,13,4,Edge);
            Rail(514,18,455,70,5,Shade);
            Pad(13,14,429,5,Carbon);
            Pad(43,28,382,83,Carbon);
            Pad(47,32,374,75,Ink);
            Pad(49,32,364,2,Metal);
            Pad(32,742,337,119,Carbon);
            Pad(39,748,324,107,Ink);
            Pad(42,747,319,2,Metal);
            for (float Y : {46.f,96.f,757.f,842.f})
            {
                Ring(X(21),Y,6,Edge,0,360,2);
                Rail(18,Y+2,24,Y-2,2,Shade);
            }
            for (int I=0; I<10; ++I)
            {
                const float PX=172.f+I*13;
                Rail(PX,722,PX+11,731,7,Carbon);
                Rail(PX,724,PX+10,732,1,Edge);
            }
            for (int I=0; I<7; ++I)
            {
                const float PX=389.f+I*4, PY=763.f+I*10;
                Pad(PX,PY,26,8,Carbon);
                const float Reading=Right?Rig.Heat:Rig.Energy;
                Pad(PX+3,PY+1,20,5,Reading>(6-I)*14 ? (Right?Lamp:Ice) : Metal);
            }
            Panel(397,459,439,388,114,145,Shade,Carbon);
            for (int I=0; I<3; ++I)
            {
                Pad(398+I*13,135,9,5,Carbon);
                Pad(400+I*13,136,5,3,I==0?Lamp:Shade);
                Pad(504+I*23,877,20,16,Shade);
                Pad(506+I*23,878,16,3,I==2?Lamp:Edge);
            }
            Pad(541,16,101,3,Edge);
            Pad(645,16,15,3,Lamp);
        }
    }
    if (Rig.Hit>0)
    {
        const float A=FMath::Min(Rig.Hit*1.3f,.34f);
        for (int I=0; I<26; ++I)
        {
            const FLinearColor Red=Fade(Iris,A*(1-I/26.f));
            Box(Left+I*6,Top,6,H,Red);
            Box(1600-Left-I*6-6,Top,6,H,Red);
        }
    }
    Radar();
    const bool Active=Field->Jobs.IsValidIndex(Field->Active);
    Box(57,46,4,54,Ochre);
    if (Active)
    {
        const FJob& Job=Field->Jobs[Field->Active];
        const FString Title=(Job.Area+TEXT("   /   ")+Job.Name).ToUpper();
        Type(Title,76,41,Fit(*this,*MonoFont,Scale,Title,19,Rig.Cockpit?332:432,true),Ochre,0,true);
    }
    else if (!Field->Wave && Field->WorldLife.Enabled && Field->WorldLife.Visible(Field->WorldLife.Pin))
    {
        const FString Tracking=TEXT("TRACKING   /   ")+Field->WorldLife.Name(Field->WorldLife.Pin).ToUpper();
        Type(Tracking,76,41,Fit(*this,*MonoFont,Scale,Tracking,19,Rig.Cockpit?332:432,true),Ice,0,true);
    }
    else Type(Field->Wave ? FString::Printf(TEXT("LAST LIFT   /   WAVE %d OF 2"),Field->Wave) :
        FString(TEXT("KESTREL   /   DISPATCH")),76,41,19,Ochre,0,true);
    const FString Order=Field->Objective();
    Type(Order,76,72,Fit(*this,*MonoFont,Scale,Order,23,Rig.Cockpit?332:445),Frost);
    if (Field->Active==2) Box(76,106,252*Field->Progress/25.f,3,Ochre);
    if (Field->Active==9)
    {
        Box(76,106,252,3,Fade(Ink,.7f));
        Box(76,106,252*Field->Progress,3,Ochre);
        for (int I=0;I<Field->Haulers.Num();++I)
        {
            const auto& HFin=*Field->Haulers[I];
            const float X=76+I*87;
            Box(X,119,78,5,Fade(Ink,.68f));
            Box(X,119,78*HFin.HP/HFin.MaxHP,5,HFin.HP<60?Iris:Ice);
        }
    }
    Type(FString::Printf(TEXT("%02d PARTS    %05d CR"),Log.Parts,Log.Credits),1543,43,21,Frost,1,true);
    if (Field->WorldLife.Enabled) WorldOverlay();
    else Type(TEXT("TAB   DISPATCH"),1543,76,17,Ochre,1,true);

    // Fine interrupted range ring, with separate hit and shield feedback.
    const FLinearColor Reticle=Rig.Guard?Ice:Frost;
    for (float S : {-1.f,1.f})
    {
        const float ArcStart=S<0?148:-32;
        if (!Field->Lock)
        {
            Ring(800,450,37,Fade(Ink,.56f),ArcStart,ArcStart+64,4);
            Ring(800,450,37,Fade(Reticle,.93f),ArcStart,ArcStart+64,1.7f);
            Line(800+S*22,450,800+S*42,450,Reticle,1.7f);
            Line(800,450+S*20,800,450+S*26,Reticle,1.6f);
        }
        if (Rig.Guard) Ring(800,450,48,Ice,ArcStart-15,ArcStart+79,3);
        if (Field->FocusHit>0)
            for (float F : {-1.f,1.f})
                Line(800+S*9,450+F*9,800+S*16,450+F*16,Ochre,3);
    }
    Box(797,447,6,6,Fade(Ink,.58f));
    Box(798.5f,448.5f,3,3,Reticle);
    if (Rig.Cockpit)
    {
        for (float S : {-1.f,1.f})
        {
            for (int J=-5; J<=5; ++J)
                Line(800+S*265,450+J*16,800+S*(J%5==0?241:253),450+J*16,Fade(Frost,.61f));
            Line(800+S*265,362,800+S*265,538,Fade(Frost,.62f));
        }
        Type(FString::Printf(TEXT("%03.0f KM/H"),Rig.Drift.Size2D()*.036),548,548,17,Frost,.5f,true);
        Type(FString::Printf(TEXT("%03.0f M"),(Rig.GetActorLocation().Z-455)*.01),1052,548,17,Frost,.5f,true);
    }
    if (Field->Near>=0)
    {
        Box(708,607,184,39,Fade(Ink,.92f));
        Box(714,613,27,27,Ochre);
        Type(TEXT("E"),727,616,19,Ink,.5f,true);
        Type(TEXT("SALVAGE"),812,616,20,Frost,.5f,true);
    }
    if (Field->Toast>0)
    {
        const float FadeOut=FMath::Min(1.f,Field->Toast*3);
        const float Extent=FMath::Max(114.f,Field->Message.Len()*5.65f+19.f);
        Box(800-Extent,690,Extent*2,37,Fade(Ink,.69f*FadeOut));
        Type(Field->Message,800,698,20,Fade(Field->GoodToast?Frost:Iris,FadeOut),.5f,true);
    }

    const FLinearColor Hull=Rig.HP/Rig.MaxHP<.31f?Iris:Frost;
    Type(FString::Printf(TEXT("%03d"),FMath::CeilToInt(Rig.HP)),56,746,47,Hull,0,true);
    Type(TEXT("ARMOR"),153,767,17,Mist,0,true);
    Type(FString::Printf(TEXT("MK.%d"),Log.Tier+1),350,767,17,Mist,1,true);
    for (int I=0; I<12; ++I)
    {
        Box(58+24.5f*I,795,22.4f,8,Fade(Frost,.21f));
        Box(58+24.5f*I,795,22.4f*FMath::Clamp(12*Rig.HP/Rig.MaxHP-I,0.f,1.f),8,Hull);
    }
    const FLinearColor Energy=Rig.Energy<15?Ochre:Ice;
    Box(58,812,292,4,Fade(Frost,.23f));
    Box(58,812,2.92f*Rig.Energy,4,Energy);
    Type(Rig.Guard?TEXT("SHIELD"):TEXT("ENERGY"),58,828,18,Energy,0,true);
    Type(FString::Printf(TEXT("%03d"),FMath::RoundToInt(Rig.Energy)),350,828,18,Energy,1,true);

    const FLinearColor Heat=Rig.Jammed?Iris:(Rig.Heat>72?Ochre:Frost);
    if (Rig.Capacitor>0) Ring(800,450,58,Ice,-90,-90+360*Rig.Capacitor,3.8f);
    Type(Rig.Jammed?TEXT("OVERHEAT"):Rig.Fit==3?(Rig.Discharge>0?TEXT("CYCLING"):TEXT("ION LANCE")):
         Rig.Fit==2?TEXT("HEAVY GUN"):TEXT("AUTOCANNON"),1250,755,24,Heat,0,true);
    Type(FString::Printf(TEXT("%02d%%"),FMath::RoundToInt(Rig.Heat)),1542,755,24,Heat,1,true);
    Box(1250,787,292,5,Fade(Frost,.25f));
    Box(1250,787,2.92f*Rig.Heat,5,Heat);
    auto Weapon=[&](float X,const TCHAR* Label,float Timer,float Full)
    {
        Type(Label,X,810,18,Timer>0?Mist:Frost,0,true);
        Box(X,837,133,4,Fade(Frost,.22f));
        Box(X,837,133*FMath::Clamp(1-Timer/Full,0.f,1.f),4,Timer>0?Mist:Ochre);
    };
    Weapon(1250,TEXT("Q  MISSILES"),Rig.Launch,5);
    Weapon(1409,TEXT("F  EMP PUNCH"),Rig.Pile,3);
    Type(TEXT("CTRL   DODGE"),58,715,17,Rig.EvadeCool>0?Mist:Ice,0,true);
    Type(TEXT("X   KNEE"),350,715,17,Rig.KneeLock>0?Mist:Ice,1,true);
    if (Rig.Chain>0 && Rig.Pile<=0)
    {
        Type(TEXT("F    FOLLOW THROUGH"),800,552,18,Ochre,.5f,true);
        Box(709,580,182*Rig.Chain/1.38f,3,Ochre);
    }

    if (Log.Captions && !Field->Subtitle.IsEmpty()) return;
    if (Field->Elapsed<22 || (Field->Elapsed<45 && !Rig.Aggro))
    {
        Box(493,782,614,72,Fade(Ink,.48f));
        Type(TEXT("WASD  MOVE     SHIFT  BOOST     SPACE  LIFT     C  COCKPIT"),800,793,17,Frost,.5f,true);
        Type(TEXT("LMB  FIRE     RMB  SHIELD     R  PATCH     G  REFIT     H  VISOR"),800,825,16,Fade(Frost,.92f),.5f,true);
    }
    else if (Rig.HP<Rig.MaxHP-20 && Log.Parts>0)
        Type(TEXT("R   PATCH ARMOR     /     1 PART"),800,818,18,Ochre,.5f,true);
}
