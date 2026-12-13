// The quality of a harvested crop and what it sells for.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "HarvestQuality.h"

using namespace TileTestUtils;

namespace HarvestQualitySpecPrivate
{
	// A plain enum class cannot pass through the reflected-enum helper in TileTestUtils.h, so
	// qualities are compared as their underlying byte.
	uint8 QualityByte(EHarvestQuality InQuality) { return static_cast<uint8>(InQuality); }
}

using namespace HarvestQualitySpecPrivate;

BEGIN_DEFINE_SPEC(FHarvestQualitySpec, "ChillFarmGame.Crops.HarvestQuality", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FHarvestQualitySpec)

void FHarvestQualitySpec::Define()
{
	Describe("Get", [this]()
	{
		It("is Normal around the borders of Poor and Good", [this]()
		{
			TestEq(*this, TEXT("(49, false)"), QualityByte(HarvestQuality::Get(49, false)), QualityByte(EHarvestQuality::Poor));
			TestEq(*this, TEXT("(50, false)"), QualityByte(HarvestQuality::Get(50, false)), QualityByte(EHarvestQuality::Normal));
			TestEq(*this, TEXT("(89, false)"), QualityByte(HarvestQuality::Get(89, false)), QualityByte(EHarvestQuality::Normal));
			TestEq(*this, TEXT("(90, false)"), QualityByte(HarvestQuality::Get(90, false)), QualityByte(EHarvestQuality::Good));
		});

		It("drops one step when overripe, Poor stays Poor", [this]()
		{
			TestEq(*this, TEXT("(90, true)"), QualityByte(HarvestQuality::Get(90, true)), QualityByte(EHarvestQuality::Normal));
			TestEq(*this, TEXT("(50, true)"), QualityByte(HarvestQuality::Get(50, true)), QualityByte(EHarvestQuality::Poor));
			TestEq(*this, TEXT("(10, true)"), QualityByte(HarvestQuality::Get(10, true)), QualityByte(EHarvestQuality::Poor));
			TestEq(*this, TEXT("(49, true)"), QualityByte(HarvestQuality::Get(49, true)), QualityByte(EHarvestQuality::Poor));
		});
	});

	Describe("GetPrice", [this]()
	{
		It("is 75, 100 or 125 percent of the base", [this]()
		{
			TestEq(*this, TEXT("base 100 Poor"), HarvestQuality::GetPrice(100, EHarvestQuality::Poor), 75);
			TestEq(*this, TEXT("base 100 Normal"), HarvestQuality::GetPrice(100, EHarvestQuality::Normal), 100);
			TestEq(*this, TEXT("base 100 Good"), HarvestQuality::GetPrice(100, EHarvestQuality::Good), 125);
		});

		It("halves up", [this]()
		{
			TestEq(*this, TEXT("base 10 Poor"), HarvestQuality::GetPrice(10, EHarvestQuality::Poor), 8);
		});

		It("is at least 1 for any positive base", [this]()
		{
			TestEq(*this, TEXT("base 1 Poor"), HarvestQuality::GetPrice(1, EHarvestQuality::Poor), 1);
			TestEq(*this, TEXT("base 1 Good"), HarvestQuality::GetPrice(1, EHarvestQuality::Good), 1);
			TestEq(*this, TEXT("base 2 Good"), HarvestQuality::GetPrice(2, EHarvestQuality::Good), 3);
		});

		It("is 0 when the base is 0", [this]()
		{
			TestEq(*this, TEXT("base 0 Good"), HarvestQuality::GetPrice(0, EHarvestQuality::Good), 0);
			TestEq(*this, TEXT("base 0 Poor"), HarvestQuality::GetPrice(0, EHarvestQuality::Poor), 0);
		});
	});
}

#endif
