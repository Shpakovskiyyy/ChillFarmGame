#pragma once

#include "WeatherRules.h"


namespace SnowRules
{
	// Snow builds over the first four game hours of a snow day. A snow-free day after snow
	// starts at full cover and melts over twelve hours; a second snow day keeps full cover. Hours are measured from the farm's dawn.
	CHILLFARMGAME_API float GetCover(EWeatherType InYesterday, EWeatherType InToday, float InHoursSinceDawn);

	// Window centres are expressed in whole texels on a world-aligned grid.
	inline constexpr int32 TrailResolution = 1024;
	inline constexpr double TrailWindowSize = 3200.0;
	inline constexpr double TrailTexelSize = TrailWindowSize / TrailResolution;
	inline constexpr float TrailFillSeconds = 60.f;

	// Footprints in cm. They are a little larger than a real boot so they read from the game camera.
	inline constexpr double StrideLength = 60.0;
	inline constexpr double FootSpread = 13.0;
	inline constexpr double FootprintHalfLength = 18.0;

	// How far the farmer has walked since the last print, and which foot comes next.
	struct FStride
	{
		double Distance = 0.0;
		bool bLeft = true;
	};

	struct FFootprint
	{
		FVector2D Center = FVector2D::ZeroVector;
		FVector2D Forward = FVector2D::ZeroVector;
	};

	// Shared with SnowSetup, which makes the brush material and its default blank mask.
	inline const TCHAR* TrailUpdateMaterialPath =
		TEXT("/Game/ChillFarmGame/Rendering/M_SnowTrailUpdate.M_SnowTrailUpdate");
	inline const TCHAR* TrailMaskPath = TEXT("/Game/ChillFarmGame/Rendering/RT_SnowTrail.RT_SnowTrail");
	inline const FName TrailMaskParameter(TEXT("SnowTrailMask"));
	inline const FName TrailStrokeParameter(TEXT("Stroke"));
	inline const FName TrailUpdateParameter(TEXT("TrailUpdate"));

	CHILLFARMGAME_API FIntPoint SnapTrailCenter(const FVector2D& InWorldPosition);
	CHILLFARMGAME_API FVector2D GetTrailCenter(const FIntPoint& InCenterTexel);
	CHILLFARMGAME_API FVector2D GetTrailUV(const FVector2D& InWorldPosition, const FIntPoint& InCenterTexel);

	// The update pass reads the previous window at NewTexel + Offset. Exposed texels start clear.
	CHILLFARMGAME_API FIntPoint GetTrailReadOffset(const FIntPoint& InOldCenter, const FIntPoint& InNewCenter);
	CHILLFARMGAME_API float GetTrailFade(float InDeltaSeconds, bool bInSnowing);
	CHILLFARMGAME_API bool CanStampTrail(float InCover, bool bInWasGrounded, bool bInIsGrounded, double InDistance);

	// Adds one walked segment and returns a print when a stride is complete. A segment longer than
	// several strides (a slow frame) still leaves only its latest print.
	CHILLFARMGAME_API TOptional<FFootprint> AdvanceStride(FStride& InOutStride,
		const FVector2D& InFrom, const FVector2D& InTo);
}
