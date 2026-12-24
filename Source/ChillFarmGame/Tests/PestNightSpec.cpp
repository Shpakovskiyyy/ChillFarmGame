// Specs for pests in the game (D61): when they come, what they cost, what keeps them away and how the farmer clears them.
// How they move from field to field is PestSpreadSpec's.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CraftBook.h"
#include "CropBook.h"
#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "FarmActions.h"
#include "FarmCalendar.h"
#include "FarmerComponent.h"
#include "FarmerTestWorld.h"
#include "FarmTool.h"
#include "PestSpread.h"
#include "TileFarming.h"
#include "TileTestUtils.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace PestNightSpecPrivate
{
	const FIntPoint PestField(1, 1);
	constexpr int32 PestSeed = 7;
	constexpr int32 PestDay = FarmCalendar::DaysPerSeason + 10;
	constexpr int32 LastSummerDay = 2 * FarmCalendar::DaysPerSeason;

	const UCropType& SummerCrop() { return *UCropBook::Get().FindCrop(TEXT("Tomato")); }

	// Nine fields of tomatoes.
	struct FPestFarm
	{
		UTileWorldSubsystem* Tiles = NewObject<UTileWorldSubsystem>();
		UCropSubsystem* Crops = NewObject<UCropSubsystem>();

		FPestFarm()
		{
			Tiles->SetGrid(MakeGrid({ TEXT("FFF"), TEXT("FFF"), TEXT("FFF") }));
			Crops->BindToTileWorld(*Tiles);
		}

		void Fill(const UCropType& InType) const
		{
			for (int32 Y = 0; Y < 3; ++Y) for (int32 X = 0; X < 3; ++X) Crops->Plant(FIntPoint(X, Y), InType);
		}

		void Infest(const FIntPoint& InTile, const UCropType& InType, uint8 InStage = 0) const
		{
			FCropState State;
			State.Stage = InStage;
			State.bPests = true;
			Crops->RestoreCrop(InTile, InType, State);
		}

		int32 Health() const { return Crops->FindCrop(PestField)->State.Health; }
	};
}

BEGIN_DEFINE_SPEC(FPestNightSpec, "ChillFarmGame.Farming.PestNight", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPestNightSpec)

