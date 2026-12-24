// What the season makes of the grass and the leaves (D66).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "SeasonBlend.h"
#include "SeasonColors.h"
#include "TileTestUtils.h"

using namespace TileTestUtils;

namespace SeasonColorsSpecPrivate
{
	constexpr int32 SeasonDays = SeasonBlend::DaysPerSeason;
	constexpr float ColorTolerance = 0.001f;
}

BEGIN_DEFINE_SPEC(FSeasonColorsSpec, "ChillFarmGame.Sky.SeasonColors", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSeasonColorsSpec)

void FSeasonColorsSpec::Define()
{
	using namespace SeasonColorsSpecPrivate;

	Describe("The season's colours", [this]()
	{
		It("change nothing in spring until its last days", [this]()
		{
			TestEqual(TEXT("Grass"), SeasonColors::GetForDay(1).Grass.A, 0.f);
			TestEqual(TEXT("Leaves"), SeasonColors::GetForDay(SeasonDays - 4).Leaves.A, 0.f);
			TestTrue(TEXT("Turning"), SeasonColors::GetForDay(SeasonDays - 3).Leaves.A > 0.f);
		});

		It("arrive at the next season without a jump", [this]()
		{
			for (int32 Season = 1; Season <= 4; ++Season)
			{
				const auto Last = SeasonColors::GetForDay(Season * SeasonDays);
				const auto First = SeasonColors::GetForDay(Season * SeasonDays + 1);
				TestTrue(TEXT("Grass"), Last.Grass.Equals(First.Grass, ColorTolerance));
				TestTrue(TEXT("Leaves"), Last.Leaves.Equals(First.Leaves, ColorTolerance));
			}
		});

		It("keep how bright a plant is", [this]()
		{
			for (const auto Season : { EFarmSeason::Summer, EFarmSeason::Autumn, EFarmSeason::Winter })
			{
				TestEqual(TEXT("Grass"), SeasonColors::GetLuminance(SeasonColors::Get(Season).Grass), 1.f, 0.01f);
				TestEqual(TEXT("Leaves"), SeasonColors::GetLuminance(SeasonColors::Get(Season).Leaves), 1.f, 0.01f);
			}
		});

		It("take no colour from a side that does not show", [this]()
		{
			const FLinearColor Orange(2.f, 0.5f, 0.1f, 0.8f);
			const auto Half = SeasonColors::Blend(FLinearColor::Transparent, Orange, 0.5f);
			TestEqual(TEXT("Red"), Half.R, 2.f, ColorTolerance);
			TestEqual(TEXT("Amount"), Half.A, 0.4f, ColorTolerance);
		});
	});
}

#endif
