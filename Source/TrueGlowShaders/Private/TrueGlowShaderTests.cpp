// Copyright pengxiwei. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TrueGlowPasses.h"
#include "GlobalShader.h"
#include "PixelShaderUtils.h"
#include "RenderGraph.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "RHIStaticStates.h"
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
	TestTrue(TEXT("FTGGroundLightingPS"), TShaderMapRef<FTGGroundLightingPS>(ShaderMap).IsValid());
	TestTrue(TEXT("FTGLensCorePS"), TShaderMapRef<FTGLensCorePS>(ShaderMap).IsValid());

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

// 注册成功不代表射线能命中光源。用真实 GPU 检查 4 条对角线、暗区和半径边界。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrueGlowGlareReadbackTest, "TrueGlow.Render.GlareFootprint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTrueGlowGlareReadbackTest::RunTest(const FString& Parameters)
{
	if (GUsingNullRHI)
	{
		AddWarning(TEXT("Glare readback needs a rendering RHI."));
		return true;
	}
	TArray<FFloat16Color> Pixels;
	ENQUEUE_RENDER_COMMAND(TrueGlowGlareProbe)([&Pixels](FRHICommandListImmediate& Cmd)
	{
		FRDGBuilder Graph(Cmd);
		const FIntPoint Size(96, 96);
		const FIntRect Rect(FIntPoint::ZeroValue, Size);
		const auto Desc = FRDGTextureDesc::Create2D(Size, PF_FloatRGBA, FClearValueBinding::Black,
			TexCreate_RenderTargetable | TexCreate_ShaderResource);
		const auto Point = Graph.CreateTexture(Desc, TEXT("TG.Test.Point"));
		const auto Target = Graph.CreateTexture(Desc, TEXT("TG.Test.Rays"));
		AddClearRenderTargetPass(Graph, Point, FLinearColor::Black);
		AddClearRenderTargetPass(Graph, Point, FLinearColor::White, FIntRect(46, 46, 50, 50));

		const auto* Map = GetGlobalShaderMap(GMaxRHIFeatureLevel);
		auto* P = Graph.AllocParameters<FTGGlarePS::FParameters>();
		P->Input = P->Output = GetScreenPassTextureViewportParameters(FScreenPassTextureViewport(Size));
		P->InputTexture = Point;
		P->InputSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
		P->Radius = 40.f;
		P->Directions = 4;
		P->Taps = 30;
		P->RenderTargets[0] = FRenderTargetBinding(Target, ERenderTargetLoadAction::ENoAction);
		FPixelShaderUtils::AddFullscreenPass(Graph, Map, RDG_EVENT_NAME("TG.Test.Glare"),
			TShaderMapRef<FTGGlarePS>(Map), P, Rect);
		TRefCountPtr<IPooledRenderTarget> Result;
		Graph.QueueTextureExtraction(Target, &Result, ERHIAccess::CopySrc);
		Graph.Execute();
		Cmd.ReadSurfaceFloatData(Result->GetRHI(), Rect, Pixels, CubeFace_PosX, 0, 0);
	});
	FlushRenderingCommands();
	if (!TestEqual(TEXT("Readback size"), Pixels.Num(), 96 * 96))
	{
		return false;
	}

	auto Read = [&Pixels](int32 X, int32 Y) { return Pixels[96 * Y + X].R.GetFloat(); };
	for (int32 X : { 35, 60 })
	{
		for (int32 Y : { 35, 60 })
		{
			TestTrue(TEXT("Diagonal receives glare"), Read(X, Y) > 0.001f);
		}
	}
	TestTrue(TEXT("Rays taper with distance"), Read(54, 54) > Read(60, 60));
	TestTrue(TEXT("No off-axis or out-of-radius spill"), Read(60, 48) == 0 && Read(82, 82) == 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
