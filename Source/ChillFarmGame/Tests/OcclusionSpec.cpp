// Specs for the terrain and wood cones, crown-pad opening and leaf garland, using their C++ rules.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "OcclusionRules.h"

using namespace OcclusionRules;

namespace OcclusionSpecPrivate
{
	// A camera 2000 cm back and up from the farmer, looking down at about 55 degrees.
	const FVector3f Farmer(0.f, 0.f, 100.f);
	const FVector3f Camera(-1150.f, 0.f, 1740.f);
	constexpr float Tan = 0.2f;
	constexpr float MinRise = 40.f;

	FShape MakeShape()
	{
		FShape Shape;
		Shape.SoftEdge = 0.3f;
		Shape.DepthSoft = 150.f;
		Shape.FeetZ = 4.f;
		Shape.MinOpacity = 0.2f;
		return Shape;
	}

	FShape MakeWoodShape()
	{
		auto Shape = MakeShape();
		Shape.DepthSoft = 60.f;
		Shape.MinOpacity = 0.1f;
		return Shape;
	}

	float Opacity(const FVector3f& InPixel, float InStrength = 1.f, float InCursorTan = 0.f, const FVector3f& InCursor = FVector3f::ZeroVector)
	{
		return ComputeOpacity(InPixel, Camera, InStrength, FTarget{ Farmer, Tan }, FTarget{ InCursor, InCursorTan }, MakeShape(), MinRise);
	}

	const FVector3f PadForward(1.f, 0.f, 0.f);
	const FTarget PadPawn{ FVector3f(1000.f, 0.f, 0.f), 0.1f };

	float PadOpacity(const FVector3f& InCenter, float InRadius = 50.f, float InStrength = 1.f,
		float InShare = 0.35f, const FTarget& InPawn = PadPawn, const FTarget& InCursor = FTarget{})
	{
		return ComputePadFade(InCenter, InRadius, FVector3f::ZeroVector, PadForward, InStrength,
			InPawn, InCursor, InShare, 0.02f).Opacity;
	}

	// The point InShare of the way from the camera to InTarget.
	FVector3f OnAxis(float InShare, const FVector3f& InTarget = Farmer)
	{
		return Camera + (InTarget - Camera) * InShare;
	}
}

BEGIN_DEFINE_SPEC(FOcclusionSpec, "ChillFarmGame.Player.SeeThrough", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FOcclusionSpec)

