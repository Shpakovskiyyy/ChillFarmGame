// Which tiles a windbreak shelters in a storm.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "StormShelter.h"

using namespace TileTestUtils;

namespace StormShelterSpecPrivate
{
	using namespace StormShelter;

	// Whether the tile is protected, for the shelter list given.
	bool Protected(const FIntPoint& InTile, TArray<FShelter> InShelters)
	{
		return StormShelter::IsProtected(InTile, InShelters);
	}
}

using namespace StormShelterSpecPrivate;

BEGIN_DEFINE_SPEC(FStormShelterSpec, "ChillFarmGame.Farming.StormShelter", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FStormShelterSpec)

void FStormShelterSpec::Define()
{
	Describe("A single shelter", [this]()
	{
		It("protects the square of its radius", [this]()
		{
			const TArray<FShelter> Shelters = { FShelter{ FIntPoint(5, 5), 2 } };
			TestTrue(TEXT("(5,5) is the shelter's own tile"), Protected(FIntPoint(5, 5), Shelters));
			TestTrue(TEXT("(7,7) is a corner of the square"), Protected(FIntPoint(7, 7), Shelters));
			TestTrue(TEXT("(3,5) is on an edge"), Protected(FIntPoint(3, 5), Shelters));
			TestFalse(TEXT("(8,5) is one past the edge in X"), Protected(FIntPoint(8, 5), Shelters));
			TestFalse(TEXT("(5,2) is two past the edge in Y"), Protected(FIntPoint(5, 2), Shelters));
		});

		It("protects only its own tile at radius 0", [this]()
		{
			const TArray<FShelter> Shelters = { FShelter{ FIntPoint(5, 5), 0 } };
			TestTrue(TEXT("(5,5)"), Protected(FIntPoint(5, 5), Shelters));
			TestFalse(TEXT("(5,4)"), Protected(FIntPoint(5, 4), Shelters));
			TestFalse(TEXT("(6,5)"), Protected(FIntPoint(6, 5), Shelters));
		});

		It("protects nothing at radius -1", [this]()
		{
			const TArray<FShelter> Shelters = { FShelter{ FIntPoint(5, 5), -1 } };
			TestFalse(TEXT("(5,5)"), Protected(FIntPoint(5, 5), Shelters));
			TestFalse(TEXT("(5,6)"), Protected(FIntPoint(5, 6), Shelters));
		});

		It("protects nothing with no shelters", [this]()
		{
			TestFalse(TEXT("(0,0)"), Protected(FIntPoint(0, 0), {}));
			TestFalse(TEXT("(5,5)"), Protected(FIntPoint(5, 5), {}));
		});
	});

	Describe("Two shelters", [this]()
	{
		It("protects each shelter's square and nothing between them", [this]()
		{
			const TArray<FShelter> Shelters = { FShelter{ FIntPoint(0, 0), 1 }, FShelter{ FIntPoint(10, 0), 1 } };
			TestTrue(TEXT("(1,1) is in the first square"), Protected(FIntPoint(1, 1), Shelters));
			TestTrue(TEXT("(9,0) is in the second square"), Protected(FIntPoint(9, 0), Shelters));
			TestFalse(TEXT("(5,0) is between the squares"), Protected(FIntPoint(5, 0), Shelters));
		});
	});
}

#endif
