using UnrealBuildTool;
using System.Collections.Generic;

public class BoardPredictionServerTarget : TargetRules
{
    public BoardPredictionServerTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Server;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("BoardPrediction");
    }
}
