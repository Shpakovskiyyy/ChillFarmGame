// The compass direction of a yaw.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CompassName.h"

using namespace TileTestUtils;

// Readable value for TestEq's failure message. ECompassPoint is not reflected, so UEnum cannot name it.
// Global scope, where argument-dependent lookup finds it.
inline FString ToTestString(ECompassPoint InPoint)
{
	switch (InPoint)
	{
		case ECompassPoint::East:      return TEXT("East");
		case ECompassPoint::SouthEast: return TEXT("SouthEast");
		case ECompassPoint::South:     return TEXT("South");
		case ECompassPoint::SouthWest: return TEXT("SouthWest");
		case ECompassPoint::West:      return TEXT("West");
		case ECompassPoint::NorthWest: return TEXT("NorthWest");
		case ECompassPoint::North:     return TEXT("North");
		case ECompassPoint::NorthEast: return TEXT("NorthEast");
		default:                        return TEXT("None");
	}
}

BEGIN_DEFINE_SPEC(FCompassNameSpec, "ChillFarmGame.Sky.Compass", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCompassNameSpec)

void FCompassNameSpec::Define()
{
	Describe("Get", [this]()
	{
		It("gives East around yaw 0", [this]()
		{
			TestEq(*this, TEXT("0"), CompassNames::Get(0.f), ECompassPoint::East);
			TestEq(*this, TEXT("22"), CompassNames::Get(22.f), ECompassPoint::East);
			TestEq(*this, TEXT("360"), CompassNames::Get(360.f), ECompassPoint::East);
		});

		It("walks the enum with the yaw towards South", [this]()
		{
			TestEq(*this, TEXT("23"), CompassNames::Get(23.f), ECompassPoint::SouthEast);
			TestEq(*this, TEXT("90"), CompassNames::Get(90.f), ECompassPoint::South);
			TestEq(*this, TEXT("180"), CompassNames::Get(180.f), ECompassPoint::West);
			TestEq(*this, TEXT("270"), CompassNames::Get(270.f), ECompassPoint::North);
		});

		It("wraps negative yaws the same way", [this]()
		{
			TestEq(*this, TEXT("-45"), CompassNames::Get(-45.f), ECompassPoint::NorthEast);
			TestEq(*this, TEXT("-180"), CompassNames::Get(-180.f), ECompassPoint::West);
			TestEq(*this, TEXT("-90 matches 270"), CompassNames::Get(-90.f), CompassNames::Get(270.f));
			TestEq(*this, TEXT("-360 matches 0"), CompassNames::Get(-360.f), CompassNames::Get(0.f));
		});

		It("walks through every point exactly once per circle", [this]()
		{
			const ECompassPoint Points[] =
			{
				ECompassPoint::East, ECompassPoint::SouthEast, ECompassPoint::South, ECompassPoint::SouthWest,
				ECompassPoint::West, ECompassPoint::NorthWest, ECompassPoint::North, ECompassPoint::NorthEast
			};
			for (int32 i = 0; i < 8; ++i)
			{
				TestEq(*this, FString::Printf(TEXT("point %d"), i), CompassNames::Get(static_cast<float>(i) * 45.f), Points[i]);
			}
		});
	});
}

#endif