void FPestNightSpec::Define()
{
	using namespace PestNightSpecPrivate;

	Describe("Pests", [this]()
	{
		It("come now and then in summer, the same for the same seed, and hurt nothing the first night", [this]()
		{
			int32 Nights = 0;
			for (int32 Seed = 0; Seed < 100; ++Seed)
			{
				const FPestFarm Farm;
				const FPestFarm Same;
				Farm.Fill(SummerCrop());
				Same.Fill(SummerCrop());
				const int32 Count = Farm.Crops->PassPestNight(Seed, PestDay, {});
				TestEq(*this, TEXT("Same seed"), Same.Crops->PassPestNight(Seed, PestDay, {}), Count);
				TestEq(*this, TEXT("Counted"), Farm.Crops->CountPests(), Count);
				if (Count > 0) ++Nights;
				for (const auto& Pair : Farm.Crops->GetCrops()) TestEq(*this, TEXT("Unhurt"), static_cast<int32>(Pair.Value.State.Health), 100);
			}
			// Nine crops at 1% each: about nine nights in a hundred.
			TestTrue(FString::Printf(TEXT("%d nights"), Nights), Nights > 0 && Nights < 30);
		});

		It("stay out of the other seasons, and are gone on the first day of autumn", [this]()
		{
			const FPestFarm Farm;
			Farm.Fill(*UCropBook::Get().FindCrop(TEXT("Kale")));
			for (int32 Day = LastSummerDay; Day < LastSummerDay + FarmCalendar::DaysPerSeason; ++Day) Farm.Crops->PassPestNight(PestSeed, Day, {});
			TestEq(*this, TEXT("None in autumn"), Farm.Crops->CountPests(), 0);

			const FPestFarm Late;
			Late.Infest(PestField, SummerCrop());
			TestEq(*this, TEXT("Still there in summer"), Late.Crops->PassPestNight(PestSeed, LastSummerDay - 1, {}), 1);
			TestEq(*this, TEXT("Gone in autumn"), Late.Crops->PassPestNight(PestSeed, LastSummerDay, {}), 0);
		});

		It("cost health every night but never the crop", [this]()
		{
			const FPestFarm Farm;
			Farm.Infest(PestField, SummerCrop());
			Farm.Crops->PassPestNight(PestSeed, PestDay, {});
			TestEq(*this, TEXT("One night"), Farm.Health(), 100 - CropGrowth::PestDamage);
			for (int32 Night = 1; Night < 10; ++Night) Farm.Crops->PassPestNight(PestSeed, PestDay + Night, {});
			if (TestTrue(TEXT("Alive"), Farm.Crops->HasCrop(PestField))) TestEq(*this, TEXT("Weak"), Farm.Health(), CropGrowth::MinHealth);
		});

		It("spread through a field of the same crop", [this]()
		{
			const FPestFarm Farm;
			Farm.Infest(PestField, SummerCrop());
			for (const auto& Beside : { FIntPoint(0, 1), FIntPoint(1, 0), FIntPoint(2, 1), FIntPoint(1, 2) }) Farm.Crops->Plant(Beside, SummerCrop());
			int32 Most = 0;
			for (int32 Night = 0; Night < 12; ++Night) Most = FMath::Max(Most, Farm.Crops->PassPestNight(PestSeed, PestDay + Night, {}));
			TestTrue(TEXT("Neighbours"), Most > 1);
		});

		It("neither come nor spread near a scarecrow, but do not leave for one", [this]()
		{
			const FIntPoint Scarecrows[] = { FIntPoint(2, 2) };
			const FPestFarm Farm;
			Farm.Fill(SummerCrop());
			for (int32 Seed = 0; Seed < 200; ++Seed) Farm.Crops->PassPestNight(Seed, PestDay, Scarecrows);
			TestEq(*this, TEXT("None"), Farm.Crops->CountPests(), 0);

			const FPestFarm Late;
			Late.Infest(PestField, SummerCrop());
			Late.Crops->Plant(FIntPoint(0, 1), SummerCrop());
			for (int32 Night = 0; Night < 15; ++Night) Late.Crops->PassPestNight(PestSeed, PestDay + Night, Scarecrows);
			TestTrue(TEXT("Stay"), Late.Crops->HasPests(PestField));
			TestFalse(TEXT("Do not spread"), Late.Crops->HasPests(FIntPoint(0, 1)));
		});
	});

	Describe("The hand", [this]()
	{
		It("clears them before they cost anything, and the crop is drawn again", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Crops = Test.World->GetSubsystem<UCropSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("FFF"), TEXT("FFF"), TEXT("FFF") }));
			FCropState State;
			State.bPests = true;
			if (!TestTrue(TEXT("Planted"), Crops->RestoreCrop(PestField, SummerCrop(), State))) return;

			const auto Hand = FFarmToolSlot::MakeTool(EFarmTool::Hand);
			const auto Input = FarmActions::MakeInput(*Test.Farmer, PestField, Hand);
			TestEq(*this, TEXT("Hand"), FarmTools::ActionFor(EFarmTool::Hand, Tiles->GetGrid().GetTile(PestField), Input), TileFarming::EFarmAction::ClearPests);

			int32 Redrawn = 0;
			Crops->OnCropsChanged.AddLambda([&Redrawn](TConstArrayView<FIntPoint>) { ++Redrawn; });
			TestTrue(TEXT("Done"), Test.Farmer->DoFarmAction(TileFarming::EFarmAction::ClearPests, PestField, Hand, FIntPoint(1, 0)).bDone);
			TestEq(*this, TEXT("Redrawn"), Redrawn, 1);
			TestFalse(TEXT("Gone"), Crops->HasPests(PestField));
			TestFalse(TEXT("Once"), Test.Farmer->DoFarmAction(TileFarming::EFarmAction::ClearPests, PestField, Hand, FIntPoint(1, 0)).bDone);
			Crops->PassPestNight(PestSeed, PestDay, {});
			TestEq(*this, TEXT("Healthy"), static_cast<int32>(Crops->FindCrop(PestField)->State.Health), 100);
		});

		It("harvests a ripe crop first, and what regrows is clean", [this]()
		{
			FFarmerTestWorld Test;
			auto* Tiles = Test.World->GetSubsystem<UTileWorldSubsystem>();
			auto* Crops = Test.World->GetSubsystem<UCropSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("FFF"), TEXT("FFF"), TEXT("FFF") }));
			FCropState State;
			State.Stage = static_cast<uint8>(SummerCrop().GetLastStage());
			State.bPests = true;
			if (!TestTrue(TEXT("Planted"), Crops->RestoreCrop(PestField, SummerCrop(), State))) return;

			const auto Input = FarmActions::MakeInput(*Test.Farmer, PestField, FFarmToolSlot::MakeTool(EFarmTool::Hand));
			TestEq(*this, TEXT("Hand"), FarmTools::ActionFor(EFarmTool::Hand, Tiles->GetGrid().GetTile(PestField), Input), TileFarming::EFarmAction::Harvest);
			TestTrue(TEXT("Harvested"), Crops->Harvest(PestField) > 0);
			TestTrue(TEXT("Clean"), Crops->HasCrop(PestField) && !Crops->HasPests(PestField));
		});
	});
}

#endif
