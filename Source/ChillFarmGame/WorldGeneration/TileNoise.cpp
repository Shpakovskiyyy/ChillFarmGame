#include "TileNoise.h"


namespace TileNoisePrivate
{
	// The noise repeats after this many units. A power of two: coordinates wrap with a mask.
	constexpr int32 Period = 256;
	constexpr int32 PeriodMask = Period - 1;

	// The slope of the noise at every whole point, each part -1, 0 or 1.
	struct FGradients
	{
		TArray<FVector2f> At;

		// Read off the engine's noise close to each point, where it is nearly that slope and the other corners hardly
		// count. Rounding to whole numbers leaves out the tiny differences between builds.
		FGradients()
		{
			constexpr float Step = 1.f / 64.f;
			At.Reserve(Period * Period);
			for (int32 Y = 0; Y < Period; ++Y)
			{
				for (int32 X = 0; X < Period; ++X)
				{
					const auto SlopeX = FMath::PerlinNoise2D(FVector2D(X + Step, Y)) / Step;
					const auto SlopeY = FMath::PerlinNoise2D(FVector2D(X, Y + Step)) / Step;
					At.Emplace(FMath::RoundToFloat(SlopeX), FMath::RoundToFloat(SlopeY));
				}
			}
		}
	};

	const FVector2f& GetGradient(int32 InX, int32 InY)
	{
		// Made on first use, on whichever thread that is.
		static const FGradients Gradients;
		return Gradients.At[(InY & PeriodMask) * Period + (InX & PeriodMask)];
	}

	// Perlin's fade: flat at 0 and 1.
	float Fade(float InT)
	{
		return InT * InT * InT * (InT * (InT * 6.f - 15.f) + 10.f);
	}

	float Mix(float InA, float InB, float InT)
	{
		return InA + InT * (InB - InA);
	}
}


float TileNoise::Perlin2D(const FVector2D& InPoint)
{
	using namespace TileNoisePrivate;

	const auto PointX = static_cast<float>(InPoint.X);
	const auto PointY = static_cast<float>(InPoint.Y);
	const int32 CellX = FMath::FloorToInt32(PointX);
	const int32 CellY = FMath::FloorToInt32(PointY);
	const auto X = PointX - static_cast<float>(CellX);
	const auto Y = PointY - static_cast<float>(CellY);

	const auto Corner = [CellX, CellY, X, Y](int32 InSideX, int32 InSideY)
	{
		const auto& Slope = GetGradient(CellX + InSideX, CellY + InSideY);
		return Slope.X * (X - static_cast<float>(InSideX)) + Slope.Y * (Y - static_cast<float>(InSideY));
	};
	const auto FadeX = Fade(X);
	return Mix(Mix(Corner(0, 0), Corner(1, 0), FadeX), Mix(Corner(0, 1), Corner(1, 1), FadeX), Fade(Y));
}
