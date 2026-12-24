#include "BridgePlan.h"

#include "TileGrid.h"
#include "TileTestUtils.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FBridgePlanSpec, "ChillFarmGame.TileWorld.BridgePlan", SpecFlags)
END_DEFINE_SPEC(FBridgePlanSpec)

void FBridgePlanSpec::Define()
{
	Describe("FindCrossing", [this]()
	{
		It("spans straight water between two flat banks", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGWWGG"), TEXT("GGWWGG") });
			const auto Site = BridgePlan::FindCrossing(Grid, FIntPoint(1, 0), FIntPoint(1, 0));
			if (!TestTrue(TEXT("Found"), Site.IsSet())) return;
			TestEq(*this, TEXT("Length"), Site->Length, 2);
			TestEq(*this, TEXT("Far bank"), Site->GetFarBank(), FIntPoint(4, 0));
			TestEq(*this, TEXT("Water under both lanes"), Site->GetWaterTiles().Num(), 4);
			TestEq(*this, TEXT("Bank tiles"), Site->GetBankTiles().Num(), 4);
		});

		It("needs both lanes to cross alike", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGWWGG"), TEXT("GGWGGG") });
			TestFalse(TEXT("Found"), BridgePlan::FindCrossing(Grid, FIntPoint(1, 0), FIntPoint(1, 0)).IsSet());
		});

		It("needs water, and not too much of it", [this]()
		{
			const auto Dry = MakeGrid({ TEXT("GGGG"), TEXT("GGGG") });
			TestFalse(TEXT("Dry land"), BridgePlan::FindCrossing(Dry, FIntPoint(0, 0), FIntPoint(1, 0)).IsSet());
			const auto Wide = MakeGrid({ TEXT("GWWWWWWWG"), TEXT("GWWWWWWWG") });
			TestFalse(TEXT("Seven tiles"), BridgePlan::FindCrossing(Wide, FIntPoint(0, 0), FIntPoint(1, 0)).IsSet());
		});
	});

	Describe("CanWalk", [this]()
	{
		It("counts the steps around the water", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GWG"), TEXT("GWG"), TEXT("GGG") });
			TestTrue(TEXT("Six steps"), BridgePlan::CanWalk(Grid, FIntPoint(0, 0), FIntPoint(2, 0), 6));
			TestFalse(TEXT("Five are too few"), BridgePlan::CanWalk(Grid, FIntPoint(0, 0), FIntPoint(2, 0), 5));
		});
	});

	Describe("Plan", [this]()
	{
		It("puts a bridge where the water cannot be walked around", [this]()
		{
			const auto Grid = MakeGrid({ TEXT("GGWWGG"), TEXT("GGWWGG"), TEXT("GGWWGG") });
			const auto Sites = BridgePlan::Plan(Grid, 7, {});
			if (!TestEq(*this, TEXT("One, as they keep apart"), Sites.Num(), 1)) return;
			TestTrue(TEXT("Broken"), Sites[0].Damage >= BridgePlan::MinDamage && Sites[0].Damage <= 100);
			TestEq(*this, TEXT("The same every time"), BridgePlan::Plan(Grid, 7, {})[0].First, Sites[0].First);
		});

		It("leaves out what is quick to walk around, and blocked banks", [this]()
		{
			const auto Pond = MakeGrid({ TEXT("GGGG"), TEXT("GWGG"), TEXT("GWGG"), TEXT("GGGG") });
			TestEq(*this, TEXT("A pond"), BridgePlan::Plan(Pond, 7, {}).Num(), 0);
			const auto River = MakeGrid({ TEXT("GWG"), TEXT("GWG") });
			TestEq(*this, TEXT("A bank in use"), BridgePlan::Plan(River, 7, { FIntPoint(2, 1) }).Num(), 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
