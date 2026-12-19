// The economy wired into the farm: the night's money through the farmer component, what the morning summary says
// about it, and what a save keeps. The rules themselves have specs of their own.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropType.h"
#include "FarmerComponent.h"
#include "FarmSaveGame.h"
#include "ShippingSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace EconomySpecPrivate
{
	UCropType* MakeCrop(int32 InSellPrice)
	{
		auto* Crop = NewObject<UCropType>();
		Crop->SellPrice = InSellPrice;
		return Crop;
	}

	bool HasLine(const TArray<FText>& InLines, const FString& InPart)
	{
		return InLines.ContainsByPredicate([&InPart](const FText& InLine) { return InLine.ToString().Contains(InPart); });
	}

	// A farm save with this farmer in it, written and read back like a slot.
	FSavedFarmer RoundTrip(const UFarmerComponent& InFarmer)
	{
		auto* Save = NewObject<UFarmSaveGame>();
		InFarmer.CaptureTo(Save->Farmer);
		TArray<uint8> Bytes;
		UGameplayStatics::SaveGameToMemory(Save, Bytes);
		const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
		return Loaded ? Loaded->Farmer : FSavedFarmer();
	}
}

using namespace EconomySpecPrivate;


BEGIN_DEFINE_SPEC(FEconomySpec, "ChillFarmGame.Farming.Economy", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FEconomySpec)

void FEconomySpec::Define()
{
	Describe("Earnings", [this]()
	{
		It("show a new milestone the morning after, once", [this]()
		{
			const auto* Crop = MakeCrop(1200);
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();

			Shipping->Ship(EItemKind::Produce, Crop, 1);
			Farmer->RunNight(3, Shipping);
			TestEq(*this, TEXT("On the ending day"), Farmer->GetAccounts().Ledger.TotalFor(3), 1200);
			TestEq(*this, TEXT("New"), Farmer->GetLastNight().NewMilestones, 1);
			TestTrue(TEXT("Said"), HasLine(Farmer->GetLastNight().GetLines(), TEXT("Milestone: 1,000g")));

			Shipping->Ship(EItemKind::Produce, Crop, 1);
			Farmer->RunNight(4, Shipping);
			TestEq(*this, TEXT("Total"), Farmer->GetLastNight().TotalEarned, 2400);
			TestFalse(TEXT("Not said again"), HasLine(Farmer->GetLastNight().GetLines(), TEXT("Milestone")));
		});

		It("say every milestone one night reached", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, MakeCrop(6000), 1);
			Farmer->RunNight(1, Shipping);
			const auto Lines = Farmer->GetLastNight().GetLines();
			TestTrue(TEXT("Both"), HasLine(Lines, TEXT("Milestone: 1,000g")) && HasLine(Lines, TEXT("Milestone: 5,000g")));
		});

		It("count only what was shipped", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			Farmer->AddMoney(5000);
			Farmer->RunNight(1, nullptr);
			TestEq(*this, TEXT("Nothing earned"), Farmer->GetLastNight().TotalEarned, 0);
		});

		It("survive a save and load, sorted by day", [this]()
		{
			const auto* Crop = MakeCrop(100);
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			for (const int32 Day : { 5, 2, 9 })
			{
				Shipping->Ship(EItemKind::Produce, Crop, 1);
				Farmer->RunNight(Day, Shipping);
			}

			const auto Saved = RoundTrip(*Farmer);
			if (TestEq(*this, TEXT("Days"), Saved.Earnings.Num(), 3))
			{
				TestTrue(TEXT("Sorted"), Saved.Earnings[0].Day == 2 && Saved.Earnings[1].Day == 5 && Saved.Earnings[2].Day == 9);
			}
			auto* Loaded = NewObject<UFarmerComponent>();
			Loaded->RestoreFrom(Saved);
			TestEq(*this, TEXT("Day 5"), Loaded->GetAccounts().Ledger.TotalFor(5), 100);
			TestEq(*this, TEXT("In all"), Loaded->GetAccounts().Ledger.TotalBetween(1, 9), 300);
		});

		It("start empty from an older save, also when it is loaded in the middle of play", [this]()
		{
			auto* Farmer = NewObject<UFarmerComponent>();
			auto* Shipping = NewObject<UShippingSubsystem>();
			Shipping->Ship(EItemKind::Produce, MakeCrop(100), 1);
			Farmer->RunNight(1, Shipping);

			Farmer->RestoreFrom(FSavedFarmer());
			TestEq(*this, TEXT("Forgotten"), Farmer->GetAccounts().Ledger.TotalBetween(1, 10), 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
