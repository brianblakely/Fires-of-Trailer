using UnrealBuildTool;

public class FiresOfTrailer : ModuleRules
{
    public FiresOfTrailer(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "AudioMixer", "RenderCore", "ProceduralMeshComponent" });
        if (target.bBuildEditor)
            PrivateDependencyModuleNames.AddRange(new[] { "MeshDescription", "StaticMeshDescription", "UnrealEd" });
    }
}
