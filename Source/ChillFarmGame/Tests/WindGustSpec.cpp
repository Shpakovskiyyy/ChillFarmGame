// Specs for the wind gust line rules (WindGustRules): tier weights, the wind-following
// values, shape bags, one gust's life, the live cap and the farmer cover. Pure functions, no world.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "WindGustRules.h"

#include <algorithm>
#include <initializer_list>

using namespace TileTestUtils;

namespace WindGustSpecPrivate
{
	// A shape pool like the real ones: InCount shapes, the indices listed in InRare are rare.
	TArray<FWindGustShape> MakePool(int32 InCount, std::initializer_list<int32> InRare)
	{
		TArray<FWindGustShape> Pool;
		for (int32 Index = 0; Index < InCount; ++Index)
		{
			FWindGustShape Shape;
			Shape.Index = Index;
			Shape.bRare = std::find(InRare.begin(), InRare.end(), Index) != InRare.end();
			Pool.Add(Shape);
		}
		return Pool;
	}

	// Draws InCount picks from one bag and pool, one stream.
	TArray<int32> PickMany(FWindGustBag& InOutBag, const TArray<FWindGustShape>& InPool, FRandomStream& InStream, const FWindGustTuning& InTuning, int32 InCount)
	{
		TArray<int32> Picks;
		Picks.Reserve(InCount);
		for (int32 i = 0; i < InCount; ++i)
		{
			Picks.Add(WindGustRules::PickShape(InOutBag, InPool, InStream, InTuning));
		}
		return Picks;
	}
}

BEGIN_DEFINE_SPEC(FWindGustSpec, "ChillFarmGame.Sky.WindGusts", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWindGustSpec)

