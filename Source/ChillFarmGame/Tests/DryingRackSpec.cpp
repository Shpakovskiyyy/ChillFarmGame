// How long items on a drying rack take to dry.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "DryingRack.h"

using namespace TileTestUtils;

namespace DryingRackSpecPrivate
{
	// The hours to dry, written once for the spec.
	struct FDryingRackHours
	{
		static constexpr int32 Clear = 8;
		static constexpr int32 Rain = 14;
	};
}

BEGIN_DEFINE_SPEC(FDryingRackSpec, "ChillFarmGame.Farming.DryingRack", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FDryingRackSpec)

void FDryingRackSpec::Define()
{
	Describe("HoursNeeded", [this]()
	{
		It("is 8 in clear weather and 14 in rain", [this]()
		{
			TestEq(*this, TEXT("Clear"), DryingRack::HoursNeeded(false), DryingRackSpecPrivate::FDryingRackHours::Clear);
			TestEq(*this, TEXT("Rain"), DryingRack::HoursNeeded(true), DryingRackSpecPrivate::FDryingRackHours::Rain);
		});
	});

	Describe("IsDry", [this]()
	{
		It("dries at exactly the hours needed and not one before", [this]()
		{
			TestTrue(TEXT("8 hours, clear"), DryingRack::IsDry(DryingRackSpecPrivate::FDryingRackHours::Clear, false));
			TestFalse(TEXT("7 hours, clear"), DryingRack::IsDry(DryingRackSpecPrivate::FDryingRackHours::Clear - 1, false));
			TestFalse(TEXT("13 hours, rain"), DryingRack::IsDry(DryingRackSpecPrivate::FDryingRackHours::Rain - 1, true));
			TestTrue(TEXT("14 hours, rain"), DryingRack::IsDry(DryingRackSpecPrivate::FDryingRackHours::Rain, true));
		});

		It("treats a negative count as 0, which is not dry", [this]()
		{
			TestFalse(TEXT("Negative hours, clear"), DryingRack::IsDry(-5, false));
			TestFalse(TEXT("Negative hours, rain"), DryingRack::IsDry(-5, true));
		});
	});
}

#endif
