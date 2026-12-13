// How far a crop leans in the wind.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropSway.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCropSwaySpec, "ChillFarmGame.Crops.Sway", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCropSwaySpec)

void FCropSwaySpec::Define()
{
	It("has no sway at or below the calm speed", [this]()
	{
		TestEqual(TEXT("At calm speed"), CropSway::GetAmplitude(100.f, 1.f), 0.f);
		TestEqual(TEXT("Below calm speed"), CropSway::GetAmplitude(0.f, 1.f), 0.f);
	});

	It("grows linearly between calm and full speed", [this]()
	{
		TestEqual(TEXT("Half of full speed"), CropSway::GetAmplitude(500.f, 1.f), 4.f);
	});

	It("stops at the full speed", [this]()
	{
		TestEqual(TEXT("At full speed"), CropSway::GetAmplitude(900.f, 1.f), 8.f);
		TestEqual(TEXT("Above full speed"), CropSway::GetAmplitude(2000.f, 1.f), 8.f);
	});

	It("scales with growth, clamped to 0..1", [this]()
	{
		TestEqual(TEXT("Half grown"), CropSway::GetAmplitude(900.f, 0.5f), 4.f);
		TestEqual(TEXT("Negative growth"), CropSway::GetAmplitude(900.f, -1.f), 0.f);
		TestEqual(TEXT("Overgrown"), CropSway::GetAmplitude(900.f, 3.f), 8.f);
	});
}

#endif
