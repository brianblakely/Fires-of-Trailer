#include "Reel.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UnrealClient.h"

void FReel::Frame(UWorld* World, int32 Index)
{
    check(IsInGameThread());
    TWeakObjectPtr<UGameViewportClient> Target = World ? World->GetGameViewport() : nullptr;
    if (!Target.IsValid() || !Target->Viewport) return;

    // The render hook runs after Canvas.Flush_GameThread and before presentation,
    // including offscreen rendering. Ignore other viewports and consume it once.
    static FDelegateHandle Pending;
    static FIntPoint Resolution = FIntPoint::ZeroValue;
    auto& Rendered = UGameViewportClient::OnViewportRendered();
    if (Pending.IsValid())
    {
        Rendered.Remove(Pending);
        UE_LOG(LogTemp,Warning,TEXT("Reel missed the draw before frame %d"),Index);
    }
    Pending = Rendered.AddLambda([Target, Index](FViewport* Viewport)
    {
        if (Target.IsValid() && Viewport->GetClient() != Target.Get()) return;
        ON_SCOPE_EXIT
        {
            UGameViewportClient::OnViewportRendered().Remove(Pending);
            Pending.Reset();
        };
        if (!Target.IsValid()) return;
        const FIntPoint Size = Viewport->GetRenderTargetTextureSizeXY();
        const bool First = Index == 0 || Resolution == FIntPoint::ZeroValue;
        if (First)
        {
            Resolution = Size;
            UE_LOG(LogTemp,Display,TEXT("Reel recording %d x %d BGRA"),Size.X,Size.Y);
        }
        TArray<FColor> Pixels;
        if (Size != Resolution || !GetViewportScreenShot(Viewport,Pixels) ||
            Pixels.IsEmpty() || Pixels.Num() != Size.X * Size.Y)
        {
            UE_LOG(LogTemp,Error,TEXT("Reel failed to read frame %d at %dx%d"),Index,Size.X,Size.Y);
            return;
        }
        for (FColor& Pixel : Pixels) Pixel.A = 255;
        const TArrayView64<const uint8> Bytes(reinterpret_cast<const uint8*>(Pixels.GetData()),
                                              int64(Pixels.Num()) * sizeof(FColor));
        // SaveArrayToFile flushes and closes on each call. A normal exit or an
        // interrupted capture leaves all previously completed frames readable.
        const FString Output = FPaths::ProjectSavedDir() / TEXT("Reel.bgra");
        if (!FFileHelper::SaveArrayToFile(Bytes,*Output,&IFileManager::Get(),First ? 0u : uint32(FILEWRITE_Append)))
            UE_LOG(LogTemp,Error,TEXT("Reel could not write frame %d to %s"),Index,*Output);
    });
}
