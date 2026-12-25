using UnrealBuildTool;

public class SnowboardSupercross : ModuleRules
{
	public SnowboardSupercross(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ApplicationCore", "ProceduralMeshComponent",
			"RenderCore", "Slate", "SlateCore" });
	}
}
