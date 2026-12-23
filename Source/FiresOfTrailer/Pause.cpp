#include "Pause.h"
#include "Ashfall.h"
#include "Barrage.h"
#include "Convoy.h"
#include "Ruins.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

namespace PauseScreen
{
constexpr float Left=101, Right=643, Top=213, RowHeight=54;
constexpr float TrackStart=393, TrackWidth=135;
constexpr int MinSpeed=2, MaxSpeed=25;

// Drawing and hit testing share the same centered safe region as the visor.
static float RowTop(int Index,bool AtTitle,bool Confirm)
{
    if (Confirm) return 409.f+Index*70;
    const int Slot=Index-((AtTitle && Index==FPauseMenu::Quit)?1:0);
    return Top+Slot*59.f+(Slot>=FPauseMenu::Title?16.f:0.f);
}

static bool Pointer(APlayerController& PC,FVector2D& Point)
{
    int X=0,Y=0;
    PC.GetViewportSize(X,Y);
    if (X<1 || Y<1 || !PC.GetMousePosition(Point.X,Point.Y)) return false;
    const double Scale=FMath::Min(X/1600.,Y/900.);
    Point=(Point-FVector2D(.5*X,.5*Y))/Scale+FVector2D(800,450);
    return true;
}
}

void AVisor::PauseView()
{
    using namespace PauseScreen;
    const auto& Menu=Field->PauseUI;
    const auto& Log=*Field->Book;
    const auto& Walker=*Field->Pilot;
    const bool AtTitle=Field->State==EPhase::Title;
    const bool Confirm=Menu.Pending>=0;
    const bool Exit=Menu.Pending==FPauseMenu::Quit;
    const FLinearColor Black(.005f,.011f,.018f), White(.87f,.92f,.92f);
    const FLinearColor Steel(.42f,.52f,.58f), Amber(1.f,.53f,.105f);
    const FLinearColor Rule(.61f,.72f,.76f,.31f);
    const FLinearColor Focus=Exit?FLinearColor(.98f,.199f,.09f):Amber;
    const float Fade=FMath::SmoothStep(0.f,.18f,Menu.Age);
    const float MarginX=800-W*.5f, MarginY=450-H*.5f;

    // Preserve the scene to the right of the console. The fade is in virtual
    // pixels so wide screens reveal more world without stretching the type.
    Box(MarginX,MarginY,W,H,{.003f,.009f,.016f,.22f+Fade*.08f});
    Box(MarginX,MarginY,686-MarginX,H,{.004f,.01f,.017f,.88f});
    for (int I=0; I<64; ++I)
    {
        const float V=1-FMath::SmoothStep(0.f,64.f,float(I));
        Box(686+I*7,MarginY,7.05f,H,{.004f,.01f,.017f,.88f*V});
    }
    Box(Left,75,6,21,Amber);
    Box(Left+10,75,6,21,Amber);
    Type(TEXT("A S H F A L L"),Left+36,75,19,White,0,true);
    Type(FString::Printf(TEXT("TOUR   %02d"),Log.Cycle),Right,75,19,Steel,1,true);
    Line(Left,113,Right,113,Rule);
    Type(AtTitle?TEXT("Options"):TEXT("Paused"),Left-3,129,64,White);
    for (int I=0; I<5; ++I)
    {
        const float X=Right-7-I*12;
        Line(X-8,184,X,166,I<2?Amber:Rule,4);
    }

    auto Choice=[&](int I,int Number,const TCHAR* Label)
    {
        const float Y=RowTop(I,AtTitle,Confirm);
        const bool Active=Menu.Row==I;
        if (Active)
        {
            Box(Left,Y,Right-Left,RowHeight,Focus);
            Box(Left-12,Y,5,RowHeight,Focus);
        }
        else
        {
            Line(Left,Y+RowHeight,Right,Y+RowHeight,Rule);
        }
        Type(FString::Printf(TEXT("%02d"),Number),Left+19,Y+20,17,Active?Black:Steel,0,true);
        Type(Label,Left+69,Y+14,28,Active?Black:White);
        if (Confirm || I==FPauseMenu::Resume || I>=FPauseMenu::Title)
        {
            const float X=Right-26+(Active?4*Fade:0);
            Line(X-8,Y+21,X,Y+29,Active?Black:Steel,2);
            Line(X,Y+29,X-8,Y+37,Active?Black:Steel,2);
        }
    };
    FString Help;
    if (Confirm)
    {
        Type(Exit?TEXT("Quit to desktop?"):TEXT("Return to title?"),Left,248,37,White);
        if (AtTitle)
            Type(TEXT("This will close the game."),Left,310,23,Steel);
        else
        {
            Type(TEXT("You will redeploy from the depot."),Left,310,23,Steel);
            Type(TEXT("Completed jobs and upgrades carry over."),Left,342,23,Steel);
        }
        Choice(0,1,TEXT("Cancel"));
        Choice(1,2,Exit?TEXT("Quit game"):TEXT("Return to title"));
    }
    else
    {
        Choice(FPauseMenu::Resume,1,AtTitle?TEXT("Back"):TEXT("Resume"));
        Choice(FPauseMenu::Sensitivity,2,TEXT("Look sensitivity"));
        Choice(FPauseMenu::Invert,3,TEXT("Invert vertical look"));
        Choice(FPauseMenu::Visor,4,TEXT("Visor display"));
        Choice(FPauseMenu::Voice,5,TEXT("Dialogue volume"));
        Choice(FPauseMenu::Subtitles,6,TEXT("Subtitles"));
        if (!AtTitle) Choice(FPauseMenu::Title,7,TEXT("Return to title"));
        Choice(FPauseMenu::Quit,AtTitle?7:8,TEXT("Quit game"));
        for (int I : {int(FPauseMenu::Sensitivity),int(FPauseMenu::Voice)})
        {
            const float Y=RowTop(I,AtTitle,false)+RowHeight*.5f;
            const bool Voice=I==FPauseMenu::Voice;
            const float Value=Voice?Log.VoiceLevel:Log.Sensitivity;
            const float U=FMath::Clamp(Voice?Value:(10*Value-MinSpeed)/(MaxSpeed-MinSpeed),0.f,1.f);
            const bool Adjust=Menu.Row==I;
            const auto Color=Adjust?Black:Amber;
            Box(TrackStart,Y-1,TrackWidth,2,Adjust?FLinearColor(0,0,0,.28f):Rule);
            Box(TrackStart,Y-2,U*TrackWidth,4,Color);
            Box(TrackStart+U*TrackWidth-2,Y-8,5,16,Color);
            Type(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(Value*100)),Right-21,Y-12,22,Color,1,true);
        }
        for (int I : {int(FPauseMenu::Invert),int(FPauseMenu::Visor),int(FPauseMenu::Subtitles)})
        {
            const float Center=RowTop(I,AtTitle,false)+RowHeight*.5f;
            const bool Enabled=I==FPauseMenu::Invert ? Log.InvertY :
                               I==FPauseMenu::Subtitles ? Log.Captions : !Field->Clean;
            const FLinearColor Tint=I==Menu.Row?Black:(Enabled?Amber:Steel);
            Type(Enabled?TEXT("ON"):TEXT("OFF"),Right-83,Center-11,21,Tint,1,true);
            Box(Right-65,Center-2,44,4,Tint);
            Box(Right-(Enabled?34:65),Center-8,13,16,Tint);
        }
        switch (Menu.Row)
        {
            case FPauseMenu::Resume:
                Help=AtTitle ? TEXT("Close options.") : TEXT("Continue from this moment.");
                break;
            case FPauseMenu::Voice:
            case FPauseMenu::Sensitivity:
                Help=Menu.Pad ? TEXT("Left / Right to adjust. A resets to 100%.") :
                    TEXT("Drag or use Left / Right. Enter resets to 100%.");
                break;
            case FPauseMenu::Invert: Help=TEXT("Reverse vertical mouse and stick movement."); break;
            case FPauseMenu::Visor: Help=TEXT("Show targeting, armor and navigation in flight."); break;
            case FPauseMenu::Subtitles: Help=TEXT("Show narration, radio calls and briefings."); break;
            case FPauseMenu::Title: Help=TEXT("End this sortie and return to the title screen."); break;
            case FPauseMenu::Quit: Help=TEXT("Close the game and return to the desktop."); break;
        }
        Type(Help,Left,716,21,Steel);
    }
    Line(Left,764,Right,764,Rule);
    Type(Menu.Pad?TEXT("D-PAD   MOVE"):TEXT("W S   MOVE"),Left,789,18,White,0,true);
    Type(Menu.Pad?TEXT("A   SELECT"):TEXT("ENTER   SELECT"),Left+258,789,18,White,.5f,true);
    Type(Menu.Pad?TEXT("B   BACK"):TEXT("ESC   BACK"),Right,789,18,White,1,true);

    if (AtTitle || Field->State==EPhase::Memory || Confirm) return;
    // Live rig placard. Keep this low so the silhouette stays visible.
    const float X=1073;
    Box(X,652,424,151,{.007f,.015f,.024f,.8f});
    Box(X,652,424,2,Rule);
    Box(X,652,55+Fade*62,2,Amber);
    Type(TEXT("KESTREL  07"),X+22,674,17,Steel,0,true);
    Type(FString::Printf(TEXT("MK.%d"),Log.Tier+1),X+402,674,17,Amber,1,true);
    const bool OnJob=Field->Jobs.IsValidIndex(Field->Active);
    Type(Field->Wave ? FString(TEXT("Last lift")) :
         OnJob?Field->Jobs[Field->Active].Name:FString(TEXT("Free roam")),X+21,702,33,White);
    Type(FString::Printf(TEXT("ARMOR %03d / %03d"),FMath::CeilToInt(FMath::Max(0.f,Walker.HP)),
                         FMath::CeilToInt(Walker.MaxHP)),X+22,759,17,Steel,0,true);
    Type(FString::Printf(TEXT("%d CR"),Log.Credits),X+402,759,17,White,1,true);
}

