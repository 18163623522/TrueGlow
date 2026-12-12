// Copyright pengxiwei. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Pure C++ reference implementation of TrueGlow R4-B2 strict source selection rules.
 * Mirrors TG_SourceSelect.ush / TG_BrightSelected.usf bit-for-bit so unit tests can
 * exhaustively verify R1, R1b, B1, and legacy-mean failure modes without GPU readback.
 */
namespace TrueGlowSourceSelectMath
{
	struct FTexelSample
	{
		uint32 Stencil = 0;
		float SceneDepth = 0.0f;
		float CustomDepth = 0.0f;
		FLinearColor Color = FLinearColor::Black;
	};

	inline bool MatchStencil(uint32 StencilVal, uint32 TargetId, int32 MatchMode)
	{
		if (MatchMode == 1)
		{
			return (StencilVal & TargetId) != 0u;
		}
		if (MatchMode == 2)
		{
			return StencilVal != 0u;
		}
		return StencilVal == TargetId;
	}

	inline bool IsDepthVisible(float SceneDepth, float CustomDepth, float DepthBias)
	{
		if (CustomDepth <= 0.0f)
		{
			return false;
		}
		return FMath::Abs(CustomDepth - SceneDepth) <= DepthBias;
	}

	inline bool IsTexelAllowed(const FTexelSample& S, uint32 TargetId, int32 MatchMode, int32 FilterMode, float DepthBias)
	{
		if (!MatchStencil(S.Stencil, TargetId, MatchMode))
		{
			return false;
		}
		if (FilterMode == 2) // B1 StencilOnly
		{
			return true;
		}
		return IsDepthVisible(S.SceneDepth, S.CustomDepth, DepthBias);
	}

	/**
	 * Evaluate a 2x2 block of full-res texels (and optional 4x4 neighborhood for R1b 3x3 erosion).
	 * Grid4x4 is indexed as [y * 4 + x], where inner 2x2 is x in [1..2], y in [1..2].
	 * Returns true if the block is allowed to contribute (all 4 taps allowed under R1/R1b/B1).
	 */
	inline bool EvaluateBlock4x4(
		const FTexelSample (&Grid4x4)[16],
		uint32 TargetId,
		int32 MatchMode,
		int32 FilterMode,
		float DepthBias,
		FLinearColor& OutBlockMean)
	{
		OutBlockMean = FLinearColor::Black;

		// Check inner 2x2: (1,1), (2,1), (1,2), (2,2)
		const int32 InnerCoords[4][2] = { {1,1}, {2,1}, {1,2}, {2,2} };
		FLinearColor Sum = FLinearColor::Black;
		for (int32 i = 0; i < 4; ++i)
		{
			const FTexelSample& S = Grid4x4[InnerCoords[i][1] * 4 + InnerCoords[i][0]];
			if (!IsTexelAllowed(S, TargetId, MatchMode, FilterMode, DepthBias))
			{
				return false;
			}
			Sum += S.Color;
		}

		// R1b: 3x3 erosion of the ALLOWED mask (outer 12 border texels of the 4x4 neighborhood)
		if (FilterMode == 1)
		{
			for (int32 y = 0; y < 4; ++y)
			{
				for (int32 x = 0; x < 4; ++x)
				{
					if (x >= 1 && x <= 2 && y >= 1 && y <= 2)
					{
						continue;
					}
					if (!IsTexelAllowed(Grid4x4[y * 4 + x], TargetId, MatchMode, FilterMode, DepthBias))
					{
						return false;
					}
				}
			}
		}

		OutBlockMean = Sum * 0.25f;
		return true;
	}

	/**
	 * Old 2026-12-07 prototype rule (for regression comparison): averages any allowed taps in the 2x2 block,
	 * which leaks authorized light onto unauthorized neighboring texels in silhouette-straddling blocks.
	 */
	inline bool EvaluateBlockOldMean(
		const FTexelSample (&Inner2x2)[4],
		uint32 TargetId,
		int32 MatchMode,
		float DepthBias,
		FLinearColor& OutBlockMean)
	{
		FLinearColor Sum = FLinearColor::Black;
		int32 AllowedCount = 0;
		for (int32 i = 0; i < 4; ++i)
		{
			if (IsTexelAllowed(Inner2x2[i], TargetId, MatchMode, 0, DepthBias))
			{
				Sum += Inner2x2[i].Color;
				++AllowedCount;
			}
		}
		if (AllowedCount == 0)
		{
			OutBlockMean = FLinearColor::Black;
			return false;
		}
		OutBlockMean = Sum / static_cast<float>(AllowedCount);
		return true;
	}
}
