using UnrealBuildTool;
public class KestrelBayTarget : TargetRules {
    public KestrelBayTarget(TargetInfo Target) : base(Target) {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        ExtraModuleNames.Add("KestrelBay");
    }
}