void FOcclusionSpec::Define()
{
	using namespace OcclusionSpecPrivate;

	Describe("Fade", [this]()
	{
		It("fades a canopy between the camera and the farmer down to the minimum", [this]()
		{
			TestEqual(TEXT("halfway along the axis"), Opacity(OnAxis(0.5f)), MakeShape().MinOpacity, 1e-4f);
			TestEqual(TEXT("a tree top just in front"), Opacity(OnAxis(0.85f)), MakeShape().MinOpacity, 1e-4f);
		});

		It("leaves alone what is behind the farmer, beside the cone, or with no strength", [this]()
		{
			TestEqual(TEXT("behind"), Opacity(OnAxis(1.3f)), 1.f);
			const auto Beside = OnAxis(0.5f) + FVector3f(0.f, 600.f, 0.f);
			TestEqual(TEXT("well outside the cone"), Opacity(Beside), 1.f);
			TestEqual(TEXT("strength 0"), Opacity(OnAxis(0.5f), 0.f), 1.f);
			TestEqual(TEXT("behind the camera"), Opacity(OnAxis(-0.2f)), 1.f);
		});

		It("fades in over DepthSoft in front of the farmer, not at once", [this]()
		{
			const auto Dir = (Farmer - Camera).GetSafeNormal();
			const auto Near = Opacity(Farmer - Dir * 30.f);
			const auto Mid = Opacity(Farmer - Dir * 90.f);
			TestTrue(FString::Printf(TEXT("partly faded close in front (%.2f, %.2f)"), Near, Mid), Near > Mid && Mid > MakeShape().MinOpacity && Near < 1.f);
		});

		It("has a soft edge: opacity rises steadily from the middle of the cone out", [this]()
		{
			const auto Middle = OnAxis(0.5f);
			const auto Along = (Middle - Camera).Length();
			auto Previous = 0.f;
			for (auto Share = 0.f; Share <= 1.2f; Share += 0.05f)
			{
				const auto Value = Opacity(Middle + FVector3f(0.f, Along * Tan * Share, 0.f));
				if (!TestTrue(FString::Printf(TEXT("never drops at %.2f of the radius"), Share), Value >= Previous - 1e-5f)) break;
				Previous = Value;
			}
			TestEqual(TEXT("whole at the edge"), Previous, 1.f);
		});

		It("keeps the ground at the farmer's feet and grass below MinRise", [this]()
		{
			const auto Shape = MakeShape();
			const auto Dir = (Farmer - Camera).GetSafeNormal();
			// A spot 3 m in front of the farmer along the view: low there, it is grass in the cone's
			// lower half; 2 m up, it is a canopy in the cone's middle.
			auto Grass = Farmer - Dir * 300.f;
			Grass.Z = Shape.FeetZ + MinRise - 14.f;
			auto Canopy = Grass;
			Canopy.Z = 200.f;
			TestEqual(TEXT("grass at the feet stays"), Opacity(Grass), 1.f);
			TestEqual(TEXT("a canopy over the same spot fades"), Opacity(Canopy), Shape.MinOpacity, 1e-4f);
		});
	});

	Describe("Cursor", [this]()
	{
		It("fades what is in front of the point under the cursor, and only when it is on", [this]()
		{
			const auto Cursor = FVector3f(800.f, 900.f, 4.f);
			const auto Tree = OnAxis(0.8f, Cursor);
			TestEqual(TEXT("off"), Opacity(Tree), 1.f);
			TestTrue(TEXT("on"), Opacity(Tree, 1.f, 0.1f, Cursor) < 1.f);
		});
	});

	Describe("Tree wood", [this]()
	{
		It("leaves the minimum opacity in the cone and keeps wood behind the target solid", [this]()
		{
			const auto Shape = MakeWoodShape();
			const auto Pawn = FTarget{ Farmer, TanForScreenFraction(0.3f, 55.f, 16.f / 9.f) };
			const auto WoodOpacity = [&](const FVector3f& InPoint)
			{
				return ComputeOpacity(InPoint, Camera, 1.f, Pawn, FTarget{}, Shape, TreeWoodMinRise);
			};
			const auto Middle = OnAxis(0.5f);
			const auto Radius = (Middle - Camera).Length() * Pawn.TanHalfAngle;
			const auto MinOpacity = WoodOpacity(Farmer - (Farmer - Camera).GetSafeNormal() * Shape.DepthSoft);
			TestTrue(TEXT("the cone never drops below the minimum"), WoodOpacity(Middle) >= Shape.MinOpacity - 1e-6f);
			TestEqual(TEXT("wood reaches the minimum within 60 cm in front"), MinOpacity, 0.1f, 1e-4f);
			TestEqual(TEXT("behind stays solid"), WoodOpacity(OnAxis(1.01f)), 1.f);
			TestTrue(TEXT("fades past the old radius"), WoodOpacity(Middle + FVector3f(0.f, Radius * 0.85f, 0.f)) < 1.f);
			TestEqual(TEXT("solid past the widened radius"),
				WoodOpacity(Middle + FVector3f(0.f, Radius * 1.05f, 0.f)), 1.f);
			const auto Boots = FVector3f(-130.f, 0.f, Shape.FeetZ + 20.f);
			TestTrue(TEXT("wood over the boots fades"), WoodOpacity(Boots) < 1.f);
			TestEqual(TEXT("ground at the feet stays solid"), WoodOpacity(FVector3f(Boots.X, Boots.Y, Shape.FeetZ)), 1.f);
		});

		It("fades wood in front of the cursor alone and keeps wood at the rise threshold solid", [this]()
		{
			const auto Shape = MakeWoodShape();
			const auto Cursor = FTarget{ FVector3f(800.f, 900.f, Shape.FeetZ),
				TanForScreenFraction(0.1f, 55.f, 16.f / 9.f) };
			const auto Front = OnAxis(0.7f, Cursor.Location);
			auto Low = OnAxis(1.f - TreeWoodMinRise / (Camera.Z - Cursor.Location.Z), Cursor.Location);
			Low.Z = Shape.FeetZ + TreeWoodMinRise;
			TestEqual(TEXT("cursor cone reaches the minimum"),
				ComputeOpacity(Front, Camera, 1.f, FTarget{}, Cursor, Shape, TreeWoodMinRise),
				Shape.MinOpacity, 1e-4f);
			TestTrue(TEXT("low point is inside the cone"),
				ComputeOpacity(Low, Camera, 1.f, FTarget{}, Cursor, Shape, 0.f) < 1.f);
			TestEqual(TEXT("rise threshold stays solid"),
				ComputeOpacity(Low, Camera, 1.f, FTarget{}, Cursor, Shape, TreeWoodMinRise), 1.f);
		});
	});

	Describe("Tree pads", [this]()
	{
		It("fully parts a pad between the camera and the farmer", [this]()
		{
			TestEqual(TEXT("front and centred"), PadOpacity(FVector3f(500.f, 0.f, 0.f)), 0.f);
		});

		It("keeps pads behind the farmer, behind the camera or well to the side", [this]()
		{
			TestEqual(TEXT("behind farmer"), PadOpacity(FVector3f(1100.f, 0.f, 0.f)), 1.f);
			TestEqual(TEXT("behind camera"), PadOpacity(FVector3f(-500.f, 0.f, 0.f)), 1.f);
			TestEqual(TEXT("to the side"), PadOpacity(FVector3f(500.f, 300.f, 0.f)), 1.f);
		});

		It("keeps unbaked vertices and respects strength zero", [this]()
		{
			const auto Center = FVector3f(500.f, 0.f, 0.f);
			TestEqual(TEXT("radius zero"), PadOpacity(Center, 0.f), 1.f);
			TestEqual(TEXT("strength zero"), PadOpacity(Center, 50.f, 0.f), 1.f);
		});

		It("requires the chosen share of the projected diameter to overlap", [this]()
		{
			// Projected radii are both 0.10, and the centres are 0.12 apart: 40% of the diameter overlaps.
			const auto Center = FVector3f(500.f, 60.f, 0.f);
			TestEqual(TEXT("25% required"), PadOpacity(Center, 50.f, 1.f, 0.25f), 0.f);
			TestEqual(TEXT("50% required"), PadOpacity(Center, 50.f, 1.f, 0.5f), 1.f);

			const auto SmallOpening = FTarget{ PadPawn.Location, 0.025f };
			TestEqual(TEXT("opening too small even at the centre"),
				PadOpacity(FVector3f(500.f, 0.f, 0.f), 50.f, 1.f, 0.5f, SmallOpening), 1.f);
		});

		It("transitions monotonically at the overlap and depth boundaries", [this]()
		{
			auto Previous = 0.f;
			for (int32 Offset = 50; Offset <= 70; ++Offset)
			{
				const auto Opacity = PadOpacity(FVector3f(500.f, static_cast<float>(Offset), 0.f));
				TestTrue(TEXT("opacity rises outward"), Opacity >= Previous);
				Previous = Opacity;
			}
			const auto MidEdge = PadOpacity(FVector3f(500.f, 60.f, 0.f));
			const auto NearTarget = PadOpacity(FVector3f(995.f, 0.f, 0.f));
			const auto FurtherFromTarget = PadOpacity(FVector3f(985.f, 0.f, 0.f));
			TestTrue(TEXT("edge is partly dithered"), MidEdge > 0.f && MidEdge < 1.f);
			TestEqual(TEXT("solid past the edge"), Previous, 1.f);
			TestTrue(TEXT("depth fades gradually"),
				FurtherFromTarget > 0.f && NearTarget > FurtherFromTarget && NearTarget < 1.f);
			TestEqual(TEXT("solid at target depth"), PadOpacity(FVector3f(1000.f, 0.f, 0.f)), 1.f);
		});

		It("parts a pad on an off-centre cursor ray with the farmer opening off", [this]()
		{
			const auto Cursor = FTarget{ FVector3f(1000.f, 300.f, 0.f), 0.05f };
			const auto Center = FVector3f(500.f, 150.f, 0.f);
			TestEqual(TEXT("cursor off"), PadOpacity(Center, 50.f, 1.f, 0.35f, FTarget{}), 1.f);
			TestEqual(TEXT("cursor on"), PadOpacity(Center, 50.f, 1.f, 0.35f, FTarget{}, Cursor), 0.f);
		});

		It("parts a nearby wide pad under the default cursor opening", [this]()
		{
			const auto Opening = TanForScreenFraction(0.12f, 55.f, 16.f / 9.f);
			const auto Cursor = FTarget{ FVector3f(1000.f, 300.f, 0.f), Opening };
			const auto Transition = TanForScreenFraction(0.035f, 55.f, 16.f / 9.f);
			constexpr float Radius = 100.f;
			constexpr float Depth = 700.f;
			TestTrue(TEXT("the old 35% rule would reject this pad even on the ray"), Opening < 0.35f * Radius / Depth);
			const auto Center = FVector3f(Depth, 210.f, 0.f);
			const auto OpacityAt = [&](const FVector3f& InCenter)
			{
				return ComputePadFade(InCenter, Radius, FVector3f::ZeroVector, PadForward, 1.f, FTarget{},
					Cursor, 0.35f, Transition).Opacity;
			};
			TestEqual(TEXT("cursor on the centre"), OpacityAt(Center), 0.f);
			TestEqual(TEXT("cursor on the edge"), OpacityAt(Center + FVector3f(0.f, Radius, 0.f)), 0.f);
			TestEqual(TEXT("cursor misses the pad"), OpacityAt(Center + FVector3f(0.f, 150.f, 0.f)), 1.f);
			TestEqual(TEXT("behind the cursor hit"), OpacityAt(FVector3f(1100.f, 330.f, 0.f)), 1.f);
		});
	});

	Describe("Leaf garland", [this]()
	{
		It("keeps capped leaves within reach of the four-slot search", [this]()
		{
			constexpr float Slice = UE_TWO_PI / LeafSlotCount;
			// Each leaf fits in a disc of radius HalfLength. The nearest disc has the greatest angular reach.
			const auto LeafReach = FMath::Asin(LeafHalfLengthCap / LeafMinRadius);
			TestTrue(TEXT("maximum jitter plus leaf reach is less than two slices"),
				LeafSlotJitter * Slice + LeafReach < 2.f * Slice);
		});

		It("varies the sparse ring by tree seed and preserves it across translation and zoom", [this]()
		{
			const auto Opening = TanForScreenFraction(0.42f, 55.f, 16.f / 9.f);
			const auto Length = TanForScreenFraction(0.075f, 55.f, 16.f / 9.f);
			constexpr float Amount = 0.65f;
			constexpr uint32 Seed = 12345u;
			constexpr uint32 OtherSeed = 54321u;
			const auto Origin = FVector3f::ZeroVector;
			const auto Travel = FVector3f(512.f, -128.f, 256.f);
			const auto Pawn = FTarget{ FVector3f(1024.f, 64.f, -32.f), Opening };
			const auto MovedPawn = FTarget{ Pawn.Location + Travel, Opening };
			const auto FarPawn = FTarget{ Pawn.Location * 2.f, Opening };
			const auto Center = Pawn.Location * 0.5f;
			const auto Pad = ComputePadFade(Center, 50.f, Origin, PadForward, 1.f, Pawn, FTarget{}, 0.35f, 0.02f);
			const auto CursorPad = ComputePadFade(Center, 50.f, Origin, PadForward, 1.f, FTarget{}, Pawn, 0.35f, 0.02f);
			TestEqual(TEXT("farmer pad is parted"), Pad.Opacity, 0.f);
			TestEqual(TEXT("cursor pad is parted"), CursorPad.Opacity, 0.f);
			auto bHasInside = false;
			auto bHasOutside = false;
			auto bHasWhenOff = false;
			auto bMovesWithFarmer = true;
			auto bKeepsScreenSize = true;
			auto bDiffersBySeed = false;
			int32 Kept = 0;
			for (int32 Y = -30; Y <= 30; ++Y)
			{
				for (int32 X = -30; X <= 30; ++X)
				{
					const auto Offset = FVector3f(0.f, X * Opening / 20.f, Y * Opening / 20.f);
					const auto Point = Center + Offset * 512.f;
					const auto bKept = KeepsLeaf(Point, Origin, PadForward, Pawn, Pad, Amount, Length, Seed);
					bHasWhenOff |= KeepsLeaf(Point, Origin, PadForward, Pawn, Pad, 0.f, Length, Seed);
					bDiffersBySeed |= bKept != KeepsLeaf(Point, Origin, PadForward, Pawn, Pad, Amount, Length,
						OtherSeed);
					bMovesWithFarmer &= bKept == KeepsLeaf(Point + Travel, Travel, PadForward, MovedPawn,
						Pad, Amount, Length, Seed);
					bKeepsScreenSize &= bKept == KeepsLeaf(Point * 2.f, Origin, PadForward, FarPawn,
						Pad, Amount, Length, Seed);
					if (!bKept) continue;

					++Kept;
					const auto Radius = Offset.Length() / Opening;
					bHasInside |= Radius < 0.75f;
					bHasOutside |= Radius > 1.35f;
					if (Kept != 1) continue;
					TestTrue(TEXT("also kept on a pad in transition"),
						KeepsLeaf(Point, Origin, PadForward, Pawn, FPadFade{ 0.5f, 0.5f }, Amount, Length, Seed));
					TestFalse(TEXT("cursor-only pad"),
						KeepsLeaf(Point, Origin, PadForward, Pawn, CursorPad, Amount, Length, Seed));
					TestFalse(TEXT("solid pad"),
						KeepsLeaf(Point, Origin, PadForward, Pawn, FPadFade{}, Amount, Length, Seed));
					TestFalse(TEXT("baked wood"),
						KeepsLeaf(Point, Origin, PadForward, Pawn, FPadFade{ -1.f, 0.f }, Amount, Length, Seed));
				}
			}
			TestTrue(TEXT("the default amount keeps a few leaf pixels"), Kept > 0 && Kept < 100);
			TestFalse(TEXT("clear inside the ring"), bHasInside);
			TestFalse(TEXT("clear outside the ring"), bHasOutside);
			TestFalse(TEXT("amount zero clears the ring"), bHasWhenOff);
			TestTrue(TEXT("different seeds give different masks"), bDiffersBySeed);
			TestTrue(TEXT("camera and farmer translation preserve the mask for the same seed"), bMovesWithFarmer);
			TestTrue(TEXT("doubling the zoom distance preserves the mask on screen"), bKeepsScreenSize);
		});
	});

	Describe("Screen size", [this]()
	{
		It("covers the same share of the screen near and far, because the cone starts at the camera", [this]()
		{
			// The edge of the cone, measured as an angle from the camera, is the same at any distance.
			const float TanA = TanForScreenFraction(0.2f, 55.f, 16.f / 9.f);
			const float HalfVertical = FMath::Tan(FMath::DegreesToRadians(27.5f)) / (16.f / 9.f);
			TestEqual(TEXT("a fifth of the half height"), TanA / HalfVertical, 0.2f, 1e-4f);
			TestEqual(TEXT("nothing for 0"), TanForScreenFraction(0.f, 55.f, 1.5f), 0.f);
		});
	});
}

#endif
