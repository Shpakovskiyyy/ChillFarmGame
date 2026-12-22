// Specs for the opening cut around the farmer and cursor, using their C++ rules.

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
	constexpr float FeetZ = 4.f;
	constexpr float MinRise = 40.f;
	constexpr float OpeningRadius = 130.f;

	bool Cut(const FVector3f& InPixel, float InStrength = 1.f, const FOpening& InPawn = FOpening{ Farmer, OpeningRadius, Farmer.Z - FeetZ },
		const FOpening& InCursor = FOpening{}, float InScallop = 0.f, const FVector3f& InCamera = Camera,
		bool bInKeepBelowFeet = false)
	{
		return IsCut(InPixel, InCamera, InStrength, InPawn, InCursor, FOpeningShape{ InScallop, FeetZ }, MinRise, bInKeepBelowFeet);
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

	Describe("Opening", [this]()
	{
		It("cuts what covers the farmer from boots to hat, however near the lens it is", [this]()
		{
			for (const auto Share : { 0.1f, 0.5f, 0.85f })
			{
				TestTrue(TEXT("middle"), Cut(OnAxis(Share)));
				TestTrue(TEXT("hat"), Cut(OnAxis(Share, Farmer + FVector3f(0.f, 0.f, 90.f))));
				TestTrue(TEXT("boots"), Cut(OnAxis(Share, Farmer - FVector3f(0.f, 0.f, 90.f))));
			}
		});

		It("leaves alone what is behind, beside or right at the farmer, behind the camera, or with no strength", [this]()
		{
			TestFalse(TEXT("behind"), Cut(OnAxis(1.3f)));
			TestFalse(TEXT("closer than the front margin"), Cut(Farmer - (Farmer - Camera).GetSafeNormal() * 30.f));
			TestFalse(TEXT("behind the camera"), Cut(OnAxis(-0.2f)));
			TestFalse(TEXT("beside"), Cut(OnAxis(0.85f, Farmer + FVector3f(0.f, OpeningRadius * 1.3f, 0.f))));
			TestFalse(TEXT("strength 0"), Cut(OnAxis(0.5f), 0.f));
			TestFalse(TEXT("radius 0"), Cut(OnAxis(0.5f), 1.f, FOpening{}));
		});

		It("keeps the same size around the farmer at any zoom", [this]()
		{
			for (const auto Zoom : { 0.5f, 1.f, 1.8f })
			{
				const auto Eye = Farmer + (Camera - Farmer) * Zoom;
				const auto Toward = [&Eye](float InSide)
				{
					return Eye + (Farmer + FVector3f(0.f, InSide, 0.f) - Eye) * 0.8f;
				};
				TestTrue(TEXT("inside"), Cut(Toward(OpeningRadius * 0.95f), 1.f, FOpening{ Farmer, OpeningRadius, 96.f }, FOpening{}, 0.f, Eye));
				TestFalse(TEXT("outside"), Cut(Toward(OpeningRadius * 1.05f), 1.f, FOpening{ Farmer, OpeningRadius, 96.f }, FOpening{}, 0.f, Eye));
			}
		});

		It("scallops the outline without cutting far in or out", [this]()
		{
			constexpr float Scallop = 0.12f;
			const auto Target = FOpening{ Farmer, OpeningRadius, 0.f };
			const auto Dir = (Farmer - Camera).GetSafeNormal();
			const auto Right = FVector3f(0.f, 1.f, 0.f);
			const auto Up = FVector3f::CrossProduct(Dir, Right);
			int32 Inside = 0;
			constexpr int32 Steps = 180;
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				const auto Angle = UE_TWO_PI * Step / Steps;
				const auto Around = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
				const auto At = [&](float InShare) { return OnAxis(0.8f, Farmer + Around * (OpeningRadius * InShare)); };
				TestTrue(TEXT("always open well inside"), Cut(At(0.9f), 1.f, Target, FOpening{}, Scallop));
				TestFalse(TEXT("always whole well outside"), Cut(At(1.25f), 1.f, Target, FOpening{}, Scallop));
				if (Cut(At(1.07f), 1.f, Target, FOpening{}, Scallop)) ++Inside;
			}
			TestTrue(TEXT("the outline waves in between"), Inside > 0 && Inside < Steps);
		});

		It("keeps the ground and grass at the farmer's feet", [this]()
		{
			auto Grass = Farmer - (Farmer - Camera).GetSafeNormal() * 150.f;
			Grass.Z = FeetZ + MinRise - 1.f;
			auto Leaf = Grass;
			Leaf.Z = FeetZ + MinRise + 60.f;
			TestFalse(TEXT("grass"), Cut(Grass));
			TestTrue(TEXT("a leaf over it"), Cut(Leaf));
		});

		It("keeps a bank whole where the view would pass under the farmer's feet", [this]()
		{
			const auto Pawn = FOpening{ Farmer, OpeningRadius, Farmer.Z - FeetZ };
			const auto Under = OnAxis(0.7f, FVector3f(0.f, 0.f, FeetZ - 60.f));
			TestTrue(TEXT("a tree there is cut"), Cut(Under));
			TestFalse(TEXT("a bank is not"), Cut(Under, 1.f, Pawn, FOpening{}, 0.f, Camera, true));
			TestTrue(TEXT("a bank over the body is"), Cut(OnAxis(0.7f), 1.f, Pawn, FOpening{}, 0.f, Camera, true));
		});

		It("cuts a trunk beside the farmer right through when it is rooted on the camera's side", [this]()
		{
			const auto Pawn = [](const FVector3f& InRoot)
			{
				return FOpening{ Farmer, OpeningRadius, Farmer.Z - FeetZ, TreeFrontMargin(InRoot, Camera, Farmer, 40.f) };
			};
			const auto Bark = FVector3f(-20.f, 60.f, 100.f);
			TestTrue(TEXT("rooted in front"), Cut(Bark, 1.f, Pawn(FVector3f(-30.f, 60.f, FeetZ))));
			TestFalse(TEXT("rooted behind"), Cut(Bark, 1.f, Pawn(FVector3f(30.f, 60.f, FeetZ))));
		});

		It("opens around the cursor's ground point only when it is on", [this]()
		{
			const auto Point = FVector3f(800.f, 900.f, FeetZ);
			const auto Tree = OnAxis(0.8f, Point);
			TestFalse(TEXT("off"), Cut(Tree));
			TestTrue(TEXT("on"), Cut(Tree, 1.f, FOpening{}, FOpening{ Point, 80.f, 0.f }));
		});
	});

	Describe("Leaf rim", [this]()
	{
		// A flat crown at the target's depth, with the target at InTarget on it.
		const auto At = [](const FVector2f& InPoint, const FVector2f& InTarget, const FLeafShape& InShape = FLeafShape())
		{
			return ComputeLeafRim(InPoint, InTarget - InPoint, 1.f, OpeningRadius, 0.f, InShape);
		};

		It("keeps leaves near the opening's edge only, with gaps between them", [this, At]()
		{
			int32 Rim = 0;
			int32 Kept = 0;
			for (int32 Y = -240; Y <= 240; Y += 4)
			{
				for (int32 X = -240; X <= 240; X += 4)
				{
					const auto Point = FVector2f(X, Y);
					const auto Distance = Point.Length();
					const auto Leaf = At(Point, FVector2f::ZeroVector);
					if (Distance < OpeningRadius - 60.f || Distance > OpeningRadius + 65.f)
					{
						if (!TestFalse(TEXT("clear by the farmer and out on the crown"), Leaf.bLeaf)) return;
						continue;
					}
					if (FMath::Abs(Distance - OpeningRadius) > 15.f) continue;
					++Rim;
					if (Leaf.bLeaf) ++Kept;
				}
			}
			TestTrue(TEXT("leaves on the rim"), Kept > Rim / 5);
			TestTrue(TEXT("gaps on the rim"), Kept < Rim * 9 / 10);
		});

		It("keeps leaves in place on the tree while the farmer takes a small step", [this, At]()
		{
			int32 Same = 0;
			int32 Kept = 0;
			for (int32 Step = 0; Step < 720; ++Step)
			{
				const auto Angle = UE_TWO_PI * Step / 720.f;
				const auto Point = FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * OpeningRadius;
				if (!At(Point, FVector2f::ZeroVector).bLeaf) continue;
				++Kept;
				if (At(Point, FVector2f(3.f, 0.f)).bLeaf) ++Same;
			}
			TestTrue(TEXT("nearly every leaf pixel stays"), Kept > 0 && Same > Kept * 7 / 10);
		});

		It("opens a small tree less, but always enough for the farmer", [this]()
		{
			TestEqual(TEXT("wide oak"), ComputeTreeOpening(130.f, 300.f), 130.f);
			TestEqual(TEXT("birch"), ComputeTreeOpening(130.f, 120.f), 72.f, 0.01f);
			TestEqual(TEXT("sapling"), ComputeTreeOpening(130.f, 50.f), MinTreeOpening);
			TestEqual(TEXT("shoulder view"), ComputeTreeOpening(40.f, 120.f), 40.f);
			TestEqual(TEXT("off"), ComputeTreeOpening(0.f, 120.f), 0.f);
		});

		It("halves the leaves of a tree near the lens in steps, so they never swim", [this]()
		{
			TestEqual(TEXT("at the farmer"), ComputeLeafLength(46.f, 1.f), 46.f);
			TestEqual(TEXT("farm view"), ComputeLeafLength(46.f, 1.5f), 46.f);
			TestEqual(TEXT("half way"), ComputeLeafLength(46.f, 2.f), 23.f, 0.01f);
			TestEqual(TEXT("same step"), ComputeLeafLength(46.f, 3.f), 23.f, 0.01f);
			TestEqual(TEXT("next step"), ComputeLeafLength(46.f, 4.f), 11.5f, 0.01f);
			TestEqual(TEXT("at the lens"), ComputeLeafLength(46.f, 1000.f), 46.f / 16.f, 0.01f);
		});

		It("makes sprigs for needles, narrower than leaves", [this, At]()
		{
			auto Needles = FLeafShape();
			Needles.Style = ERimStyle::Needles;
			int32 Leaves = 0;
			int32 Sprigs = 0;
			for (int32 Y = -200; Y <= 200; Y += 4)
			{
				for (int32 X = -200; X <= 200; X += 4)
				{
					const auto Point = FVector2f(X, Y);
					if (At(Point, FVector2f::ZeroVector).bLeaf) ++Leaves;
					if (At(Point, FVector2f::ZeroVector, Needles).bLeaf) ++Sprigs;
				}
			}
			TestTrue(TEXT("sprigs"), Sprigs > Leaves / 5);
			TestTrue(TEXT("less cover than leaves"), Sprigs < Leaves);
		});

		It("keeps the plain style's edge clean", [this, At]()
		{
			auto Plain = FLeafShape();
			Plain.Style = ERimStyle::Plain;
			for (int32 X = 60; X <= 200; ++X) TestFalse(TEXT("no leaf"), At(FVector2f(X, 0.f), FVector2f::ZeroVector, Plain).bLeaf);
		});

		It("draws nothing with no length or no strength", [this, At]()
		{
			for (int32 X = 100; X <= 180; ++X)
			{
				const auto Point = FVector2f(X, 0.f);
				TestFalse(TEXT("length 0"), At(Point, FVector2f::ZeroVector, FLeafShape{ 0.f, 0.5f, 0.25f, 1.f }).bLeaf);
				TestFalse(TEXT("strength 0"), At(Point, FVector2f::ZeroVector, FLeafShape{ 45.f, 0.5f, 0.25f, 0.f }).bLeaf);
			}
		});
	});
}

#endif
