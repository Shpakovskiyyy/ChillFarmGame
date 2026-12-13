// Specs for keeping snow marks in world space, deciding when to stamp and filling them back in.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "SnowRules.h"
#include "TileTestUtils.h"


BEGIN_DEFINE_SPEC(FSnowTrailSpec, "ChillFarmGame.Sky.SnowTrail", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSnowTrailSpec)

void FSnowTrailSpec::Define()
{
	using namespace SnowRules;

	It("maps the centre and opposite corners to UVs, even at negative positions", [this]()
	{
		const auto Center = SnapTrailCenter(FVector2D(-10.2, 20.7) * TrailTexelSize);
		TestEqual(TEXT("Nearest texel"), Center, FIntPoint(-10, 21));

		const auto World = GetTrailCenter(Center);
		const FVector2D HalfSize(TrailWindowSize * 0.5);
		TestEqual(TEXT("Centre"), GetTrailUV(World, Center), FVector2D(0.5));
		TestEqual(TEXT("Lower corner"), GetTrailUV(World - HalfSize, Center), FVector2D(0.0));
		TestEqual(TEXT("Upper corner"), GetTrailUV(World + HalfSize, Center), FVector2D(1.0));
	});

	It("reads the same world texel when the window scrolls in either direction", [this]()
	{
		const FIntPoint OldCenter(-19, 245);
		const FIntPoint NewCenter(62, 181);
		const auto World = GetTrailCenter(OldCenter) + FVector2D(12.5, -63.5) * TrailTexelSize;
		const auto TexelAtWorld = [&World](const FIntPoint& InCenter)
		{
			const auto Pixel = GetTrailUV(World, InCenter) * TrailResolution;
			return FIntPoint(FMath::FloorToInt32(Pixel.X), FMath::FloorToInt32(Pixel.Y));
		};

		const auto Before = TexelAtWorld(OldCenter);
		const auto After = TexelAtWorld(NewCenter);
		const auto ReadOffset = GetTrailReadOffset(OldCenter, NewCenter);
		TestEqual(TEXT("Offset is the signed shift in texels"), ReadOffset, FIntPoint(81, -64));
		TestEqual(TEXT("Old texel read for the same world point"), After + ReadOffset, Before);
		const auto ReverseOffset = GetTrailReadOffset(NewCenter, OldCenter);
		TestEqual(TEXT("Reverse scroll restores the texel"), Before + ReverseOffset, After);
		const int32 OldRight = TrailResolution - 1 + ReadOffset.X;
		TestTrue(TEXT("New right strip reads outside the old window"), OldRight >= TrailResolution);
		TestTrue(TEXT("New lower strip reads outside the old window"), ReadOffset.Y < 0);
	});

	It("fills a full mark after sixty seconds of snowfall and pauses during clear weather", [this]()
	{
		auto Mark = 1.f;
		Mark -= GetTrailFade(15.f, true);
		TestEqual(TEXT("After fifteen seconds of snow"), Mark, 0.75f);
		Mark -= GetTrailFade(90.f, false);
		TestEqual(TEXT("During clear weather"), Mark, 0.75f);
		Mark -= GetTrailFade(45.f, true);
		TestEqual(TEXT("After sixty seconds total"), Mark, 0.f);
		TestEqual(TEXT("A long update is capped"), GetTrailFade(180.f, true), 1.f);
	});

	It("stamps only movement between grounded samples with snow on the ground", [this]()
	{
		TestTrue(TEXT("Grounded movement on snow"), CanStampTrail(0.5f, true, true, 10.0));
		TestFalse(TEXT("Bare ground"), CanStampTrail(0.f, true, true, 10.0));
		TestFalse(TEXT("Taking off"), CanStampTrail(1.f, true, false, 10.0));
		TestFalse(TEXT("In the air"), CanStampTrail(1.f, false, false, 10.0));
		TestFalse(TEXT("Landing"), CanStampTrail(1.f, false, true, 10.0));
		TestFalse(TEXT("Stationary"), CanStampTrail(1.f, true, true, 0.0));
		TestFalse(TEXT("Teleport-sized movement"), CanStampTrail(1.f, true, true, 4000.0));
	});

	It("leaves a print once a stride, alternating feet either side of the path", [this]()
	{
		FStride Stride;
		TestFalse(TEXT("Half a stride"), AdvanceStride(Stride, FVector2D(0.0), FVector2D(30.0, 0.0)).IsSet());

		const auto First = AdvanceStride(Stride, FVector2D(30.0, 0.0), FVector2D(70.0, 0.0));
		if (!TestTrue(TEXT("Stride complete"), First.IsSet())) return;
		TestEqual(TEXT("Left print at the stride mark"), First->Center, FVector2D(60.0, -FootSpread));
		TestEqual(TEXT("Points the way walked"), First->Forward, FVector2D(1.0, 0.0));

		const auto Second = AdvanceStride(Stride, FVector2D(70.0, 0.0), FVector2D(130.0, 0.0));
		if (!TestTrue(TEXT("Next stride"), Second.IsSet())) return;
		TestEqual(TEXT("Right print"), Second->Center, FVector2D(120.0, FootSpread));
		TestFalse(TEXT("Standing still"), AdvanceStride(Stride, FVector2D(130.0, 0.0), FVector2D(130.0, 0.0)).IsSet());
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
