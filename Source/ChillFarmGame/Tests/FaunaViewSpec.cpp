// When wild animals may appear and be taken away: never while the camera could see it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FaunaView.h"

namespace FaunaViewSpecPrivate
{
	// The farming camera at its starting zoom, looking along X, with the farmer at the origin.
	FFaunaViewpoint MakeView()
	{
		FFaunaViewpoint View;
		View.Location = FVector(-1175.0, 0.0, 1618.0);
		View.Rotation = FRotator(-54.0, 0.0, 0.0);
		View.FieldOfView = 55.f;
		View.AspectRatio = 16.f / 9.f;
		return View;
	}
}

BEGIN_DEFINE_SPEC(FFaunaViewSpec, "ChillFarmGame.Fauna.View", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFaunaViewSpec)

void FFaunaViewSpec::Define()
{
	using namespace FaunaViewSpecPrivate;

	Describe("The picture", [this]()
	{
		It("holds the farmer and the ground a little round them", [this]()
		{
			const auto View = MakeView();
			TestTrue(TEXT("The farmer"), FaunaView::IsInView(View, FVector::ZeroVector, 0.f));
			TestTrue(TEXT("A few metres ahead"), FaunaView::IsInView(View, FVector(500.0, 0.0, 0.0), 0.f));
			TestFalse(TEXT("Far behind the camera"), FaunaView::IsInView(View, FVector(-3000.0, 0.0, 0.0), 0.f));
			TestFalse(TEXT("Far to one side"), FaunaView::IsInView(View, FVector(0.0, 3000.0, 0.0), 0.f));
			TestFalse(TEXT("Far ahead"), FaunaView::IsInView(View, FVector(3000.0, 0.0, 0.0), 0.f));
			TestTrue(TEXT("A big group reaching in"), FaunaView::IsInView(View, FVector(0.0, 3000.0, 0.0), 2000.f));
		});
	});

	Describe("Appearing and leaving", [this]()
	{
		It("happens out of sight, except when the world is seen for the first time", [this]()
		{
			const auto View = MakeView();
			const FVector Farmer = FVector::ZeroVector;
			const FVector Seen(700.0, 0.0, 0.0);
			const FVector Unseen(0.0, 3000.0, 0.0);

			TestFalse(TEXT("Not in front of the camera"), FaunaView::CanAppear(View, Farmer, Seen, 100.f, 300.f, false));
			TestTrue(TEXT("Out of the picture"), FaunaView::CanAppear(View, Farmer, Unseen, 100.f, 300.f, false));
			TestTrue(TEXT("On a fresh world"), FaunaView::CanAppear(View, Farmer, Seen, 100.f, 300.f, true));
			TestFalse(TEXT("Never on top of the farmer"), FaunaView::CanAppear(View, Farmer, Seen, 100.f, 900.f, true));
			TestFalse(TEXT("Not beyond reach"), FaunaView::CanAppear(View, Farmer, FVector(0.0, 7000.0, 0.0), 100.f, 300.f, false));
		});

		It("takes a group away only far off and unseen", [this]()
		{
			const auto View = MakeView();
			const FVector Farmer = FVector::ZeroVector;
			TestFalse(TEXT("Near stays"), FaunaView::CanRemove(View, Farmer, FVector(0.0, 3000.0, 0.0), 100.f, false));
			TestTrue(TEXT("Near goes once it was leaving"), FaunaView::CanRemove(View, Farmer, FVector(0.0, 3000.0, 0.0), 100.f, true));
			TestFalse(TEXT("A leaving group still in the picture stays"), FaunaView::CanRemove(View, Farmer, FVector(500.0, 0.0, 0.0), 100.f, true));
			TestTrue(TEXT("Far goes"), FaunaView::CanRemove(View, Farmer, FVector(0.0, 9000.0, 0.0), 100.f, false));
			TestTrue(TEXT("Very far goes however"), FaunaView::CanRemove(View, Farmer, FVector(12000.0, 0.0, 0.0), 100.f, false));
		});
	});
}

#endif
