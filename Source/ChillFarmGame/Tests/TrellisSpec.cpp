// How many harvests a regrowing crop has had by a given day.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Trellis.h"

using namespace TileTestUtils;

namespace TrellisSpecPrivate
{
	// (DaysPlanted, MatureDays, RegrowDays) -> expected harvests, counted by hand.
	const TArray<TTuple<int32, int32, int32, int32>> TrellisCases = {
		{ 9, 10, 3, 0 },   // the day before maturity
		{ 10, 10, 3, 1 },  // maturity: the first harvest
		{ 12, 10, 3, 1 },  // two days after maturity, not yet a full regrow
		{ 13, 10, 3, 2 },  // the third day after maturity: second harvest
		{ 19, 10, 3, 4 },  // nine days after maturity: three full regrows
		{ 30, 10, 0, 1 },  // regrow below 1: only the first harvest
	};
}

using namespace TrellisSpecPrivate;

BEGIN_DEFINE_SPEC(FTrellisSpec, "ChillFarmGame.Crops.Trellis", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FTrellisSpec)

void FTrellisSpec::Define()
{
	Describe("Harvests", [this]()
	{
		It("gives no harvest before maturity and one more every regrow days", [this]()
		{
			for (const TTuple<int32, int32, int32, int32>& Case : TrellisCases)
			{
				const auto& [Planted, Mature, Regrow, Expected] = Case;
				TestEq(*this,
					FString::Printf(TEXT("planted %d, mature %d, regrow %d"), Planted, Mature, Regrow),
					Trellis::Harvests(Planted, Mature, Regrow), Expected);
			}
		});

		It("harvests once more per regrow days after maturity, or only once when regrow is below 1", [this]()
		{
			TestEq(*this, TEXT("Regrow 0"), Trellis::Harvests(50, 10, 0), 1);
			TestEq(*this, TEXT("Regrow 1"), Trellis::Harvests(50, 10, 1), 41);
			TestEq(*this, TEXT("Regrow 10"), Trellis::Harvests(50, 10, 10), 5);
		});

		It("counts negative inputs as 0", [this]()
		{
			TestEq(*this, TEXT("Negative planted"), Trellis::Harvests(-5, 10, 3), 0);
			TestEq(*this, TEXT("Negative mature"), Trellis::Harvests(10, -1, 3), 4);
			TestEq(*this, TEXT("Negative regrow"), Trellis::Harvests(12, 10, -2), 1);
		});
	});
}

#endif
