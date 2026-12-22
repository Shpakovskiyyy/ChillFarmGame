// Fence joining shapes: neighbour masks and the shape a mask describes.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FenceShape.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFenceShapeSpec, "ChillFarmGame.Farming.FenceShape", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFenceShapeSpec)

void FFenceShapeSpec::Define()
{
	Describe("GetMask", [this]()
	{
		It("counts only the four orthogonal neighbours", [this]()
		{
			const FIntPoint Tile(5, 5);
			TestEq(*this, TEXT("No neighbours"), FenceShape::GetMask(Tile, {}), (uint8)0);
			TestEq(*this, TEXT("North neighbour"), FenceShape::GetMask(Tile, { FIntPoint(5, 4) }), (uint8)1);
			TestEq(*this, TEXT("East and west neighbours"), FenceShape::GetMask(Tile, { FIntPoint(6, 5), FIntPoint(4, 5) }), (uint8)10);
			TestEq(*this, TEXT("All four neighbours"), FenceShape::GetMask(Tile,
				{ FIntPoint(5, 4), FIntPoint(6, 5), FIntPoint(5, 6), FIntPoint(4, 5) }), (uint8)15);
		});

		It("ignores a diagonal neighbour", [this]()
		{
			TestEq(*this, TEXT("Diagonal only"), FenceShape::GetMask(FIntPoint(5, 5), { FIntPoint(6, 6) }), (uint8)0);
			TestEq(*this, TEXT("Diagonals all round"), FenceShape::GetMask(FIntPoint(5, 5),
				{ FIntPoint(6, 4), FIntPoint(6, 6), FIntPoint(4, 4), FIntPoint(4, 6) }), (uint8)0);
		});
	});

	Describe("GetYaw", [this]()
	{
		It("turns every mask as the table in the plan says", [this]()
		{
			const int32 Expected[] = { 0, 0, 90, 0, 180, 0, 90, 0, 270, 270, 90, 270, 180, 180, 90, 0 };
			for (int32 Mask = 0; Mask < UE_ARRAY_COUNT(Expected); ++Mask)
			{
				TestEq(*this, FString::Printf(TEXT("Mask %d"), Mask), FenceShape::GetYaw(static_cast<uint8>(Mask)), Expected[Mask]);
			}
		});

		It("turns the shape at yaw 0 onto exactly the mask's sides", [this]()
		{
			const TMap<EFenceShape, uint8> Straight = { { EFenceShape::Post, 0 }, { EFenceShape::End, 1 }, { EFenceShape::Straight, 5 },
				{ EFenceShape::Corner, 3 }, { EFenceShape::Tee, 7 }, { EFenceShape::Cross, 15 } };
			for (int32 Mask = 0; Mask < 16; ++Mask)
			{
				int32 Turned = Straight[FenceShape::GetShape(static_cast<uint8>(Mask))];
				for (int32 Yaw = FenceShape::GetYaw(static_cast<uint8>(Mask)); Yaw > 0; Yaw -= 90) Turned = ((Turned << 1) | (Turned >> 3)) & 0x0F;
				TestEq(*this, FString::Printf(TEXT("Sides of mask %d"), Mask), Turned, Mask);
			}
		});

		It("ignores the bits above the low four", [this]()
		{
			TestEq(*this, TEXT("0xF6"), FenceShape::GetYaw(0xF6), FenceShape::GetYaw(0x06));
		});
	});

	Describe("GetShape", [this]()
	{
		It("matches every mask value the design lists", [this]()
		{
			TestEq(*this, TEXT("0 neighbours"), (uint8)FenceShape::GetShape(0), (uint8)EFenceShape::Post);
			TestEq(*this, TEXT("North only"), (uint8)FenceShape::GetShape(1), (uint8)EFenceShape::End);
			TestEq(*this, TEXT("West only"), (uint8)FenceShape::GetShape(8), (uint8)EFenceShape::End);
			TestEq(*this, TEXT("North and south"), (uint8)FenceShape::GetShape(5), (uint8)EFenceShape::Straight);
			TestEq(*this, TEXT("East and west"), (uint8)FenceShape::GetShape(10), (uint8)EFenceShape::Straight);
			TestEq(*this, TEXT("North and east"), (uint8)FenceShape::GetShape(3), (uint8)EFenceShape::Corner);
			TestEq(*this, TEXT("North and west"), (uint8)FenceShape::GetShape(9), (uint8)EFenceShape::Corner);
			TestEq(*this, TEXT("Three neighbours"), (uint8)FenceShape::GetShape(7), (uint8)EFenceShape::Tee);
			TestEq(*this, TEXT("Three neighbours, other side"), (uint8)FenceShape::GetShape(14), (uint8)EFenceShape::Tee);
			TestEq(*this, TEXT("Four neighbours"), (uint8)FenceShape::GetShape(15), (uint8)EFenceShape::Cross);
			TestEq(*this, TEXT("High bits only"), (uint8)FenceShape::GetShape(16), (uint8)EFenceShape::Post);
		});
	});
}

#endif
