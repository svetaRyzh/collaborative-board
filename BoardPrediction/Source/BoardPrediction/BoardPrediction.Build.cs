using UnrealBuildTool;

public class BoardPrediction : ModuleRules
{
    public BoardPrediction(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "OnlineBase", "OnlineSubsystem", "OnlineSubsystemUtils" });
    }
}
