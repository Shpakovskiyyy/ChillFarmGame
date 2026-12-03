// Specs for the see-through fade (OcclusionRules::ComputeOpacity, the C++ twin of the materials'
// HLSL): what lies in the cone between the camera and the farmer fades, what is behind, beside or under
// the farmer's feet does not, and the clear circle is the same size on screen at any zoom.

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

	float Opacity(const FVector3f& InPixel, float InStrength = 1.f, float InCursorTan = 0.f, const FVector3f& InCursor = FVector3f::ZeroVector)
	{
		return ComputeOpacity(InPixel, Camera, InStrength, FTarget{ Farmer, Tan }, FTarget{ InCursor, InCursorTan }, MakeShape(), MinRise);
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
			const FVector3f Beside = OnAxis(0.5f) + FVector3f(0.f, 600.f, 0.f);
			TestEqual(TEXT("well outside the cone"), Opacity(Beside), 1.f);
			TestEqual(TEXT("strength 0"), Opacity(OnAxis(0.5f), 0.f), 1.f);
			TestEqual(TEXT("behind the camera"), Opacity(OnAxis(-0.2f)), 1.f);
		});

		It("fades in over DepthSoft in front of the farmer, not at once", [this]()
		{
			const FVector3f Dir = (Farmer - Camera).GetSafeNormal();
			const float Near = Opacity(Farmer - Dir * 30.f);
			const float Mid = Opacity(Farmer - Dir * 90.f);
			TestTrue(FString::Printf(TEXT("partly faded close in front (%.2f, %.2f)"), Near, Mid), Near > Mid && Mid > MakeShape().MinOpacity && Near < 1.f);
		});

		It("has a soft edge: opacity rises steadily from the middle of the cone out", [this]()
		{
			const FVector3f Middle = OnAxis(0.5f);
			const float Along = (Middle - Camera).Length();
			float Previous = 0.f;
			for (float Share = 0.f; Share <= 1.2f; Share += 0.05f)
			{
				const float Value = Opacity(Middle + FVector3f(0.f, Along * Tan * Share, 0.f));
				if (!TestTrue(FString::Printf(TEXT("never drops at %.2f of the radius"), Share), Value >= Previous - 1e-5f)) break;
				Previous = Value;
			}
			TestEqual(TEXT("whole at the edge"), Previous, 1.f);
		});

		It("keeps the ground at the farmer's feet and grass below MinRise", [this]()
		{
			const FShape Shape = MakeShape();
			const FVector3f Dir = (Farmer - Camera).GetSafeNormal();
			// A spot 3 m in front of the farmer along the view: low there, it is grass in the cone's
			// lower half; 2 m up, it is a canopy in the cone's middle.
			FVector3f Grass = Farmer - Dir * 300.f;
			Grass.Z = Shape.FeetZ + MinRise - 14.f;
			FVector3f Canopy = Grass;
			Canopy.Z = 200.f;
			TestEqual(TEXT("grass at the feet stays"), Opacity(Grass), 1.f);
			TestEqual(TEXT("a canopy over the same spot fades"), Opacity(Canopy), Shape.MinOpacity, 1e-4f);
		});
	});

	Describe("Cursor", [this]()
	{
		It("fades what is in front of the point under the cursor, and only when it is on", [this]()
		{
			const FVector3f Cursor(800.f, 900.f, 4.f);
			const FVector3f Tree = OnAxis(0.8f, Cursor);
			TestEqual(TEXT("off"), Opacity(Tree), 1.f);
			TestTrue(TEXT("on"), Opacity(Tree, 1.f, 0.1f, Cursor) < 1.f);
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
