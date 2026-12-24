// When the sky's small things show: SkyMood puts the single rules together with the real sunset and weather.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "SkyMath.h"
#include "SkyMood.h"
#include "TileTestUtils.h"
#include "VillageBoxes.h"
#include "VillagePlan.h"
#include "VillagerPosts.h"

using namespace TileTestUtils;

namespace SkyMoodSpecPrivate
{
	FSkyMoodSources At(EFarmSeason InSeason, float InHour, int32 InDay = 14)
	{
		FSkyMoodSources Sources;
		Sources.Season = InSeason;
		Sources.ClockHour = InHour;
		Sources.DayOfSeason = InDay;
		return Sources;
	}
}

BEGIN_DEFINE_SPEC(FSkyMoodSpec, "ChillFarmGame.Sky.Mood", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSkyMoodSpec)

void FSkyMoodSpec::Define()
{
	using namespace SkyMoodSpecPrivate;

	Describe("The mood", [this]()
	{
		It("has fog and dew on a dry morning and neither at noon", [this]()
		{
			const auto Morning = SkyMood::Get(At(EFarmSeason::Spring, 6.5f));
			TestTrue(TEXT("Fog"), Morning.Fog > 0.4f);
			TestTrue(TEXT("Dew"), Morning.Dew > 0.4f);
			const auto Noon = SkyMood::Get(At(EFarmSeason::Spring, 12.f));
			TestEqual(TEXT("No fog"), Noon.Fog, 0.f);
			TestEqual(TEXT("No dew"), Noon.Dew, 0.f);
		});

		It("has no fog in the rain, and no dew on snow or in frost", [this]()
		{
			auto Rainy = At(EFarmSeason::Autumn, 6.5f);
			Rainy.bRaining = true;
			TestEqual(TEXT("Fog in rain"), SkyMood::Get(Rainy).Fog, 0.f);
			auto Snowy = At(EFarmSeason::Winter, 6.5f);
			Snowy.SnowCover = 0.5f;
			TestEqual(TEXT("Dew on snow"), SkyMood::Get(Snowy).Dew, 0.f);
			auto Frosty = At(EFarmSeason::Winter, 6.5f);
			Frosty.Temperature = 0;
			TestEqual(TEXT("Dew in frost"), SkyMood::Get(Frosty).Dew, 0.f);
		});

		It("has a rainbow on a clear morning after rain", [this]()
		{
			auto Morning = At(EFarmSeason::Spring, 8.f);
			TestEqual(TEXT("After a dry day"), SkyMood::Get(Morning).Rainbow, 0.f);
			Morning.Yesterday = EWeatherType::Rain;
			TestEqual(TEXT("After rain"), SkyMood::Get(Morning).Rainbow, 1.f);
			Morning.bRaining = true;
			TestEqual(TEXT("While it rains"), SkyMood::Get(Morning).Rainbow, 0.f);
		});

		It("has northern lights on clear winter nights, past midnight too", [this]()
		{
			auto Late = At(EFarmSeason::Winter, 25.f);
			Late.Night = 1.f;
			TestEqual(TEXT("Cloudy"), SkyMood::Get(Late).Aurora, 0.f);
			Late.bClearSky = true;
			TestEqual(TEXT("Clear"), SkyMood::Get(Late).Aurora, 1.f);
			Late.Season = EFarmSeason::Summer;
			TestEqual(TEXT("Summer"), SkyMood::Get(Late).Aurora, 0.f);
		});

		It("keeps fireflies away until it is dark, although the clock says evening", [this]()
		{
			// Midsummer: day 42 of 112.
			const FSkySunPath Path;
			const auto GetAmount = [&Path](float InHour)
			{
				const auto Time = SkyMath::Evaluate(Path, 42, (InHour - 6.f) / 20.f);
				auto Sources = At(EFarmSeason::Summer, InHour);
				Sources.Night = SkyMath::GetNightAmount(Time);
				return SkyMood::Get(Sources).Fireflies;
			};
			TestEqual(TEXT("At eight, still light"), GetAmount(20.f), 0);
			TestTrue(TEXT("Before eleven, dark"), GetAmount(22.75f) > SkyMood::MaxFireflies / 2);
			TestTrue(TEXT("Still out after midnight"), GetAmount(25.f) > SkyMood::MaxFireflies / 2);

			auto Rainy = At(EFarmSeason::Summer, 22.f);
			Rainy.Night = 1.f;
			TestEqual(TEXT("Dry and dark"), SkyMood::Get(Rainy).Fireflies, SkyMood::MaxFireflies);
			Rainy.bRaining = true;
			TestEqual(TEXT("In the rain"), SkyMood::Get(Rainy).Fireflies, 0);
		});

		It("drops leaves only in autumn, more as it goes on", [this]()
		{
			TestEqual(TEXT("Summer"), SkyMood::Get(At(EFarmSeason::Summer, 12.f)).Leaves, 0);
			const auto Early = SkyMood::Get(At(EFarmSeason::Autumn, 12.f, 1)).Leaves;
			TestTrue(TEXT("First day"), Early > 0);
			TestEqual(TEXT("Late"), SkyMood::Get(At(EFarmSeason::Autumn, 12.f, 25)).Leaves, SkyMood::MaxLeaves);
			TestTrue(TEXT("More later"), Early < SkyMood::MaxLeaves);
		});

		It("has butterflies on dry spring days", [this]()
		{
			TestEqual(TEXT("Spring noon"), SkyMood::Get(At(EFarmSeason::Spring, 12.f)).Butterflies, SkyMood::MaxButterflies);
			TestEqual(TEXT("Spring night"), SkyMood::Get(At(EFarmSeason::Spring, 21.f)).Butterflies, 0);
			TestEqual(TEXT("Winter"), SkyMood::Get(At(EFarmSeason::Winter, 12.f)).Butterflies, 0);
		});
	});

	Describe("Smoke", [this]()
	{
		It("rises, leans with the wind and stops when nobody is home", [this]()
		{
			for (int32 Puff = 0; Puff < SkyMood::PuffsPerChimney; ++Puff)
			{
				const auto Calm = SkyMood::GetPuff(Puff, 10.f, 1.f, FVector2D::ZeroVector);
				const auto Windy = SkyMood::GetPuff(Puff, 10.f, 1.f, FVector2D(2.0, 0.0));
				TestTrue(TEXT("Never below the chimney"), Calm.Offset.Z >= 0.0);
				TestTrue(TEXT("Straight up without wind"), FMath::IsNearlyZero(Calm.Offset.X));
				TestTrue(TEXT("Leans downwind"), Windy.Offset.X >= Calm.Offset.X);
				TestTrue(TEXT("Never a negative size"), Calm.Scale > -UE_KINDA_SMALL_NUMBER);
				TestTrue(TEXT("Nobody home"), FMath::IsNearlyZero(SkyMood::GetPuff(Puff, 10.f, 0.f, FVector2D::ZeroVector).Scale));
			}
		});

		It("comes from a chimney on the roof of houses only", [this]()
		{
			FVillageBuilding House;
			House.Kind = EVillageBuildingKind::House;
			House.NW = FIntPoint(4, 4);
			House.Size = FIntPoint(3, 3);
			const FTileGridLayout Layout;
			for (const auto Facing : { ETileDirection::North, ETileDirection::East, ETileDirection::South, ETileDirection::West })
			{
				House.Facing = Facing;
				const auto Boxes = VillageBoxes::Place(House, Layout, 2);
				if (!TestTrue(TEXT("Has a chimney"), Boxes.Chimney.IsSet())) return;
				const auto Offset = Boxes.Chimney->Centre - Boxes.Body.Centre;
				TestTrue(TEXT("Over the house"), FMath::Abs(Offset.X) < Boxes.Body.HalfSize.X && FMath::Abs(Offset.Y) < Boxes.Body.HalfSize.Y);
				TestTrue(TEXT("Stands on the roof"), FMath::IsNearlyEqual(Offset.Z, Boxes.Body.HalfSize.Z + Boxes.Chimney->HalfSize.Z, 0.01));
			}
			House.Kind = EVillageBuildingKind::Smithy;
			TestFalse(TEXT("Not on a shop"), VillageBoxes::Place(House, Layout, 2).Chimney.IsSet());
		});

		It("rises only while somebody is in the house", [this]()
		{
			FVillagePlan Plan;
			auto& Home = Plan.Buildings.AddDefaulted_GetRef();
			Home.Kind = EVillageBuildingKind::House;
			Home.NW = FIntPoint(4, 4);
			Home.Size = FIntPoint(3, 3);
			auto Empty = Home;
			Empty.NW = FIntPoint(14, 4);
			Plan.Buildings.Add(Empty);

			const auto Door = VillagePosts::GetDoorTile(Plan.Buildings[0]);
			const auto Inside = VillagePosts::GetHousesInUse(Plan, { FVillagerPost{ true, Door }, FVillagerPost{ false, VillagePosts::GetDoorTile(Empty) } });
			TestEq(*this, TEXT("One house"), Inside.Num(), 1);
			TestTrue(TEXT("The one with somebody in it"), Inside.Contains(Plan.Buildings[0].NW));
			TestTrue(TEXT("Not from the doorstep"), VillagePosts::GetHousesInUse(Plan, { FVillagerPost{ false, Door } }).IsEmpty());
		});
	});
}

#endif
