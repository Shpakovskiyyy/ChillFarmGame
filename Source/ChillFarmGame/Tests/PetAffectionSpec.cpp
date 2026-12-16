// How pet affection changes when the farmer pets or neglects the pet.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PetAffection.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FPetAffectionSpec, "ChillFarmGame.Farming.PetAffection", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPetAffectionSpec)

void FPetAffectionSpec::Define()
{
	Describe("Pet", [this]()
	{
		It("adds the gain from an empty level", [this]()
		{
			TestEq(*this, TEXT("0 -> 5"), PetAffection::Pet(0), 5);
		});

		It("caps at the maximum level", [this]()
		{
			TestEq(*this, TEXT("98 -> 100"), PetAffection::Pet(98), 100);
			TestEq(*this, TEXT("100 -> 100"), PetAffection::Pet(100), 100);
			TestEq(*this, TEXT("150 -> 100"), PetAffection::Pet(150), 100);
		});

		It("treats a negative level as 0", [this]()
		{
			TestEq(*this, TEXT("-1 -> 5"), PetAffection::Pet(-1), 5);
			TestEq(*this, TEXT("-50 -> 5"), PetAffection::Pet(-50), 5);
		});
	});

	Describe("Neglect", [this]()
	{
		It("changes nothing for 0 to 2 days", [this]()
		{
			TestEq(*this, TEXT("Neglect(50, 0)"), PetAffection::Neglect(50, 0), 50);
			TestEq(*this, TEXT("Neglect(50, 2)"), PetAffection::Neglect(50, 2), 50);
		});

		It("costs the daily loss per day beyond the free days", [this]()
		{
			TestEq(*this, TEXT("Neglect(50, 3)"), PetAffection::Neglect(50, 3), 47);
			TestEq(*this, TEXT("Neglect(50, 10)"), PetAffection::Neglect(50, 10), 26);
		});

		It("never goes below the minimum level", [this]()
		{
			TestEq(*this, TEXT("Neglect(10, 10)"), PetAffection::Neglect(10, 10), 0);
			TestEq(*this, TEXT("Neglect(3, 10)"), PetAffection::Neglect(3, 10), 0);
		});

		It("treats negative days as 0", [this]()
		{
			TestEq(*this, TEXT("Neglect(50, -1)"), PetAffection::Neglect(50, -1), 50);
			TestEq(*this, TEXT("Neglect(50, -50)"), PetAffection::Neglect(50, -50), 50);
		});

		It("clamps a level above the maximum", [this]()
		{
			TestEq(*this, TEXT("Neglect(150, 0)"), PetAffection::Neglect(150, 0), 100);
		});

		It("treats a negative level as 0", [this]()
		{
			TestEq(*this, TEXT("Neglect(-5, 0)"), PetAffection::Neglect(-5, 0), 0);
			TestEq(*this, TEXT("Neglect(-5, 10)"), PetAffection::Neglect(-5, 10), 0);
		});
	});
}

#endif
