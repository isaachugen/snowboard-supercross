using UnrealBuildTool;

public class SnowboardSupercrossTarget : TargetRules
{
	public SnowboardSupercrossTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("SnowboardSupercross");
	}
}
