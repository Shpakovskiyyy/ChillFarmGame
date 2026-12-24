#include "Misc/AutomationTest.h"
#include "FarmStation.h"
#include "StationLots.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(FStationLotsSpec, "ChillFarmGame.Farming.StationLots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FStationLots Lots;
END_DEFINE_SPEC(FStationLotsSpec)

void FStationLotsSpec::Define()
{
	BeforeEach([this]() { Lots = FStationLots(); });

	Describe("Two big lots", [this]()
	{
		It("keep a free tile between them", [this]()
		{
			// Covers (0,3) to (2,4).
			Lots.Add(EFarmStationKind::Henhouse, FIntPoint(0, 3));
			TestFalse(TEXT("Side by side"), Lots.LeavesRoom(EFarmStationKind::SeedStall, FIntPoint(3, 3)));
			TestFalse(TEXT("Corner to corner"), Lots.LeavesRoom(EFarmStationKind::SeedStall, FIntPoint(3, 1)));
			TestTrue(TEXT("A tile apart"), Lots.LeavesRoom(EFarmStationKind::SeedStall, FIntPoint(4, 3)));
		});

		It("do not mind their own old place", [this]()
		{
			Lots.Add(EFarmStationKind::SeedStall, FIntPoint(3, 3));
			TestTrue(TEXT("One tile over"), Lots.LeavesRoom(EFarmStationKind::SeedStall, FIntPoint(4, 3)));
			TestFalse(TEXT("Its own lot"), Lots.Covers(FIntPoint(3, 3), EFarmStationKind::SeedStall));
			TestTrue(TEXT("The lot for others"), Lots.Covers(FIntPoint(5, 4), EFarmStationKind::Bank));
		});
	});

	Describe("A small one", [this]()
	{
		It("may stand beside a big one, but not on it", [this]()
		{
			Lots.Add(EFarmStationKind::Henhouse, FIntPoint(0, 3));
			TestTrue(TEXT("Beside it"), Lots.LeavesRoom(EFarmStationKind::Bank, FIntPoint(3, 3)));
			TestFalse(TEXT("On it"), Lots.LeavesRoom(EFarmStationKind::Bank, FIntPoint(2, 4)));
		});

		It("is not shut in behind a building", [this]()
		{
			Lots.Add(EFarmStationKind::Henhouse, FIntPoint(0, 3));
			TestFalse(TEXT("Its front is the henhouse"), Lots.LeavesRoom(EFarmStationKind::Bank, FIntPoint(0, 2)));
		});

		It("does not stand in front of a building, nor a building in front of it", [this]()
		{
			Lots.Add(EFarmStationKind::Henhouse, FIntPoint(0, 3));
			TestFalse(TEXT("On its step"), Lots.LeavesRoom(EFarmStationKind::Bank, FIntPoint(1, 5)));

			Lots.Add(EFarmStationKind::Bank, FIntPoint(10, 3));
			TestFalse(TEXT("The stall on the bank's step"), Lots.LeavesRoom(EFarmStationKind::SeedStall, FIntPoint(9, 4)));
		});
	});

	It("gives every station of the usual farm its room", [this]()
	{
		Lots.Add(EFarmStationKind::Bed, FIntPoint(50, 46));
		Lots.Add(EFarmStationKind::ShippingBin, FIntPoint(52, 47));
		TestTrue(TEXT("Stall"), Lots.LeavesRoom(EFarmStationKind::SeedStall, FIntPoint(46, 46)));
		TestFalse(TEXT("Stall where it stood before, wider"), Lots.LeavesRoom(EFarmStationKind::SeedStall, FIntPoint(47, 46)));
		Lots.Add(EFarmStationKind::SeedStall, FIntPoint(46, 46));
		TestTrue(TEXT("Bank"), Lots.LeavesRoom(EFarmStationKind::Bank, FIntPoint(44, 47)));
		Lots.Add(EFarmStationKind::Bank, FIntPoint(44, 47));
		TestTrue(TEXT("Henhouse"), Lots.LeavesRoom(EFarmStationKind::Henhouse, FIntPoint(40, 47)));
	});
}

#endif
