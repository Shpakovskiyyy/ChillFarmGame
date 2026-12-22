// A cast of the rod, which fish bites, its size, and the fish log.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FishingCast.h"
#include "FishLog.h"
#include "FishSize.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FFishingCastSpec, "ChillFarmGame.Farming.FishingCast", TileTestUtils::SpecFlags)
	static constexpr int32 Chance = 30;
END_DEFINE_SPEC(FFishingCastSpec)

void FFishingCastSpec::Define()
{
	Describe("FFishingCast", [this]()
	{
		It("rolls every two seconds and catches a bite in time", [this]()
		{
			FFishingCast Cast;
			Cast.Start();
			TestFalse(TEXT("Too early to roll"), Cast.Advance(1.5f, Chance, 0.f));
			TestFalse(TEXT("2 s, roll 0.50"), Cast.Advance(0.5f, Chance, 0.5f));
			TestTrue(TEXT("4 s, roll 0.20"), Cast.Advance(2.f, Chance, 0.2f));
			TestFalse(TEXT("Still biting at 5 s"), Cast.Advance(1.f, Chance, 0.2f));
			TestTrue(TEXT("Caught"), Cast.Press() == EFishingPress::Caught);
			TestTrue(TEXT("Over"), Cast.Phase == EFishingPhase::Idle);
		});

		It("goes back to waiting when nobody answers the bite", [this]()
		{
			FFishingCast Cast;
			Cast.Start();
			Cast.Advance(2.f, Chance, 0.2f);
			TestFalse(TEXT("Gone after 1.25 s"), Cast.Advance(1.25f, Chance, 0.f));
			TestTrue(TEXT("Waiting"), Cast.Phase == EFishingPhase::Waiting);
			TestFalse(TEXT("1.75 s later"), Cast.Advance(1.75f, Chance, 0.f));
			TestTrue(TEXT("2 s later"), Cast.Advance(0.25f, Chance, 0.f));
		});

		It("pulls in an early press, and an idle rod ignores everything", [this]()
		{
			FFishingCast Cast;
			TestFalse(TEXT("Idle"), Cast.Advance(10.f, 100, 0.f));
			TestTrue(TEXT("Nothing"), Cast.Press() == EFishingPress::Nothing);
			Cast.Start();
			TestTrue(TEXT("Pulled in"), Cast.Press() == EFishingPress::PulledIn);
		});

		It("never bites at 0 percent and always at 100", [this]()
		{
			FFishingCast Cast;
			Cast.Start();
			TestFalse(TEXT("0"), Cast.Advance(2.f, 0, 0.f));
			TestTrue(TEXT("100"), Cast.Advance(2.f, 100, 0.999f));
		});
	});

	Describe("FishPicker", [this]()
	{
		It("picks by weight", [this]()
		{
			const TArray<int32> Plains = { 80, 20 };
			TestEq(*this, TEXT("0.50"), FishPicker::Pick(Plains, 0.5f), 0);
			TestEq(*this, TEXT("0.90"), FishPicker::Pick(Plains, 0.9f), 1);
			TestEq(*this, TEXT("1"), FishPicker::Pick(Plains, 1.f), 1);

			const TArray<int32> OnlySecond = { 0, 5 };
			TestEq(*this, TEXT("Zero weight is never picked"), FishPicker::Pick(OnlySecond, 0.f), 1);
			const TArray<int32> Nothing = { 0, -3 };
			TestEq(*this, TEXT("Nothing"), FishPicker::Pick(Nothing, 0.5f), static_cast<int32>(INDEX_NONE));
		});

		It("squares the size roll", [this]()
		{
			TestEq(*this, TEXT("0.80"), FishPicker::GetSize(30, 48, 0.8f), 41);
			TestEq(*this, TEXT("0.90"), FishPicker::GetSize(30, 48, 0.9f), 44);
			TestTrue(TEXT("Trophy"), FishSize::IsTrophy(FishPicker::GetSize(30, 48, 0.9f), 48));
			TestFalse(TEXT("No trophy"), FishSize::IsTrophy(FishPicker::GetSize(30, 48, 0.8f), 48));
		});
	});

	Describe("FFishLog", [this]()
	{
		It("counts every catch and keeps the biggest per kind", [this]()
		{
			const FSoftObjectPath Trout(TEXT("/Game/Trout.Trout"));
			const FSoftObjectPath Chub(TEXT("/Game/Chub.Chub"));
			FFishLog Log;
			TestTrue(TEXT("First"), Log.Add(Trout, 35));
			TestFalse(TEXT("Smaller"), Log.Add(Trout, 31));
			TestFalse(TEXT("Same"), Log.Add(Trout, 35));
			TestTrue(TEXT("Bigger"), Log.Add(Trout, 40));
			TestTrue(TEXT("Another kind"), Log.Add(Chub, 20));
			TestEq(*this, TEXT("Count"), Log.Find(Trout)->Count, 4);
			TestEq(*this, TEXT("Biggest"), Log.Find(Trout)->BiggestCm, 40);
		});
	});
}

#endif
