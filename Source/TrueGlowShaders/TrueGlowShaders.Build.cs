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

		// UE5.7: ScreenPass.h 与 PostProcess/PostProcessMaterialInputs.h 均在 Renderer/Public，
		// 不再需要 4.26 源码版时代的 Renderer/Private include hack。
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Renderer",
		});
	}
}
