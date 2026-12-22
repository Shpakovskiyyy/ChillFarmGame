// Acceptance for the processing stations (QWEN-185): one test per example that must hold, with
// exactly the task's numbers. Plain C++ state, no world, no day cycle: the bank is built by hand and
// "now" is absolute game minutes the test supplies.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "StationBank.h"

using namespace TileTestUtils;

namespace StationBankAcceptanceSpecPrivate
{
	// The recipe and item names of the examples. Here and not a local of Define: the test bodies do
	// not capture locals.
	const FName FlourRecipe(TEXT("Flour"));
	const FName BreadRecipe(TEXT("Bread"));
	const FName ButterRecipe(TEXT("Butter"));
	const FName CheeseRecipe(TEXT("Cheese"));
	const FName FlourItem(TEXT("Flour"));
	const FName BreadItem(TEXT("Bread"));
	const FName MilkItem(TEXT("Milk"));
	const FName WheatItem(TEXT("Wheat"));

	// Stock of one item with a count.
	TMap<FName, int32> MakeStock(const FName& InItem, int32 InCount)
	{
		TMap<FName, int32> Result;
		Result.Add(InItem, InCount);
		return Result;
	}
}

BEGIN_DEFINE_SPEC(FStationBankAcceptanceSpec, "ChillFarmGame.Farming.StationBank", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FStationBankAcceptanceSpec)

