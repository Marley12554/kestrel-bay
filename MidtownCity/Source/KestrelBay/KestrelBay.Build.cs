using UnrealBuildTool;
public class KestrelBay : ModuleRules {
    public KestrelBay(ReadOnlyTargetRules Target) : base(Target) {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new [] {"Core","CoreUObject","Engine","InputCore","PhysicsCore","RHI","RenderCore","MeshDescription","StaticMeshDescription","ProceduralMeshComponent"});
    }
}
