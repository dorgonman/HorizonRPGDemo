using UnrealBuildTool;

public class HorizonDlcSnapshotFixture : ModuleRules
{
    public HorizonDlcSnapshotFixture(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "HorizonGameItem" });
    }
}