void FWindGustSpec::Define()
{
	using namespace WindGustSpecPrivate;

	Describe("Tier weights", [this]()
	{
		It("are all zero below the dead wind, breeze alone at the dead wind, and reach storm last", [this]()
		{
			const FWindGustTuning Tuning;
			const float WindGustTolerance = 0.005f;

			struct FCase { float Wind; float Breeze; float Windy; float Storm; };
			const TArray<FCase> Cases = {
				{ 0.29f, 0.0f,   0.0f,   0.0f   },  // below the dead wind: nothing spawns
				{ 0.3f,  1.0f,   0.0f,   0.0f   },  // the dead wind itself: breeze alone
				{ 0.8f,  0.963f, 0.037f, 0.0f   },
				{ 1.8f,  0.035f, 0.910f, 0.055f },
				{ 2.3f,  0.0f,   0.5f,   0.5f   },
				{ 3.0f,  0.0f,   0.0f,   1.0f   },  // storm wind: storm alone
			};

			for (const FCase& Case : Cases)
			{
				const FWindGustTierWeights Weights = WindGustRules::GetTierWeights(Case.Wind, Tuning);
				const FString Where = FString::Printf(TEXT("w = %.2f"), Case.Wind);
				TestTrue(FString::Printf(TEXT("%s breeze"), *Where), FMath::IsNearlyEqual(Weights.Breeze, Case.Breeze, WindGustTolerance));
				TestTrue(FString::Printf(TEXT("%s windy"), *Where), FMath::IsNearlyEqual(Weights.Windy, Case.Windy, WindGustTolerance));
				TestTrue(FString::Printf(TEXT("%s storm"), *Where), FMath::IsNearlyEqual(Weights.Storm, Case.Storm, WindGustTolerance));
			}
		});

		It("sum to one above the dead wind", [this]()
		{
			const FWindGustTuning Tuning;
			for (float Wind = 0.3f; Wind <= 5.0f; Wind += 0.05f)
			{
				const FWindGustTierWeights Weights = WindGustRules::GetTierWeights(Wind, Tuning);
				const float Sum = Weights.Breeze + Weights.Windy + Weights.Storm;
				TestTrue(FString::Printf(TEXT("w = %.2f sums to 1, got %.4f"), Wind, Sum), FMath::IsNearlyEqual(Sum, 1.0f, 0.005f));
			}
		});
	});

	Describe("Wind-following values", [this]()
	{
		It("sit half way between the calm and the storm ends at w = 1.9", [this]()
		{
			const FWindGustTuning Tuning;
			const FWindGustValues Values = WindGustRules::GetWindValues(1.9f, Tuning);
			TestTrue(TEXT("spawn gap"), FMath::IsNearlyEqual(Values.SpawnGap, 1.285f, 0.0005f));
			TestTrue(TEXT("hold"), FMath::IsNearlyEqual(Values.Hold, 0.205f, 0.0005f));
			TestTrue(TEXT("exit seconds"), FMath::IsNearlyEqual(Values.ExitSeconds, 0.485f, 0.0005f));
			TestTrue(TEXT("start delay"), FMath::IsNearlyEqual(Values.StartDelay, 0.115f, 0.0005f));
			TestTrue(TEXT("width scale"), FMath::IsNearlyEqual(Values.WidthScale, 1.01f, 0.0005f));
			TestTrue(TEXT("opacity scale"), FMath::IsNearlyEqual(Values.OpacityScale, 0.995f, 0.0005f));
			TestTrue(TEXT("length scale"), FMath::IsNearlyEqual(Values.LengthScale, 0.99f, 0.0005f));
		});

		It("sit at the calm end at w = 0.3 and at the storm end at w = 5 for the spawn gap", [this]()
		{
			const FWindGustTuning Tuning;
			TestTrue(TEXT("calm gap"), FMath::IsNearlyEqual(WindGustRules::GetWindValues(0.3f, Tuning).SpawnGap, 1.59f, 0.0005f));
			TestTrue(TEXT("storm gap"), FMath::IsNearlyEqual(WindGustRules::GetWindValues(5.0f, Tuning).SpawnGap, 0.98f, 0.0005f));
		});

		It("roll a spawn gap within the jitter bounds around the base", [this]()
		{
			const FWindGustTuning Tuning;
			const FWindGustValues Values = WindGustRules::GetWindValues(1.9f, Tuning);
			FRandomStream Stream(20261121);
			for (int32 i = 0; i < 500; ++i)
			{
				const float Gap = WindGustRules::RollSpawnGap(Values, Stream, Tuning);
				TestTrue(FString::Printf(TEXT("roll %d: gap %.4f within %.4f..%.4f"), i, Gap,
					Values.SpawnGap * Tuning.SpawnGapJitterLow, Values.SpawnGap * Tuning.SpawnGapJitterHigh),
					Gap >= Values.SpawnGap * Tuning.SpawnGapJitterLow && Gap <= Values.SpawnGap * Tuning.SpawnGapJitterHigh);
			}
		});
	});

	Describe("Shapes", [this]()
	{
		It("never picks the same shape twice in a row, favours the plain shapes, and repeats with the same seed", [this]()
		{
			const FWindGustTuning Tuning;
			const TArray<FWindGustShape> StormPool = MakePool(5, { 1, 2 });

			const int32 Seeds[] = { 20261121, 20261121 };
			TArray<TArray<int32>> Runs;
			for (const int32 Seed : Seeds)
			{
				FRandomStream Stream(Seed);
				FWindGustBag Bag;
				Runs.Add(PickMany(Bag, StormPool, Stream, Tuning, 2000));
			}
			TestTrue(TEXT("the same seed gives the same 2000 picks"), Runs[0] == Runs[1]);

			const TArray<int32>& Picks = Runs[0];
			int32 Repeats = 0;
			TMap<int32, int32> Counts;
			for (int32 i = 0; i < Picks.Num(); ++i)
			{
				if (i > 0 && Picks[i] == Picks[i - 1]) ++Repeats;
				Counts.Add(Picks[i], Counts.FindOrAdd(Picks[i], 0) + 1);
			}
			TestEq(*this, TEXT("no shape twice in a row"), Repeats, 0);

			int32 MinPlainCount = TNumericLimits<int32>::Max();
			for (const FWindGustShape& Shape : StormPool)
			{
				const int32 Count = Counts.FindOrAdd(Shape.Index, 0);
				if (!Shape.bRare)
				{
					MinPlainCount = FMath::Min(MinPlainCount, Count);
					TestTrue(FString::Printf(TEXT("plain shape %d is picked"), Shape.Index), Count > 0);
				}
			}
			for (const FWindGustShape& Shape : StormPool)
			{
				if (!Shape.bRare) continue;
				const int32 Count = Counts.FindOrAdd(Shape.Index, 0);
				TestTrue(FString::Printf(TEXT("rare shape %d is picked at least once, got %d"), Shape.Index, Count), Count >= 1);
				TestTrue(FString::Printf(TEXT("rare shape %d (%d picks) is less than half as often as any plain shape (%d)"),
					Shape.Index, Count, MinPlainCount), 2 * Count < MinPlainCount);
			}
		});
	});

	Describe("Gust life", [this]()
	{
		// The head moves 300 * max(w, 0.3) cm per second; at w = 1.9 that is 570 cm/s, so a 535 cm
		// ribbon (complete at 570 cm of head) is complete at age 1.0.
		It("completes, fades and finishes a single ribbon on the schedule", [this]()
		{
			const FWindGustTuning Tuning;
			FWindGust Gust = WindGustRules::MakeGust(1.9f, { 535.f }, Tuning);

			WindGustRules::AdvanceGust(Gust, 1.9f, 0.99f);
			TestTrue(TEXT("not complete at 0.99"), !WindGustRules::IsRibbonComplete(Gust, 0, Tuning));
			WindGustRules::AdvanceGust(Gust, 1.9f, 0.02f);
			TestTrue(TEXT("complete at 1.01"), WindGustRules::IsRibbonComplete(Gust, 0, Tuning));

			WindGustRules::AdvanceGust(Gust, 1.9f, 0.18f);   // age 1.19, before the exit starts
			TestTrue(TEXT("fade is 0 at 1.19"), WindGustRules::GetRibbonFade(Gust, 0, Tuning) == 0.0f);
			WindGustRules::AdvanceGust(Gust, 1.9f, 0.03f);   // age 1.22
			TestTrue(TEXT("fade is above 0 at 1.22"), WindGustRules::GetRibbonFade(Gust, 0, Tuning) > 0.0f);

			WindGustRules::AdvanceGust(Gust, 1.9f, 0.46f);   // age 1.68
			TestTrue(TEXT("not finished at 1.68"), !WindGustRules::IsGustFinished(Gust));
			WindGustRules::AdvanceGust(Gust, 1.9f, 0.02f);   // age 1.70
			TestTrue(TEXT("finished at 1.70"), WindGustRules::IsGustFinished(Gust));
		});

		It("staggers two ribbons: the exit starts only after the last one completes, plus the hold", [this]()
		{
			const FWindGustTuning Tuning;
			FWindGust Gust = WindGustRules::MakeGust(1.9f, { 535.f, 535.f }, Tuning);

			// Ribbon 1 starts 0.115 s late, so it completes at age 1.115 and the exit starts at 1.32.
			WindGustRules::AdvanceGust(Gust, 1.9f, 1.5f);
			TestTrue(TEXT("exit start is 1.32"), FMath::IsNearlyEqual(WindGustRules::GetExitStart(Gust), 1.32f, 0.005f));

			WindGustRules::AdvanceGust(Gust, 1.9f, 0.33f);   // age 1.83
			TestTrue(TEXT("not finished at 1.83"), !WindGustRules::IsGustFinished(Gust));
			WindGustRules::AdvanceGust(Gust, 1.9f, 0.02f);   // age 1.85
			TestTrue(TEXT("finished at 1.85"), WindGustRules::IsGustFinished(Gust));
		});

		It("moves only the part of a long frame after each ribbon's start", [this]()
		{
			const FWindGustTuning Tuning;
			FWindGust Gust = WindGustRules::MakeGust(1.9f, { 535.f, 535.f }, Tuning);

			WindGustRules::AdvanceGust(Gust, 1.9f, 1.0f);   // one frame covers ribbon 1's start
			TestTrue(TEXT("ribbon 0 head"), FMath::IsNearlyEqual(Gust.Ribbons[0].Head, 570.0f, 0.01f));
			TestTrue(TEXT("ribbon 1 head loses its 0.115 s"), FMath::IsNearlyEqual(Gust.Ribbons[1].Head, 570.0f * (1.0f - 0.115f), 0.01f));
		});
	});

	Describe("Changing wind", [this]()
	{
		It("moves each frame's part of the head with that frame's wind, and never stops a dead wind", [this]()
		{
			const FWindGustTuning Tuning;
			FWindGust Gust = WindGustRules::MakeGust(1.0f, { 5350.f }, Tuning);

			WindGustRules::AdvanceGust(Gust, 1.0f, 0.5f);   // 150 cm at wind 1
			WindGustRules::AdvanceGust(Gust, 3.0f, 0.5f);   // 450 cm at wind 3, not 900 for the whole frame
			TestTrue(TEXT("head is 600 cm"), FMath::IsNearlyEqual(Gust.Ribbons[0].Head, 600.0f, 0.01f));

			FWindGust Still = WindGustRules::MakeGust(0.0f, { 5350.f }, Tuning);
			WindGustRules::AdvanceGust(Still, 0.0f, 1.0f);
			TestTrue(TEXT("a dead wind still draws 90 cm per second"), FMath::IsNearlyEqual(Still.Ribbons[0].Head, 90.0f, 0.01f));
		});
	});

	Describe("Live cap", [this]()
	{
		It("allows a new gust only while alive plus new stays at the cap", [this]()
		{
			const FWindGustTuning Tuning;
			TestTrue(TEXT("4 alive + 3 new is allowed"), WindGustRules::CanSpawnGust(4, 3, Tuning));
			TestTrue(TEXT("4 alive + 4 new is rejected"), !WindGustRules::CanSpawnGust(4, 4, Tuning));
		});
	});

	Describe("Farmer cover", [this]()
	{
		It("rejects a spot whose ray lands within the cover radius, and one bad point rejects the gust", [this]()
		{
			const FWindGustTuning Tuning;
			const FVector Camera(0.0, 0.0, 2000.0);
			const FVector Farmer(0.0, 0.0, 0.0);

			TestTrue(TEXT("(100, 0, 450) is rejected: it lands 129 cm from the farmer"),
				!WindGustRules::IsSpotAllowed(FVector(100.0, 0.0, 450.0), Camera, Farmer, Tuning));
			TestTrue(TEXT("(300, 0, 450) is allowed: it lands 387 cm away"),
				WindGustRules::IsSpotAllowed(FVector(300.0, 0.0, 450.0), Camera, Farmer, Tuning));
			TestTrue(TEXT("a gust with both points is rejected"),
				!WindGustRules::AreSpotsAllowed({ FVector(100.0, 0.0, 450.0), FVector(300.0, 0.0, 450.0) }, Camera, Farmer, Tuning));
			TestTrue(TEXT("all allowed spots pass"),
				WindGustRules::AreSpotsAllowed({ FVector(300.0, 0.0, 450.0) }, Camera, Farmer, Tuning));

			// A point at or above the camera's height never covers the farmer.
			TestTrue(TEXT("a point at the camera's height is allowed"),
				WindGustRules::IsSpotAllowed(FVector(100.0, 0.0, 2000.0), Camera, Farmer, Tuning));
			TestTrue(TEXT("a point above the camera is allowed"),
				WindGustRules::IsSpotAllowed(FVector(100.0, 0.0, 2500.0), Camera, Farmer, Tuning));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
