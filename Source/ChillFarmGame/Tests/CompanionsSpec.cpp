// The growth bonus for planting certain crops side by side.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Companions.h"

using namespace TileTestUtils;

namespace CompanionsSpecPrivate
{
	inline const TArray<FCompanionPair>& MakePairs()
	{
		static const TArray<FCompanionPair> Pairs = {
			{ FName(TEXT("Corn")), FName(TEXT("Beans")) },
			{ FName(TEXT("Corn")), FName(TEXT("Squash")) },
			{ FName(TEXT("Corn")), FName(TEXT("Melon")) },
		};
		return Pairs;
	}

	float MultiplierOf(FName InCrop, std::initializer_list<FName> InNeighbours)
	{
		const TArray<FName> Neighbours(InNeighbours);
		return Companions::GetGrowthMultiplier(InCrop, Neighbours, MakePairs());
	}

	bool Close(float A, float B) { return FMath::IsNearlyEqual(A, B, 1e-4f); }

	const FName Corn(TEXT("Corn"));
	const FName Beans(TEXT("Beans"));
	const FName Squash(TEXT("Squash"));
	const FName Melon(TEXT("Melon"));
}

using namespace CompanionsSpecPrivate;

BEGIN_DEFINE_SPEC(FCompanionsSpec, "ChillFarmGame.Crops.Companions", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCompanionsSpec)

void FCompanionsSpec::Define()
{
	Describe("GetGrowthMultiplier", [this]()
	{
		It("gives 1.0 when nothing helps", [this]()
		{
			TestTrue(TEXT("No neighbours"), Close(MultiplierOf(Corn, {}), 1.0f));
			TestTrue(TEXT("Only NAME_None neighbours"), Close(MultiplierOf(Corn, { NAME_None, NAME_None }), 1.0f));
			TestTrue(TEXT("Beans next to Squash does not pair"), Close(MultiplierOf(Beans, { Squash }), 1.0f));
		});

		It("adds the bonus once per different companion kind", [this]()
		{
			TestTrue(TEXT("One Beans"), Close(MultiplierOf(Corn, { Beans }), 1.1f));
			TestTrue(TEXT("Beans twice"), Close(MultiplierOf(Corn, { Beans, Beans }), 1.1f));
			TestTrue(TEXT("Beans and Squash"), Close(MultiplierOf(Corn, { Beans, Squash }), 1.2f));
			TestTrue(TEXT("Beans, Squash and Melon"), Close(MultiplierOf(Corn, { Beans, Squash, Melon }), 1.25f));
			TestTrue(TEXT("Beans and Squash plus empty slots"), Close(MultiplierOf(Corn, { NAME_None, Beans, NAME_None, Squash }), 1.2f));
		});

		It("works both ways", [this]()
		{
			TestTrue(TEXT("Beans next to Corn"), Close(MultiplierOf(Beans, { Corn }), 1.1f));
			TestTrue(TEXT("Squash next to Corn"), Close(MultiplierOf(Squash, { Corn }), 1.1f));
			TestTrue(TEXT("Melon next to Corn"), Close(MultiplierOf(Melon, { Corn }), 1.1f));
			TestTrue(TEXT("Beans next to Squash does not pair"), Close(MultiplierOf(Beans, { Squash }), 1.0f));
		});

		It("caps the total bonus", [this]()
		{
			// Three kinds would give 0.3; the cap is 0.25.
			TestTrue(TEXT("Cap"), Close(MultiplierOf(Corn, { Beans, Squash, Melon }), 1.f + Companions::MaxBonus));
			TestTrue(TEXT("Cap stays with many neighbours"), Close(MultiplierOf(Corn, { Beans, Beans, Squash, Squash, Melon, Melon }), 1.25f));
		});

		It("gives a crop with no pairs only 1.0", [this]()
		{
			TestTrue(TEXT("Unrelated crop"), Close(MultiplierOf(FName(TEXT("Potato")), { Beans, Squash, Melon }), 1.0f));
		});
	});
}

#endif
