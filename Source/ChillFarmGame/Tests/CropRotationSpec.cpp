// Planting the same crop again and again grows it a little slower.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropRotation.h"

using namespace TileTestUtils;

namespace CropRotationSpecPrivate
{
	// Multipliers must match to a fraction of a percent; floats are not printed by TestEq.
	bool TestMultiplier(FAutomationTestBase& Test, const FString& What, float InActual, float InExpected)
	{
		if (FMath::IsNearlyEqual(InActual, InExpected, 1.e-4f)) return true;
		Test.AddError(FString::Printf(TEXT("%s: Expected %f, got %f"), *What, InExpected, InActual));
		return false;
	}
}

using namespace CropRotationSpecPrivate;

BEGIN_DEFINE_SPEC(FCropRotationSpec, "ChillFarmGame.Farming.CropRotation", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCropRotationSpec)

void FCropRotationSpec::Define()
{
	Describe("Plant", [this]()
	{
		It("slows the first repeats of the same crop", [this]()
		{
			CropRotation::FRotationMemory Memory;

			CropRotation::Plant(Memory, TEXT("Corn"));
			TestMultiplier(*this, TEXT("First Corn"), CropRotation::GetGrowthMultiplier(Memory), 1.0f);

			CropRotation::Plant(Memory, TEXT("Corn"));
			TestMultiplier(*this, TEXT("Second Corn"), CropRotation::GetGrowthMultiplier(Memory), 0.95f);
		});

		It("stops the penalty at MaxRepeats", [this]()
		{
			CropRotation::FRotationMemory Memory;

			for (int32 Planting = 0; Planting < 1 + CropRotation::MaxRepeats; ++Planting)
			{
				CropRotation::Plant(Memory, TEXT("Corn"));
			}
			TestMultiplier(*this, TEXT("Maxed Corn"), CropRotation::GetGrowthMultiplier(Memory), 0.85f);

			CropRotation::Plant(Memory, TEXT("Corn"));
			TestMultiplier(*this, TEXT("More Corn"), CropRotation::GetGrowthMultiplier(Memory), 0.85f);
		});

		It("resets the repeats when another crop is planted", [this]()
		{
			CropRotation::FRotationMemory Memory;

			for (int32 Planting = 0; Planting < 4; ++Planting)
			{
				CropRotation::Plant(Memory, TEXT("Corn"));
			}
			TestMultiplier(*this, TEXT("Penalized Corn"), CropRotation::GetGrowthMultiplier(Memory), 0.85f);

			CropRotation::Plant(Memory, TEXT("Beans"));
			TestMultiplier(*this, TEXT("First Beans"), CropRotation::GetGrowthMultiplier(Memory), 1.0f);

			CropRotation::Plant(Memory, TEXT("Corn"));
			TestMultiplier(*this, TEXT("Back to Corn"), CropRotation::GetGrowthMultiplier(Memory), 1.0f);
		});

		It("keeps the memory when NAME_None is planted", [this]()
		{
			CropRotation::FRotationMemory Memory;

			CropRotation::Plant(Memory, TEXT("Corn"));
			CropRotation::Plant(Memory, NAME_None);
			CropRotation::Plant(Memory, TEXT("Corn"));
			TestMultiplier(*this, TEXT("Corn after None"), CropRotation::GetGrowthMultiplier(Memory), 0.95f);

			CropRotation::Plant(Memory, NAME_None);
			TestMultiplier(*this, TEXT("None leaves the memory"), CropRotation::GetGrowthMultiplier(Memory), 0.95f);
		});

		It("does not penalize a tile that was never planted", [this]()
		{
			CropRotation::FRotationMemory Memory;
			TestMultiplier(*this, TEXT("Empty memory"), CropRotation::GetGrowthMultiplier(Memory), 1.0f);
		});
	});
}

#endif
