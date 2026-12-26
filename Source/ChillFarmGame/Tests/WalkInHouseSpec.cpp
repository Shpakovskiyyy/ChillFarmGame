// The house the farmer can walk into: its parts and which make way for the camera. Run ChillFarmGame.WorldGeneration.WalkInHouse

#include "TileTestUtils.h"
#include "WalkInHouse.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace TileTestUtils;

namespace WalkInHouseSpecPrivate
{
	using namespace WalkInHouse;

	constexpr int32 HouseTiles = 8;
	constexpr int32 AllSizes[] = { 6, 7, 8, 10 };
	constexpr double HouseTileSize = 100.0;

	bool CoversPoint(const FHousePart& InPart, const FVector& InPoint)
	{
		const auto Offset = (InPoint - InPart.Centre).GetAbs();
		return Offset.X < InPart.HalfSize.X && Offset.Y < InPart.HalfSize.Y && Offset.Z < InPart.HalfSize.Z;
	}
}

BEGIN_DEFINE_SPEC(FWalkInHouseSpec, "ChillFarmGame.WorldGeneration.WalkInHouse", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWalkInHouseSpec)

void FWalkInHouseSpec::Define()
{
	using namespace WalkInHouseSpecPrivate;

	for (const auto Tiles : AllSizes)
	{
		It(FString::Printf(TEXT("leaves the door and the way to the middle free at %d tiles"), Tiles), [this, Tiles]()
		{
			const auto Half = GetHalfWidth(Tiles, HouseTileSize);
			constexpr double FarmerRadius = 42.0;
			for (const auto& Part : MakeParts(Tiles, HouseTileSize))
			{
				if (Part.Part == EPart::Roof || Part.Part == EPart::Floor) continue;
				for (double Y = 0.0; Y <= Half + 50.0; Y += 10.0)
				{
					for (const auto Side : { -FarmerRadius, 0.0, FarmerRadius })
					{
						for (const auto Height : { 10.0, 100.0, 190.0 })
						{
							if (CoversPoint(Part, FVector(Side, Y, FloorHeight + Height))) AddError(FString::Printf(TEXT("A part at %s blocks the way in"), *Part.Centre.ToString()));
						}
					}
				}
			}
		});

		It(FString::Printf(TEXT("stays on its tiles, except for the roof, at %d tiles"), Tiles), [this, Tiles]()
		{
			const auto Edge = Tiles * HouseTileSize / 2.0;
			for (const auto& Part : MakeParts(Tiles, HouseTileSize))
			{
				if (Part.Part == EPart::Roof) continue;
				TestTrue(TEXT("On its tiles"), FMath::Abs(Part.Centre.X) + Part.HalfSize.X <= Edge && FMath::Abs(Part.Centre.Y) + Part.HalfSize.Y <= Edge);
			}
		});
	}

	It("stands its lamp on the table, lighting the room from inside the walls", [this]()
	{
		for (const auto Tiles : AllSizes)
		{
			const auto Parts = MakeParts(Tiles, HouseTileSize);
			const auto* Glass = Parts.FindByPredicate([](const FHousePart& Part) { return Part.Part == EPart::Lamp; });
			if (!TestTrue(TEXT("A lamp"), Glass != nullptr)) return;
			const auto Below = Glass->Centre - FVector(0.0, 0.0, 30.0);
			TestTrue(TEXT("On the table"), Parts.ContainsByPredicate([&Below](const FHousePart& Part) { return Part.Part == EPart::Furniture && CoversPoint(Part, Below); }));
			const auto Light = GetLightSpot(Tiles, HouseTileSize);
			const auto Inner = GetHalfWidth(Tiles, HouseTileSize) - WallThickness;
			TestTrue(TEXT("In the room"), FMath::Abs(Light.X) < Inner && FMath::Abs(Light.Y) < Inner && Light.Z < FloorHeight + WallHeight);
			TestFalse(TEXT("In nothing"), Parts.ContainsByPredicate([&Light](const FHousePart& Part) { return CoversPoint(Part, Light); }));
		}
	});

	It("opens the roof and the walls on the camera's side", [this]()
	{
		const auto Half = GetHalfWidth(HouseTiles, HouseTileSize);
		const FVector Camera(-900.0, 900.0, 1400.0);
		TestTrue(TEXT("Roof"), MakesWay(EPart::Roof, ESide::Front, Camera, Half));
		TestTrue(TEXT("Front"), MakesWay(EPart::HighWall, ESide::Front, Camera, Half));
		TestTrue(TEXT("Left"), MakesWay(EPart::HighWall, ESide::Left, Camera, Half));
		TestFalse(TEXT("Back"), MakesWay(EPart::HighWall, ESide::Back, Camera, Half));
		TestFalse(TEXT("Right"), MakesWay(EPart::HighWall, ESide::Right, Camera, Half));
		TestFalse(TEXT("The low wall stays"), MakesWay(EPart::LowWall, ESide::Front, Camera, Half));
		TestFalse(TEXT("Furniture stays"), MakesWay(EPart::Furniture, ESide::Front, Camera, Half));
	});

	It("keeps the room closed around a camera inside it", [this]()
	{
		const auto Half = GetHalfWidth(HouseTiles, HouseTileSize);
		const FVector Camera(0.0, 200.0, 180.0);
		TestFalse(TEXT("Roof"), MakesWay(EPart::Roof, ESide::Front, Camera, Half));
		for (const auto Side : { ESide::Front, ESide::Back, ESide::Left, ESide::Right }) TestFalse(TEXT("Wall"), MakesWay(EPart::HighWall, Side, Camera, Half));
	});

	It("does not flicker in the doorway", [this]()
	{
		const auto Half = GetHalfWidth(HouseTiles, HouseTileSize);
		const FVector Doorway(0.0, Half + LeaveMargin / 2.0, 0.0);
		TestFalse(TEXT("Not in yet"), IsInside(Doorway, Half, false));
		TestTrue(TEXT("Not out yet"), IsInside(Doorway, Half, true));
		TestFalse(TEXT("Out"), IsInside(FVector(0.0, Half + LeaveMargin + 1.0, 0.0), Half, true));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
