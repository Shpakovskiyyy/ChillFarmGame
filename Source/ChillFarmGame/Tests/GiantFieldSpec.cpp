// Specs for giant crops on the field (D64): when nine crops grow together, what the harvest gives and what breaks one up.
// The bare rule about the day and the count is GiantCropSpec's.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CropBook.h"
#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "GiantCrop.h"
#include "TileTestUtils.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace GiantFieldSpecPrivate
{
	const FIntPoint GiantMiddle(1, 1);
	constexpr int32 GiantDay = 10;

	const UCropType& GetBookCrop(const TCHAR* InId) { return *UCropBook::Get().FindCrop(InId); }

	struct FGiantFarm
	{
		UTileWorldSubsystem* Tiles = NewObject<UTileWorldSubsystem>();
		UCropSubsystem* Crops = NewObject<UCropSubsystem>();

		explicit FGiantFarm(std::initializer_list<const TCHAR*> InRows = { TEXT("FFF"), TEXT("FFF"), TEXT("FFF") })
		{
			Tiles->SetGrid(MakeGrid(InRows));
			Crops->BindToTileWorld(*Tiles);
		}

		void PlantRipe(const FIntPoint& InTile, const UCropType& InType, uint8 InNightsRipe = 0) const
		{
			FCropState State;
			State.Stage = static_cast<uint8>(InType.GetLastStage());
			State.NightsRipe = InNightsRipe;
			Crops->RestoreCrop(InTile, InType, State);
		}

		void FillRipe(const UCropType& InType, int32 InSide = 3, bool bInBackwards = false) const
		{
			for (int32 Index = 0; Index < InSide * InSide; ++Index)
			{
				const int32 Place = bInBackwards ? InSide * InSide - 1 - Index : Index;
				PlantRipe(FIntPoint(Place % InSide, Place / InSide), InType);
			}
		}

		int32 CountParts() const
		{
			int32 Count = 0;
			for (const auto& Pair : Crops->GetCrops()) if (Pair.Value.State.GiantPart != 0) ++Count;
			return Count;
		}
	};
}

BEGIN_DEFINE_SPEC(FGiantFieldSpec, "ChillFarmGame.Farming.GiantField", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FGiantFieldSpec)

