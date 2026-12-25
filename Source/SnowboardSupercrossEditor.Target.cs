using UnrealBuildTool;

public class SnowboardSupercrossEditorTarget : TargetRules
{
	public SnowboardSupercrossEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("SnowboardSupercross");
	}
}
