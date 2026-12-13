// How much sunlight a crop tile gets from tall neighbours.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropShade.h"

using namespace TileTestUtils;

namespace CropShadeSpecPrivate
{
	TSet<FIntPoint> MakeTall(const TArray<FIntPoint>& InTiles)
	{
		return TSet<FIntPoint>(InTiles);
	}

	// The rule multiplies by a float constant, so compare with a tolerance, not exactly.
	void TestSunlight(FAutomationTestBase& Test, const FString& What, float Actual, float Expected)
	{
		Test.TestTrue(FString::Printf(TEXT("%s: expected %.2f, got %.4f"), *What, Expected, Actual),
			FMath::IsNearlyEqual(Actual, Expected));
	}

	const TArray<FIntPoint>& EightAround()
	{
		static const TArray<FIntPoint> Eight = {
			FIntPoint(4, 4), FIntPoint(5, 4), FIntPoint(6, 4),
			FIntPoint(4, 5),             FIntPoint(6, 5),
			FIntPoint(4, 6), FIntPoint(5, 6), FIntPoint(6, 6)
		};
		return Eight;
	}
}

using namespace CropShadeSpecPrivate;

BEGIN_DEFINE_SPEC(FCropShadeSpec, "ChillFarmGame.Crops.Shade", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCropShadeSpec)

void FCropShadeSpec::Define()
{
	Describe("GetSunlight", [this]()
	{
		It("is 1.0 with no tall neighbours", [this]()
		{
			TestSunlight(*this, TEXT("Empty set"), CropShade::GetSunlight(FIntPoint(5, 5), MakeTall({}), false), 1.0f);
		});

		It("drops by one share per tall neighbour, including diagonals", [this]()
		{
			const FIntPoint Tile(5, 5);
			TestSunlight(*this, TEXT("One diagonal"), CropShade::GetSunlight(Tile, MakeTall({ FIntPoint(4, 4) }), false), 0.8f);
			TestSunlight(*this, TEXT("One orthogonal"), CropShade::GetSunlight(Tile, MakeTall({ FIntPoint(5, 6) }), false), 0.8f);
			TestSunlight(*this, TEXT("Two"), CropShade::GetSunlight(Tile, MakeTall({ FIntPoint(4, 4), FIntPoint(6, 5) }), false), 0.6f);
		});

		It("never goes below MinSunlight, at three or eight tall neighbours", [this]()
		{
			const FIntPoint Tile(5, 5);
			const TArray<FIntPoint>& Eight = EightAround();
			const TArray<FIntPoint> Three = { Eight[0], Eight[1], Eight[2] };
			TestSunlight(*this, TEXT("Three tall neighbours"), CropShade::GetSunlight(Tile, MakeTall(Three), false), CropShade::MinSunlight);
			TestSunlight(*this, TEXT("Eight tall neighbours"), CropShade::GetSunlight(Tile, MakeTall(Eight), false), CropShade::MinSunlight);
		});

		It("ignores a tall neighbour two tiles away", [this]()
		{
			const FIntPoint Tile(5, 5);
			TestSunlight(*this, TEXT("Two tiles away in X"), CropShade::GetSunlight(Tile, MakeTall({ FIntPoint(7, 5) }), false), 1.0f);
			TestSunlight(*this, TEXT("Two tiles away in Y"), CropShade::GetSunlight(Tile, MakeTall({ FIntPoint(5, 3) }), false), 1.0f);
		});

		It("never shades a tall crop", [this]()
		{
			const TArray<FIntPoint>& Eight = EightAround();
			TestSunlight(*this, TEXT("Tall crop with eight tall neighbours"), CropShade::GetSunlight(FIntPoint(5, 5), MakeTall(Eight), true), 1.0f);
			TestSunlight(*this, TEXT("Tall crop with none"), CropShade::GetSunlight(FIntPoint(5, 5), MakeTall({}), true), 1.0f);
		});

		It("does not count its own tile as a neighbour", [this]()
		{
			const FIntPoint Tile(5, 5);
			TestSunlight(*this, TEXT("Only itself tall"), CropShade::GetSunlight(Tile, MakeTall({ Tile }), false), 1.0f);
		});
	});
}

#endif