void FStationBankAcceptanceSpec::Define()
{
	using namespace StationBankAcceptanceSpecPrivate;

	Describe("Acceptance examples", [this]()
	{
		It("Bread 1 batch at 600 takes the flour and is ready at 690", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(FlourItem, 2);
			TestTrue(TEXT("Start"), Bank.Start(0, BreadRecipe, 1, 600, Stock));
			TestEq(*this, TEXT("Flour taken"), Stock.FindRef(FlourItem), 0);
			TestFalse(TEXT("Not ready at 689"), Bank.IsReady(0, 689));
			TestEq(*this, TEXT("Remaining at 689"), Bank.Remaining(0, 689), 1);
			TestTrue(TEXT("Ready at 690"), Bank.IsReady(0, 690));
			TestEq(*this, TEXT("Remaining at 690"), Bank.Remaining(0, 690), 0);
		});

		It("Bread 3 batches with Flour 5 fails and takes nothing", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(FlourItem, 5);
			TestFalse(TEXT("Start"), Bank.Start(0, BreadRecipe, 3, 0, Stock));
			TestEq(*this, TEXT("Flour untouched"), Stock.FindRef(FlourItem), 5);
			TestFalse(TEXT("Idle"), Bank.FindJob(0) != nullptr);
			TestEq(*this, TEXT("Remaining on an idle station"), Bank.Remaining(0, 0), 0);
		});

		It("Bread 3 batches at 0 is ready at 270 and Collect gives Bread 3", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(FlourItem, 6);
			TestTrue(TEXT("Start"), Bank.Start(0, BreadRecipe, 3, 0, Stock));
			TestEq(*this, TEXT("Flour left"), Stock.FindRef(FlourItem), 0);
			TestTrue(TEXT("Ready at 270"), Bank.IsReady(0, 270));
			TestEq(*this, TEXT("Collect"), Bank.Collect(0, 270, Stock), 3);
			TestEq(*this, TEXT("Bread in stock"), Stock.FindRef(BreadItem), 3);
			TestFalse(TEXT("Idle after Collect"), Bank.FindJob(0) != nullptr);
			TestEq(*this, TEXT("Collect again"), Bank.Collect(0, 270, Stock), 0);
		});

		It("starting on a busy station fails and takes nothing", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(FlourItem, 2);
			TestTrue(TEXT("Bread starts"), Bank.Start(0, BreadRecipe, 1, 600, Stock));

			auto MilkStock = MakeStock(MilkItem, 1);
			TestFalse(TEXT("Busy station refuses"), Bank.Start(0, ButterRecipe, 1, 600, MilkStock));
			TestEq(*this, TEXT("Butter did not take milk"), MilkStock.FindRef(MilkItem), 1);
			TestEq(*this, TEXT("Flour untouched"), Stock.FindRef(FlourItem), 0);
		});

		It("Collect at 269 returns 0 and the station stays busy", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(FlourItem, 6);
			TestTrue(TEXT("Start"), Bank.Start(0, BreadRecipe, 3, 0, Stock));
			TestEq(*this, TEXT("Collect at 269"), Bank.Collect(0, 269, Stock), 0);
			TestTrue(TEXT("Still busy"), Bank.FindJob(0) != nullptr);
			TestTrue(TEXT("Ready at 270"), Bank.IsReady(0, 270));
		});

		It("Cheese started at 2760 with Milk 2 is ready at 4200", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(MilkItem, 2);
			TestTrue(TEXT("Start"), Bank.Start(0, CheeseRecipe, 1, 2760, Stock));
			TestEq(*this, TEXT("Milk taken"), Stock.FindRef(MilkItem), 0);
			TestFalse(TEXT("Not ready at 4199"), Bank.IsReady(0, 4199));
			TestTrue(TEXT("Ready at 4200"), Bank.IsReady(0, 4200));
			TestEq(*this, TEXT("Remaining right after the start"), Bank.Remaining(0, 2760), 1440);
		});

		It("Flour with 6 batches fails", [this]()
		{
			// 6 batches of Flour need 6 Wheat, so the batch limit is all that stops the start.
			FStationBank Bank;
			auto Stock = MakeStock(WheatItem, 6);
			TestFalse(TEXT("Start"), Bank.Start(0, FlourRecipe, 6, 0, Stock));
			TestEq(*this, TEXT("Wheat untouched"), Stock.FindRef(WheatItem), 6);
			TestFalse(TEXT("Idle"), Bank.FindJob(0) != nullptr);
		});

		It("Bread 3 batches started at 600 has 170 minutes left at 700", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(FlourItem, 6);
			TestTrue(TEXT("Start"), Bank.Start(0, BreadRecipe, 3, 600, Stock));
			TestEq(*this, TEXT("Remaining at 700"), Bank.Remaining(0, 700), 170);
		});

		It("two stations run different recipes at once, and a bad station id fails", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(FlourItem, 6);
			TestTrue(TEXT("Bread on station 0"), Bank.Start(0, BreadRecipe, 3, 0, Stock));
			auto MilkStock = MakeStock(MilkItem, 1);
			TestTrue(TEXT("Butter on station 1"), Bank.Start(1, ButterRecipe, 1, 0, MilkStock));
			TestTrue(TEXT("Bread ready at 270"), Bank.IsReady(0, 270));
			TestFalse(TEXT("Butter not ready at 59"), Bank.IsReady(1, 59));
			TestTrue(TEXT("Butter ready at 60"), Bank.IsReady(1, 60));

			Stock.Add(FlourItem, 2);
			TestFalse(TEXT("Station 4 fails"), Bank.Start(4, BreadRecipe, 1, 0, Stock));
			TestFalse(TEXT("Station -1 fails"), Bank.Start(-1, BreadRecipe, 1, 0, Stock));
			TestEq(*this, TEXT("Invalid stations take nothing"), Stock.FindRef(FlourItem), 2);
			TestEq(*this, TEXT("Bread job untouched"), Bank.Remaining(0, 0), 270);
		});

		It("keeps running jobs when given its own job map", [this]()
		{
			FStationBank Bank;
			auto Stock = MakeStock(FlourItem, 6);
			TestTrue(TEXT("Start"), Bank.Start(2, BreadRecipe, 3, 600, Stock));
			Bank.SetJobs(Bank.GetJobs());
			TestEq(*this, TEXT("Minutes left"), Bank.Remaining(2, 700), 170);
			TestEq(*this, TEXT("Batches"), Bank.Collect(2, 870, Stock), 3);
			TestEq(*this, TEXT("Bread"), Stock.FindRef(BreadItem), 3);
		});

		It("save then load mid-process gives the same recipe, batches and ready time", [this]()
		{
			FStationBank Played;
			auto Stock = MakeStock(FlourItem, 6);
			TestTrue(TEXT("Start"), Played.Start(0, BreadRecipe, 3, 600, Stock));
			auto MilkStock = MakeStock(MilkItem, 2);
			TestTrue(TEXT("Cheese too"), Played.Start(1, CheeseRecipe, 1, 2760, MilkStock));

			FStationBankSave Save;
			Save.Save(Played);

			FStationBank Loaded;
			Save.Load(Loaded);
			const auto* Job = Loaded.FindJob(0);
			if (TestTrue(TEXT("Station 0 has a job after the load"), Job != nullptr))
			{
				TestEq(*this, TEXT("Recipe"), Job->Recipe, BreadRecipe);
				TestEq(*this, TEXT("Batches"), Job->Batches, 3);
				TestEq(*this, TEXT("ReadyAt"), Job->ReadyAt, 870);
			}
			TestTrue(TEXT("Ready at 870"), Loaded.IsReady(0, 870));
			TestFalse(TEXT("Not ready at 869"), Loaded.IsReady(0, 869));
			TestEq(*this, TEXT("Remaining at 700"), Loaded.Remaining(0, 700), 170);
			TestTrue(TEXT("Cheese ready at 4200"), Loaded.IsReady(1, 4200));
			TestFalse(TEXT("Cheese not ready at 4199"), Loaded.IsReady(1, 4199));
			TestFalse(TEXT("Idle stations stay idle"), Loaded.FindJob(2) != nullptr);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
