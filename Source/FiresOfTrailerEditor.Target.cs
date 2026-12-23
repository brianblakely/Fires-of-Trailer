using UnrealBuildTool;

public class FiresOfTrailerEditorTarget : TargetRules
{
    public FiresOfTrailerEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("FiresOfTrailer");
    }
}