void FGiantFieldSpec::Define()
{
	using namespace GiantFieldSpecPrivate;

	Describe("Nine ripe crops", [this]()
	{
		It("grow together on a tenth morning only", [this]()
		{
			const FGiantFarm Farm;
			Farm.FillRipe(GetBookCrop(TEXT("Pumpkin")));
			TestEq(*this, TEXT("Day 11"), Farm.Crops->FormGiants(GiantDay + 1), 0);
			TestFalse(TEXT("Not yet"), Farm.Crops->FindGiant(GiantMiddle).IsSet());
			TestEq(*this, TEXT("Day 10"), Farm.Crops->FormGiants(GiantDay), 1);
			for (const auto& Pair : Farm.Crops->GetCrops())
			{
				const auto Middle = Farm.Crops->FindGiant(Pair.Key);
				TestTrue(TEXT("Part of it"), Middle.IsSet() && *Middle == GiantMiddle);
			}
			TestEq(*this, TEXT("Not twice"), Farm.Crops->FormGiants(2 * GiantDay), 0);
		});

		It("need to be nine of one kind that can, all fresh", [this]()
		{
			const auto& Pumpkin = GetBookCrop(TEXT("Pumpkin"));

			const FGiantFarm Eight;
			Eight.FillRipe(Pumpkin);
			Eight.Crops->Harvest(FIntPoint(2, 2));
			TestEq(*this, TEXT("Eight"), Eight.Crops->FormGiants(GiantDay), 0);

			const FGiantFarm Mixed;
			Mixed.PlantRipe(FIntPoint(0, 0), GetBookCrop(TEXT("Kale")));
			Mixed.FillRipe(Pumpkin);
			TestEq(*this, TEXT("Two kinds"), Mixed.Crops->FormGiants(GiantDay), 0);

			const FGiantFarm Old;
			Old.PlantRipe(FIntPoint(0, 0), Pumpkin, static_cast<uint8>(CropGrowth::Windows.RipeDays));
			Old.FillRipe(Pumpkin);
			TestEq(*this, TEXT("One overripe"), Old.Crops->FormGiants(GiantDay), 0);

			const FGiantFarm Potatoes;
			Potatoes.FillRipe(GetBookCrop(TEXT("Potato")));
			TestEq(*this, TEXT("Potatoes stay small"), Potatoes.Crops->FormGiants(GiantDay), 0);
		});

		It("never share a crop, and the order of planting does not matter", [this]()
		{
			const FGiantFarm Farm({ TEXT("FFFFF"), TEXT("FFFFF"), TEXT("FFFFF"), TEXT("FFFFF"), TEXT("FFFFF") });
			const FGiantFarm Same({ TEXT("FFFFF"), TEXT("FFFFF"), TEXT("FFFFF"), TEXT("FFFFF"), TEXT("FFFFF") });
			Farm.FillRipe(GetBookCrop(TEXT("Kale")), 5);
			Same.FillRipe(GetBookCrop(TEXT("Kale")), 5, true);
			TestEq(*this, TEXT("One fits"), Farm.Crops->FormGiants(GiantDay), 1);
			TestEq(*this, TEXT("Same"), Same.Crops->FormGiants(GiantDay), 1);
			TestEq(*this, TEXT("Parts"), Farm.CountParts(), GiantCrop::NumParts);
			for (const auto& Pair : Farm.Crops->GetCrops())
			{
				TestTrue(TEXT("Same place"), Pair.Value.State == Same.Crops->FindCrop(Pair.Key)->State);
			}
		});
	});

	Describe("A giant crop", [this]()
	{
		It("is harvested whole from any side and gives twice as much", [this]()
		{
			const auto& Pumpkin = GetBookCrop(TEXT("Pumpkin"));
			const FGiantFarm Farm;
			Farm.FillRipe(Pumpkin);
			const int32 Single = Farm.Crops->GetHarvest(GiantMiddle).Count;
			Farm.Crops->FormGiants(GiantDay);
			const auto Harvest = Farm.Crops->GetHarvest(FIntPoint(2, 0));
			TestEq(*this, TEXT("Twice"), Harvest.Count, Single * GiantCrop::NumParts * GiantCrop::YieldFactor);
			TestEq(*this, TEXT("Taken"), Farm.Crops->Harvest(FIntPoint(2, 0)), Harvest.Count);
			TestEq(*this, TEXT("Field"), Farm.Crops->NumCrops(), 0);
		});

		It("leaves plants of their own when the crop grows again", [this]()
		{
			const FGiantFarm Farm;
			Farm.FillRipe(GetBookCrop(TEXT("Tomato")));
			Farm.Crops->FormGiants(GiantDay);
			TestTrue(TEXT("Harvested"), Farm.Crops->Harvest(GiantMiddle) > 0);
			TestEq(*this, TEXT("Plants"), Farm.Crops->NumCrops(), GiantCrop::NumParts);
			TestEq(*this, TEXT("Parts"), Farm.CountParts(), 0);
			TestFalse(TEXT("Not ripe"), Farm.Crops->CanHarvest(GiantMiddle));
		});

		It("falls apart when a field under it is lost", [this]()
		{
			const FGiantFarm Farm;
			Farm.FillRipe(GetBookCrop(TEXT("Pumpkin")));
			Farm.Crops->FormGiants(GiantDay);
			Farm.Tiles->MutateTile(FIntPoint(0, 0), FTileMutation().SetType(ETileType::Grass), FTileChangeContext());
			TestEq(*this, TEXT("Crops"), Farm.Crops->NumCrops(), GiantCrop::NumParts - 1);
			TestEq(*this, TEXT("Parts"), Farm.CountParts(), 0);
			TestEq(*this, TEXT("One at a time"), Farm.Crops->Harvest(GiantMiddle), CropGrowth::GetHarvest(Farm.Crops->FindCrop(FIntPoint(1, 0))->State, GetBookCrop(TEXT("Pumpkin"))).Count);
		});

		It("comes back from a save, and is plain crops when a part is missing", [this]()
		{
			const auto& Pumpkin = GetBookCrop(TEXT("Pumpkin"));
			const FGiantFarm Farm;
			Farm.FillRipe(Pumpkin);
			Farm.Crops->FormGiants(GiantDay);

			const FGiantFarm Loaded;
			const FGiantFarm Partial;
			for (const auto& Pair : Farm.Crops->GetCrops())
			{
				Loaded.Crops->RestoreCrop(Pair.Key, Pumpkin, Pair.Value.State);
				if (Pair.Key != FIntPoint(2, 2)) Partial.Crops->RestoreCrop(Pair.Key, Pumpkin, Pair.Value.State);
			}
			TestTrue(TEXT("Whole"), Loaded.Crops->FindGiant(FIntPoint(2, 2)).IsSet());
			TestFalse(TEXT("Broken"), Partial.Crops->FindGiant(GiantMiddle).IsSet());
			Partial.Crops->Harvest(GiantMiddle);
			TestEq(*this, TEXT("Only one taken"), Partial.Crops->NumCrops(), GiantCrop::NumParts - 2);
		});
	});
}

#endif
