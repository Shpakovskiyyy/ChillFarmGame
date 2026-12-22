// Crops grow only in the seasons their type lists. The nights are run through the day cycle.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace CropSeasonsSpecPrivate
{
	const FIntPoint SeasonTile(0, 0);

	// One farmland tile with a crop that needs 5 watered nights, so every grown night shows in DaysInStage.
	struct FSeasonFarm
	{
		UTileWorldSubsystem* Tiles = nullptr;
		UCropSubsystem* Crops = nullptr;
		UDayCycleSubsystem* Days = nullptr;

		explicit FSeasonFarm(const TArray<EFarmSeason>& InSeasons)
		{
			Tiles = NewObject<UTileWorldSubsystem>();
			Tiles->SetGrid(MakeGrid({ TEXT("F") }));
			Crops = NewObject<UCropSubsystem>();
			Crops->BindToTileWorld(*Tiles);
			Days = NewObject<UDayCycleSubsystem>();
			Days->Bind(*Tiles, *Crops);

			auto* Type = NewObject<UCropType>();
			Type->Stages.Reset();
			Type->Stages.AddDefaulted_GetRef().Days = 5;
			Type->Stages.AddDefaulted_GetRef().Days = 1;
			Type->Seasons = InSeasons;
			Crops->Plant(SeasonTile, *Type);
		}

		void WateredNight(int32 InDay) const
		{
			Days->RestoreTime(InDay, 0.f);
			const auto& Tile = Tiles->GetGrid().GetTile(SeasonTile);
			Tiles->MutateTile(SeasonTile, TileFarming::MakeWater(Tile, 40), FTileChangeContext());
			Days->StartNextDay();
		}

		int32 GrownNights() const
		{
			const auto* Crop = Crops->FindCrop(SeasonTile);
			return Crop ? Crop->State.DaysInStage : INDEX_NONE;
		}
	};
}

BEGIN_DEFINE_SPEC(FCropSeasonsSpec, "ChillFarmGame.Crops.Seasons", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCropSeasonsSpec)

void FCropSeasonsSpec::Define()
{
	using namespace CropSeasonsSpecPrivate;

	Describe("A crop type's seasons", [this]()
	{
		It("means all year when none are listed", [this]()
		{
			auto* Type = NewObject<UCropType>();
			TestTrue(TEXT("Spring"), Type->GrowsIn(EFarmSeason::Spring));
			TestTrue(TEXT("Summer"), Type->GrowsIn(EFarmSeason::Summer));
			TestTrue(TEXT("Autumn"), Type->GrowsIn(EFarmSeason::Autumn));
			TestTrue(TEXT("Winter"), Type->GrowsIn(EFarmSeason::Winter));
		});

		It("means only the listed ones otherwise", [this]()
		{
			auto* Type = NewObject<UCropType>();
			Type->Seasons = { EFarmSeason::Spring, EFarmSeason::Autumn };
			TestTrue(TEXT("Spring"), Type->GrowsIn(EFarmSeason::Spring));
			TestFalse(TEXT("Summer"), Type->GrowsIn(EFarmSeason::Summer));
			TestTrue(TEXT("Autumn"), Type->GrowsIn(EFarmSeason::Autumn));
			TestFalse(TEXT("Winter"), Type->GrowsIn(EFarmSeason::Winter));
		});
	});

	Describe("Overnight", [this]()
	{
		It("grows a spring crop on the last night of spring", [this]()
		{
			const auto Farm = FSeasonFarm({ EFarmSeason::Spring });
			Farm.WateredNight(28);
			TestEq(*this, TEXT("Grown nights"), Farm.GrownNights(), 1);
		});

		It("keeps a spring crop waiting, alive, on the first night of summer", [this]()
		{
			const auto Farm = FSeasonFarm({ EFarmSeason::Spring });
			Farm.WateredNight(28);
			Farm.WateredNight(29);
			TestEq(*this, TEXT("Grown nights"), Farm.GrownNights(), 1);
		});

		It("grows it again next spring", [this]()
		{
			const auto Farm = FSeasonFarm({ EFarmSeason::Spring });
			Farm.WateredNight(29);
			Farm.WateredNight(113);
			TestEq(*this, TEXT("Grown nights"), Farm.GrownNights(), 1);
		});

		It("grows a crop with no seasons listed in summer", [this]()
		{
			const auto Farm = FSeasonFarm(TArray<EFarmSeason>());
			Farm.WateredNight(29);
			TestEq(*this, TEXT("Grown nights"), Farm.GrownNights(), 1);
		});
	});
}

#endif
