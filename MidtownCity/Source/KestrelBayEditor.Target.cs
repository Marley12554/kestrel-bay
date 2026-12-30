using UnrealBuildTool;
public class KestrelBayEditorTarget : TargetRules {
    public KestrelBayEditorTarget(TargetInfo Target) : base(Target) {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        ExtraModuleNames.Add("KestrelBay");
    }
}
