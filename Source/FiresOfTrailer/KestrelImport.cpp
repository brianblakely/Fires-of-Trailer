#include "KestrelImport.h"
#if WITH_EDITOR
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"
#include "StaticMeshCompiler.h"

// The Blender exporter writes indexed triangles in joint space with one normal per vertex.
static bool ImportJoint(const FString& Folder, const FString& Name)
{
    TArray<FString> Lines;
    if (!FFileHelper::LoadFileToStringArray(Lines, *(Folder / Name + TEXT(".obj")))) return false;
    const FString Path = TEXT("/Game/Kestrel/") + Name;
    UPackage* Package = CreatePackage(*Path);
    Package->FullyLoad();
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public|RF_Standalone);
    auto& Settings = Mesh->AddSourceModel().BuildSettings;
    Settings.bRecomputeNormals = false;
    Settings.bRecomputeTangents = false;
    Settings.bGenerateLightmapUVs = false;

    FMeshDescription Desc;
    FStaticMeshAttributes Attr(Desc);
    Attr.Register();
    Attr.GetVertexInstanceUVs().SetNumChannels(1);
    TArray<FVector3f> Points, Normals;
    TMap<FName, FPolygonGroupID> Groups;
    FPolygonGroupID Section;
    auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Foundry/M_Rime.M_Rime"));
    for (const FString& Line : Lines)
    {
        TArray<FString> Tokens;
        Line.ParseIntoArrayWS(Tokens);
        if (Tokens.Num() == 2 && Tokens[0] == TEXT("usemtl"))
        {
            const FName Slot(*Tokens[1]);
            if (!Groups.Contains(Slot))
            {
                Groups.Add(Slot, Desc.CreatePolygonGroup());
                Attr.GetPolygonGroupMaterialSlotNames()[Groups[Slot]] = Slot;
                Mesh->GetStaticMaterials().Emplace(Base, Slot, Slot);
            }
            Section = Groups[Slot];
        }
        else if (Tokens.Num() == 4 && Tokens[0] == TEXT("f"))
        {
            FVertexInstanceID Face[3];
            for (int32 Corner=0; Corner<3; ++Corner)
            {
                const int32 Index = FCString::Atoi(*Tokens[3-Corner]) - 1;
                if (!Points.IsValidIndex(Index) || !Normals.IsValidIndex(Index)) return false;
                const auto Vertex = Desc.CreateVertex();
                const auto Instance = Desc.CreateVertexInstance(Vertex);
                Face[Corner] = Instance;
                const FVector3f N = Normals[Index].GetSafeNormal();
                FVector3f U,V;
                N.FindBestAxisVectors(U,V);
                Attr.GetVertexPositions()[Vertex] = Points[Index];
                Attr.GetVertexInstanceNormals()[Instance] = N;
                Attr.GetVertexInstanceTangents()[Instance] = U;
                Attr.GetVertexInstanceBinormalSigns()[Instance] = 1.f;
                Attr.GetVertexInstanceUVs().Set(Instance,0,FVector2f(U|Points[Index],V|Points[Index])*.01f);
            }
            Desc.CreateTriangle(Section, Face);
        }
        else if (Tokens.Num() == 4 && (Tokens[0] == TEXT("v") || Tokens[0] == TEXT("vn")))
        {
            (Tokens[0]==TEXT("v") ? Points : Normals).Emplace(
                FCString::Atof(*Tokens[1]),FCString::Atof(*Tokens[2]),FCString::Atof(*Tokens[3]));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Kestrel | %s: %d faces, %d materials"),*Name,Desc.Triangles().Num(),Groups.Num());
    if (!Desc.Triangles().Num()) return false;
    Mesh->CreateMeshDescription(0,MoveTemp(Desc));
    Mesh->CommitMeshDescription(0);
    Mesh->Build(true);
    FStaticMeshCompilingManager::Get().FinishAllCompilation();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Standalone|RF_Public;
    return UPackage::SavePackage(Package,Mesh,*FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension()),Args);
}
#endif

int32 UKestrelImportCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
    const FString Folder = FPaths::ProjectDir() / TEXT("assets/artcraft/Mech");
    TArray<FString> Lines;
    if (!FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("parts.txt")))) return 1;
    for (const FString& Part : Lines)
    {
        FString Name, Joint;
        if (!Part.Split(TEXT(" "),&Name,&Joint) || !ImportJoint(Folder,Name)) return 1;
    }
    return FFileHelper::SaveStringArrayToFile(Lines,*(FPaths::ProjectContentDir()/TEXT("Kestrel/parts.txt"))) ? 0 : 1;
#else
    return 1;
#endif
}
