// Copyright pengxiwei. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TrueGlowPasses.h"
#include "GlobalShader.h"
#include "ShaderCompilerCore.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTrueGlowGlobalShadersTest,
	"TrueGlow.Shaders.GlobalShadersRegistered",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowGlobalShadersTest::RunTest(const FString& Parameters)
{
	const FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	TestNotNull(TEXT("GlobalShaderMap is valid"), ShaderMap);
	if (!ShaderMap)
	{
		return false;
	}

	TestTrue(TEXT("FTGBrightPassPS"), TShaderMapRef<FTGBrightPassPS>(ShaderMap).IsValid());

	for (int32 Mode = 0; Mode < 3; ++Mode)
	{
		FTGBrightSelectedPS::FPermutationDomain BPerm;
		BPerm.Set<FTGBrightSelectedPS::FFilterMode>(Mode);
		TestTrue(*FString::Printf(TEXT("FTGBrightSelectedPS[%d]"), Mode), TShaderMapRef<FTGBrightSelectedPS>(ShaderMap, BPerm).IsValid());

		FTGSourceMaskDebugPS::FPermutationDomain MPerm;
		MPerm.Set<FTGSourceMaskDebugPS::FFilterMode>(Mode);
		TestTrue(*FString::Printf(TEXT("FTGSourceMaskDebugPS[%d]"), Mode), TShaderMapRef<FTGSourceMaskDebugPS>(ShaderMap, MPerm).IsValid());
	}

	for (int32 Fast = 0; Fast < 2; ++Fast)
	{
		FTGBloomDownsamplePS::FPermutationDomain DPerm;
		DPerm.Set<FTGBloomDownsamplePS::FFastDownsample>(Fast != 0);
		TestTrue(*FString::Printf(TEXT("FTGBloomDownsamplePS[%d]"), Fast), TShaderMapRef<FTGBloomDownsamplePS>(ShaderMap, DPerm).IsValid());

		FTGBloomUpsamplePS::FPermutationDomain UPerm;
		UPerm.Set<FTGBloomUpsamplePS::FFastUpsample>(Fast != 0);
		TestTrue(*FString::Printf(TEXT("FTGBloomUpsamplePS[%d]"), Fast), TShaderMapRef<FTGBloomUpsamplePS>(ShaderMap, UPerm).IsValid());
	}

	for (int32 Aux = 0; Aux < 2; ++Aux)
	{
		for (int32 Cin = 0; Cin < 2; ++Cin)
		{
			for (int32 Dbg = 0; Dbg < 2; ++Dbg)
			{
				FTGCompositePS::FPermutationDomain CPerm;
				CPerm.Set<FTGCompositePS::FUseAuxChannels>(Aux != 0);
				CPerm.Set<FTGCompositePS::FUseCinematicFx>(Cin != 0);
				CPerm.Set<FTGCompositePS::FUseDebugView>(Dbg != 0);
				TestTrue(*FString::Printf(TEXT("FTGCompositePS[%d,%d,%d]"), Aux, Cin, Dbg),
					TShaderMapRef<FTGCompositePS>(ShaderMap, CPerm).IsValid());
			}
		}
	}

	TestTrue(TEXT("FTGStreakPS"), TShaderMapRef<FTGStreakPS>(ShaderMap).IsValid());
	TestTrue(TEXT("FTGGlarePS"), TShaderMapRef<FTGGlarePS>(ShaderMap).IsValid());
	TestTrue(TEXT("FTGFlarePS"), TShaderMapRef<FTGFlarePS>(ShaderMap).IsValid());
	TestTrue(TEXT("FTGBokehShapePS"), TShaderMapRef<FTGBokehShapePS>(ShaderMap).IsValid());
	TestTrue(TEXT("FTGGodRaysPS"), TShaderMapRef<FTGGodRaysPS>(ShaderMap).IsValid());
	TestTrue(TEXT("FTGSpeedLinesPS"), TShaderMapRef<FTGSpeedLinesPS>(ShaderMap).IsValid());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
