// A crop type's water range and the night growth rule taking a water factor 0..1.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CropGrowth.h"
#include "CropType.h"
#include "SoilWater.h"
#include "TileTestUtils.h"

using namespace TileTestUtils;

namespace CropWaterRangeSpecPrivate
{
	// A crop with two stages of one night each; the last stage is the ripe one.
	UCropType* MakeTwoNightCropType()
	{
		auto* Type = NewObject<UCropType>();
		auto& First = Type->Stages.AddDefaulted_GetRef();
		First.Days = 1;
		auto& Ripe = Type->Stages.AddDefaulted_GetRef();
		Ripe.Days = 1;
		return Type;
	}
}


BEGIN_DEFINE_SPEC(FCropWaterRangeSpec, "ChillFarmGame.Farming.CropWaterRange", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCropWaterRangeSpec)

void FCropWaterRangeSpec::Define()
{
	// Inside Define, not at file scope: in a unity build other specs' private names would clash.
	using namespace CropWaterRangeSpecPrivate;

	It("A new UCropType wants water between 40 and 80", [this]()
	{
		const auto* Type = NewObject<UCropType>();
		TestEq(*this, TEXT("Min"), Type->WaterRange.Min, 40);
		TestEq(*this, TEXT("Max"), Type->WaterRange.Max, 80);
	});

	It("GrowOvernight counts a night at factor 1 and waits below it", [this]()
	{
		const auto* Type = MakeTwoNightCropType();
		FCropState State;
		const FCropState Start = State;

		TestFalse(TEXT("Factor 0.75 does not count"), CropGrowth::GrowOvernight(State, *Type, 0.75f));
		TestTrue(TEXT("State unchanged"), State == Start);
		TestFalse(TEXT("Factor 0 does not count"), CropGrowth::GrowOvernight(State, *Type, 0.f));
		TestTrue(TEXT("State unchanged"), State == Start);

		TestTrue(TEXT("Factor 1 counts the night"), CropGrowth::GrowOvernight(State, *Type, 1.f));
		TestEq(*this, TEXT("Stage moved"), State.Stage, static_cast<uint8>(1));
		TestEq(*this, TEXT("Days reset"), State.DaysInStage, static_cast<uint8>(0));
	});

	It("GetWaterFactor scales a level against a 40..80 range", [this]()
	{
		const FSoilWaterRange Range{ 40, 80 };
		TestEqual(TEXT("Level 70 is inside the range"), SoilWater::GetWaterFactor(70, Range), 1.f, 0.001f);
		TestEqual(TEXT("Level 85 falls off towards 100"), SoilWater::GetWaterFactor(85, Range), 0.75f, 0.001f);
		TestEqual(TEXT("Level 100 is waterlogged"), SoilWater::GetWaterFactor(100, Range), 0.f, 0.001f);
	});
}

#endif
