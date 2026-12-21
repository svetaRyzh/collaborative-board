using UnrealBuildTool;
using System.Collections.Generic;

public class BoardPredictionEditorTarget : TargetRules
{
    public BoardPredictionEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("BoardPrediction");
    }
}