namespace PauseScreen
{
// Leave input, camera and canvas running while the mission clock, autonomous
// machinery, convoy and effect simulation are suspended.
static void SuspendField(AAshfallMode& Field,bool Pause)
{
    if (Field.Ruins) Field.Ruins->SetActorTickEnabled(!Pause);
    if (Field.Convoy) Field.Convoy->SetActorTickEnabled(!Pause);
    if (Field.FX) Field.FX->SetActorTickEnabled(!Pause);
    if (Field.Verify) return;
    auto& PC=*Field.PC;
    PC.bShowMouseCursor=Pause;
    if (Pause)
    {
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC.SetInputMode(Mode);
    }
    else
    {
        PC.SetInputMode(FInputModeGameOnly());
        PC.FlushPressedKeys();
    }
}
}

bool FPauseMenu::Update(AAshfallMode& Field,float Delta)
{
    using namespace PauseScreen;
    if (Field.Automated || !Field.PC || !Field.Book) return false;
    auto& PC=*Field.PC;
    auto Tap=[&PC](FKey Key) { return PC.WasInputKeyJustPressed(Key); };
    auto Held=[&PC](FKey Key) { return PC.IsInputKeyDown(Key); };
    const bool Special=Tap(EKeys::Gamepad_Special_Left);
    const bool Toggle=Tap(EKeys::P) || Tap(EKeys::Escape) || Special;
    if (!Open())
    {
        if (!Toggle) return false;
        Row=Resume;
        Pending=-1;
        Pad=Special;
        Age=0;
        Repeat=0;
        HeldDirection=0;
        CenterStick=true;
        Dirty=Drag=false;
        SuspendField(Field,true);
        Pointer(PC,PreviousMouse);
        return true;
    }

    Age+=Delta;
    const bool AtTitle=Field.State==EPhase::Title;
    const bool Confirm=Pending>=0;
    const auto Close=[&]()
    {
        if (Dirty || Pending>=0) Field.Save();
        Row=Pending=-1;
        SuspendField(Field,false);
    };
    const auto Back=[&]()
    {
        if (Confirm)
        {
            Row=Pending;
            Pending=-1;
            HeldDirection=0;
            CenterStick=true;
        }
        else Close();
    };
    if (Toggle || Tap(EKeys::BackSpace) || Tap(EKeys::Gamepad_FaceButton_Right) || Tap(EKeys::RightMouseButton))
    {
        Back();
        return true;
    }

    const float SX=PC.GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
    const float SY=PC.GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
    if (FMath::Max(FMath::Abs(SX),FMath::Abs(SY))<.32f) CenterStick=false;
    auto Press=[&](FKey K) { return Tap(K)||Held(K); };
    int Vertical=int(Press(EKeys::Down)||Press(EKeys::S))-int(Press(EKeys::Up)||Press(EKeys::W));
    int Horizontal=int(Press(EKeys::Right)||Press(EKeys::D))-int(Press(EKeys::Left)||Press(EKeys::A));
    const bool KeyConfirm=Tap(EKeys::Enter)||Tap(EKeys::SpaceBar);
    const bool PadConfirm=Tap(EKeys::Gamepad_FaceButton_Bottom);
    if (Vertical || Horizontal || KeyConfirm) Pad=false;
    else
    {
        Horizontal=int(Press(EKeys::Gamepad_DPad_Right))-int(Press(EKeys::Gamepad_DPad_Left));
        Vertical=int(Press(EKeys::Gamepad_DPad_Down))-int(Press(EKeys::Gamepad_DPad_Up));
        if (!CenterStick && !Horizontal && !Vertical)
        {
            if (FMath::Abs(SY)>.57f && FMath::Abs(SY)>=FMath::Abs(SX)) Vertical=SY<0?1:-1;
            else if (FMath::Abs(SX)>.57f) Horizontal=SX>0?1:-1;
        }
        if (Vertical || Horizontal || PadConfirm) Pad=true;
    }
    const int Direction=Vertical!=0?Vertical:Horizontal*2;
    const bool First=Direction!=HeldDirection;
    HeldDirection=Direction;
    Repeat-=Delta;
    const bool Advance=Direction!=0 && (First || Repeat<=0);
    if (Advance) Repeat=First?.38f:.105f;
    int Step=Advance?Vertical:0;
    int Adjust=(Advance && !Vertical)?Horizontal:0;
    if (Tap(EKeys::MouseScrollDown) || Tap(EKeys::MouseScrollUp))
    {
        Step=Tap(EKeys::MouseScrollDown)?1:-1;
        Pad=false;
    }
    const int Rows=Confirm?2:int(Count);
    if (Confirm && Adjust) Step=Adjust;
    if (Step)
    {
        do { Row=(Row+Rows+Step)%Rows; }
        while (!Confirm && AtTitle && Row==Title);
    }

    auto Speed=[&](int Tenths)
    {
        Field.Book->Sensitivity=FMath::Clamp(Tenths,MinSpeed,MaxSpeed)*.1f;
        Dirty=true;
    };
    auto Dialogue=[&](int Steps)
    {
        Field.Book->VoiceLevel=FMath::Clamp(Steps,0,20)*.05f;
        Dirty=true;
    };
    bool Activate=KeyConfirm || PadConfirm;
    FVector2D Cursor;
    const bool Click=Tap(EKeys::LeftMouseButton);
    if (!Held(EKeys::LeftMouseButton) && !Click) Drag=false;
    if (!Field.Verify && Pointer(PC,Cursor))
    {
        const bool Moved=FVector2D::DistSquared(Cursor,PreviousMouse)>1.;
        PreviousMouse=Cursor;
        if ((Moved || Click) && !Drag && !Direction && !Step && !Activate && Age>.06f)
        {
            Pad=false;
            for (int I=0; I<Rows; ++I)
            {
                if (AtTitle && !Confirm && I==Title) continue;
                const float Y=RowTop(I,AtTitle,Confirm);
                if (Cursor.X<Left || Cursor.X>Right || Cursor.Y<Y || Cursor.Y>Y+RowHeight) continue;
                Row=I;
                Activate=Click;
                Drag=Click && !Confirm && (Row==Sensitivity || Row==Voice) &&
                    Cursor.X>=TrackStart-7 && Cursor.X<=TrackStart+TrackWidth+7;
                break;
            }
        }
        if (Drag)
        {
            const double U=FMath::Clamp((Cursor.X-TrackStart)/TrackWidth,0.,1.);
            if (Row==Voice) Dialogue(FMath::RoundToInt(U*20));
            else Speed(FMath::RoundToInt(MinSpeed+U*(MaxSpeed-MinSpeed)));
            return true;
        }
    }
    if (Confirm)
    {
        if (!Activate) return true;
        if (Row==0) Back();
        else
        {
            const bool Exit=Pending==Quit;
            Close();
            if (!Field.Verify)
            {
                if (Exit) UKismetSystemLibrary::QuitGame(&Field,&PC,EQuitPreference::Quit,false);
                else UGameplayStatics::OpenLevel(&Field,FName(TEXT("/Game/Ashfall")));
            }
        }
        return true;
    }

    if (Row==Sensitivity && (Adjust || Activate))
    {
        Speed(Activate?10:FMath::RoundToInt(Field.Book->Sensitivity*10)+Adjust);
    }
    else if (Row==Voice && (Adjust || Activate))
    {
        Dialogue(Activate?20:FMath::RoundToInt(Field.Book->VoiceLevel*20)+Adjust);
    }
    else if ((Row==Invert || Row==Visor || Row==Subtitles) && (Activate || (Adjust && First)))
    {
        if (Row==Invert)
        {
            Field.Book->InvertY=!Field.Book->InvertY;
            Dirty=true;
        }
        else if (Row==Subtitles)
        {
            Field.Book->Captions=!Field.Book->Captions;
            Dirty=true;
        }
        else Field.Clean=!Field.Clean;
    }
    else if (Activate)
    {
        if (Row==Resume) Close();
        else if (Row==Title || Row==Quit)
        {
            Pending=Row;
            Row=0;
            CenterStick=true;
            HeldDirection=0;
        }
    }
    return true;
}
