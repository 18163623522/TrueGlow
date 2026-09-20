// Copyright pengxiwei. All Rights Reserved.

using UnrealBuildTool;

public class TrueGlowShaders : ModuleRules
{
	public TrueGlowShaders(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"RHI",
			"RenderCore",
			"Projects",
		});

		// UE5.7/5.8: ScreenPass.h 与 PostProcess/PostProcessMaterialInputs.h 均在 Renderer/Public。
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Renderer",
		});
	}
}
