using UnrealBuildTool;
using System.Collections.Generic;

public class BoardPredictionTarget : TargetRules
{
    public BoardPredictionTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("BoardPrediction");
    }
}
