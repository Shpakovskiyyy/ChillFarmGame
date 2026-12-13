// Specs for the wind (WindRules): gentle leans, tree crown weights and offsets, travelling gusts,
// easing and local puffs. Pure functions, no world.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "SkyLookData.h"
#include "WindRules.h"

using namespace TileTestUtils;

namespace WindSpecPrivate
{
	constexpr float Frame = 1.f / 60.f;

	// A started wind blowing towards InYaw at InSpeed, with nothing moved yet.
	FWindState MakeWind(float InYaw, float InSpeed, const FWindTuning& InTuning)
	{
		FWindState State;
		WindRules::Advance(State, FWindTarget{ InYaw, InSpeed }, InTuning, 0.f);
		return State;
	}

	// The tuning without the wander and the lulls, so directions and speeds can be checked exactly.
	FWindTuning StillTuning()
	{
		FWindTuning Tuning;
		Tuning.WanderDegrees = 0.f;
		Tuning.LullDepth = 0.f;
		return Tuning;
	}

	// Gusts on a grid of InCount x InCount points InSpacing apart.
	TArray<float> SampleGusts(const FWindState& InState, const FWindTuning& InTuning, int32 InCount, double InSpacing)
	{
		TArray<float> Gusts;
		for (int32 Y = 0; Y < InCount; ++Y)
		{
			for (int32 X = 0; X < InCount; ++X)
			{
				Gusts.Add(WindRules::GetGust(InState, InTuning, FVector2D(X * InSpacing - 31000.0, Y * InSpacing + 12000.0)));
			}
		}
		return Gusts;
	}
}

BEGIN_DEFINE_SPEC(FWindSpec, "ChillFarmGame.Sky.Wind", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWindSpec)

void FWindSpec::Define()
{
	using namespace WindSpecPrivate;

	Describe("Lean", [this]()
	{
		It("grows with the wind but never reaches MaxLean", [this]()
		{
			const FWindTuning Tuning;
			float Previous = -1.f;
			for (float Speed = 0.f; Speed <= 20.f; Speed += 0.25f)
			{
				const float Lean = WindRules::LeanFor(Speed, Tuning);
				if (!TestTrue(FString::Printf(TEXT("grows at speed %.2f"), Speed), Lean > Previous)) break;
				if (!TestTrue(FString::Printf(TEXT("below the cap at speed %.2f"), Speed), Lean < Tuning.MaxLean)) break;
				Previous = Lean;
			}
			TestTrue(TEXT("still air"), WindRules::LeanFor(0.f, Tuning) == 0.f);
		});

		It("stays gentle in the weather's own winds: a clear day leans less than half as far as the cap", [this]()
		{
			const FWindTuning Tuning;
			const USkyLookData& Look = *GetDefault<USkyLookData>();
			const float Clear = WindRules::LeanFor(Look.GetWeatherLook(EWeatherType::Clear).WindSpeed, Tuning);
			const float Storm = WindRules::LeanFor(Look.GetWeatherLook(EWeatherType::Storm).WindSpeed, Tuning);
			TestTrue(TEXT("a clear day is gentle"), Clear < 0.5f * Tuning.MaxLean);
			TestTrue(TEXT("a storm leans further"), Storm > Clear);
			// The worst it gets: a storm in the heart of a gust.
			TestTrue(TEXT("a storm gust stays under a fifth of the height"), Storm * (1.f + Tuning.GustLean) < 0.2f);
		});
	});

	Describe("Tree crowns", [this]()
	{
		It("keeps low plants on the original bend and blends into crown motion by height", [this]()
		{
			TestTrue(TEXT("low plant"), WindRules::GetTreeBlend(175.f) == 0.f);
			TestTrue(TEXT("blend starts at 180 cm"), WindRules::GetTreeBlend(180.f) == 0.f);
			TestTrue(TEXT("half at 220 cm"), WindRules::GetTreeBlend(220.f) == 0.5f);
			TestTrue(TEXT("blend ends at 260 cm"), WindRules::GetTreeBlend(260.f) == 1.f);
			TestTrue(TEXT("tree"), WindRules::GetTreeBlend(450.f) == 1.f);
		});

		It("pins the base and the trunk below the crown", [this]()
		{
			const FVector3f BoundsMin(-100.f, -80.f, 0.f);
			const FVector3f BoundsMax(200.f, 120.f, 400.f);
			TestTrue(TEXT("base"), WindRules::GetCrownWeight(FVector3f::ZeroVector, BoundsMin, BoundsMax) == 0.f);
			TestTrue(TEXT("lower third even away from the trunk"),
				WindRules::GetCrownWeight(FVector3f(150.f, 0.f, 130.f), BoundsMin, BoundsMax) == 0.f);
			TestTrue(TEXT("trunk on axis below the crown"),
				WindRules::GetCrownWeight(FVector3f(0.f, 0.f, 300.f), BoundsMin, BoundsMax) == 0.f);
			TestTrue(TEXT("trunk a little off axis"),
				WindRules::GetCrownWeight(FVector3f(50.f, 0.f, 280.f), BoundsMin, BoundsMax) == 0.f);
		});

		It("gives outer branches and upper vertices room to wobble", [this]()
		{
			const FVector3f BoundsMin(-100.f, -80.f, 0.f);
			const FVector3f BoundsMax(200.f, 120.f, 400.f);
			TestTrue(TEXT("outer crown"),
				WindRules::GetCrownWeight(FVector3f(150.f, 0.f, 270.f), BoundsMin, BoundsMax) > 0.95f);
			TestTrue(TEXT("top on axis"),
				WindRules::GetCrownWeight(FVector3f(0.f, 0.f, 380.f), BoundsMin, BoundsMax) > 0.9f);
		});

		It("never loses weight moving outward", [this]()
		{
			const FVector3f BoundsMin(-100.f, -80.f, 0.f);
			const FVector3f BoundsMax(200.f, 120.f, 400.f);
			auto Previous = 0.f;
			for (auto X = 0.f; X <= BoundsMax.X; X += 10.f)
			{
				const auto Weight = WindRules::GetCrownWeight(FVector3f(X, 0.f, 270.f), BoundsMin, BoundsMax);
				if (!TestTrue(FString::Printf(TEXT("monotonic at %.0f cm"), X), Weight >= Previous)) break;
				Previous = Weight;
			}
		});

		It("keeps the wobble and flutter downwind through a full cycle", [this]()
		{
			const auto Tuning = StillTuning();
			auto State = MakeWind(90.f, 0.8f, Tuning);
			for (int32 Step = 0; Step < 64; ++Step)
			{
				State.SwayPhase = UE_TWO_PI * Step / 64.f;
				State.FlutterPhase = 5.f * State.SwayPhase;
				const auto Offset = WindRules::GetCrownOffset(State, Tuning, FVector3f::ZeroVector, 0.f, 450.f, 0.25f, 1.f);
				if (!TestTrue(TEXT("always downwind"), Offset.Y > 0.f && FMath::Abs(Offset.X) < 1e-4f)) break;
			}
		});

		It("pushes farther in a gust and caps strong pushes", [this]()
		{
			const auto Tuning = StillTuning();
			const auto Clear = MakeWind(0.f, 0.8f, Tuning);
			auto Storm = MakeWind(0.f, 3.f, Tuning);
			const auto At = [&Tuning](const FWindState& InState, float InGust, float InResponse)
			{
				return WindRules::GetCrownOffset(InState, Tuning, FVector3f::ZeroVector, InGust, 450.f, InResponse, 1.f).X;
			};
			const auto ClearPush = At(Clear, 0.f, 0.25f);
			const auto GustPush = At(Storm, 1.f, 0.25f);
			TestTrue(TEXT("clear oak pushes 5 to 8 cm"), ClearPush >= 5.f && ClearPush <= 8.f);
			TestTrue(TEXT("storm gust pushes 55 to 70 cm"), GustPush >= 55.f && GustPush <= 70.f);
			TestTrue(TEXT("the gust adds to the storm wind"), GustPush > At(Storm, 0.f, 0.25f));
			TestTrue(TEXT("pine pushes proportionally less"), FMath::IsNearlyEqual(At(Storm, 1.f, 0.18f), GustPush * 0.72f, 1e-3f));
			Storm.Lean = 1.f;
			TestTrue(TEXT("70 cm cap in a storm"), FMath::IsNearlyEqual(At(Storm, 1.f, 1.f), 70.f, 1e-3f));
		});

		It("keeps pinned vertices still and follows a local puff's direction", [this]()
		{
			const auto Tuning = StillTuning();
			auto State = MakeWind(0.f, 0.f, Tuning);
			FWindPuff Puff;
			Puff.Lean = 0.2f;
			Puff.Outward = 0.f;
			Puff.Direction = FVector2D(0.0, -1.0);
			WindRules::AddPuff(State, Puff);

			const auto At = [&State, &Tuning](float InResponse, float InWeight)
			{
				return WindRules::GetCrownOffset(State, Tuning, FVector3f::ZeroVector, 1.f, 450.f, InResponse, InWeight);
			};
			const auto Offset = At(0.25f, 1.f);
			TestTrue(TEXT("follows the puff even in still air"), Offset.X == 0.f && Offset.Y < 0.f);
			State.Lean = WindRules::LeanFor(3.f, Tuning);
			TestTrue(TEXT("zero crown weight pins the vertex"), At(0.25f, 0.f) == FVector2f::ZeroVector);
			TestTrue(TEXT("zero response pins the vertex"), At(0.f, 1.f) == FVector2f::ZeroVector);
		});

		It("moves the crown ripple crest downwind as the sway phase advances", [this]()
		{
			auto Tuning = StillTuning();
			Tuning.FlutterAmount = 0.f;
			auto State = MakeWind(0.f, 0.8f, Tuning);
			const auto At = [&State, &Tuning](float InX)
			{
				return WindRules::GetCrownOffset(State, Tuning, FVector3f(InX, 0.f, 0.f), 0.f, 450.f, 0.25f, 1.f).X;
			};
			const auto QuarterWave = Tuning.SwayWavelength * 0.25f;
			State.SwayPhase = UE_TWO_PI * 0.25f;
			const auto Crest = At(0.f);
			TestTrue(TEXT("the crest starts at the origin"), Crest > At(QuarterWave) && Crest > At(-QuarterWave));

			State.SwayPhase += UE_TWO_PI * 0.25f;
			const auto Downwind = At(QuarterWave);
			TestTrue(TEXT("the crest moves about a quarter wavelength downwind"), FMath::IsNearlyEqual(Downwind, Crest, 0.1f));
			TestTrue(TEXT("the downwind sample overtakes the origin and the upwind sample"),
				Downwind > At(0.f) && Downwind > At(-QuarterWave));
		});
	});

	Describe("Gusts", [this]()
	{
		It("stay within 0..1 and leave both calm patches and full gusts across a field", [this]()
		{
			const FWindTuning Tuning;
			const auto State = MakeWind(30.f, 1.f, Tuning);
			const auto Gusts = SampleGusts(State, Tuning, 60, 230.0);

			float Min = 1.f, Max = 0.f, Sum = 0.f;
			int32 Calm = 0;
			for (const float Gust : Gusts)
			{
				Min = FMath::Min(Min, Gust);
				Max = FMath::Max(Max, Gust);
				Sum += Gust;
				Calm += Gust <= 0.f ? 1 : 0;
			}
			TestTrue(TEXT("never below 0"), Min >= 0.f);
			TestTrue(TEXT("never above 1"), Max <= 1.f);
			TestTrue(TEXT("some full gusts"), Max > 0.95f);
			TestTrue(FString::Printf(TEXT("calm patches (%d of %d calm)"), Calm, Gusts.Num()), Calm > Gusts.Num() / 5);
			TestTrue(FString::Printf(TEXT("gusts are the minority (mean %.2f)"), Sum / Gusts.Num()), Sum / Gusts.Num() < 0.45f);
		});

		It("travel with the gust offset: the pattern moved by the offset is the same pattern", [this]()
		{
			const FWindTuning Tuning;
			auto Before = MakeWind(30.f, 1.f, Tuning);
			auto After = Before;
			After.GustOffset = FVector2D(1234.0, -567.0);
			for (int32 Index = 0; Index < 50; ++Index)
			{
				const FVector2D Point(Index * 137.0 - 2000.0, Index * 71.0 + 500.0);
				const float A = WindRules::GetGust(Before, Tuning, Point);
				const float B = WindRules::GetGust(After, Tuning, Point + After.GustOffset);
				if (!TestTrue(FString::Printf(TEXT("point %d (%.3f vs %.3f)"), Index, A, B), FMath::IsNearlyEqual(A, B, 1e-3f))) break;
			}
		});

		It("repeat every gust period, so the offset wraps without a seam", [this]()
		{
			const FWindTuning Tuning;
			const auto State = MakeWind(30.f, 1.f, Tuning);
			const double Period = WindRules::GetGustPeriod(Tuning);
			for (int32 Index = 0; Index < 50; ++Index)
			{
				const FVector2D Point(Index * 311.0 - 7000.0, Index * 97.0 + 1500.0);
				const float A = WindRules::GetGust(State, Tuning, Point);
				const float B = WindRules::GetGust(State, Tuning, Point + FVector2D(Period, -Period));
				if (!TestTrue(FString::Printf(TEXT("point %d (%.3f vs %.3f)"), Index, A, B), FMath::IsNearlyEqual(A, B, 1e-3f))) break;
			}
		});

		It("drift downwind at the wind's speed", [this]()
		{
			const FWindTuning Tuning = StillTuning();
			auto State = MakeWind(0.f, 2.f, Tuning);
			const FVector2D Start = State.GustOffset;
			WindRules::Advance(State, FWindTarget{ 0.f, 2.f }, Tuning, 0.5f);
			const FVector2D Moved = State.GustOffset - Start;
			TestTrue(TEXT("along +X"), FMath::IsNearlyEqual(Moved.X, 0.5 * 2.0 * Tuning.GustSpeedPerWind, 1.0) && FMath::Abs(Moved.Y) < 1.0);
		});
	});

	Describe("Easing", [this]()
	{
		It("starts at the target on the first advance", [this]()
		{
			const FWindTuning Tuning = StillTuning();
			const auto State = MakeWind(250.f, 1.8f, Tuning);
			TestTrue(TEXT("yaw"), FMath::IsNearlyEqual(State.Yaw, 250.f, 0.01f));
			TestTrue(TEXT("speed"), FMath::IsNearlyEqual(State.Speed, 1.8f, 0.001f));
			TestTrue(TEXT("lean"), FMath::IsNearlyEqual(State.Lean, WindRules::LeanFor(1.8f, Tuning), 1e-5f));
		});

		It("turns the short way round and arrives without jumps", [this]()
		{
			const FWindTuning Tuning = StillTuning();
			auto State = MakeWind(350.f, 1.f, Tuning);
			const FWindTarget Target{ 20.f, 1.f };
			float MaxStep = 0.f;
			for (float Time = 0.f; Time < 6.f * Tuning.EaseSeconds; Time += Frame)
			{
				const float Before = State.Yaw;
				WindRules::Advance(State, Target, Tuning, Frame);
				MaxStep = FMath::Max(MaxStep, FMath::Abs(FMath::FindDeltaAngleDegrees(Before, State.Yaw)));
				// Through north, never round by the south.
				if (!TestTrue(FString::Printf(TEXT("short way (yaw %.1f)"), State.Yaw), State.Yaw >= 349.f || State.Yaw <= 21.f)) break;
			}
			TestTrue(TEXT("arrives"), FMath::Abs(FMath::FindDeltaAngleDegrees(State.Yaw, 20.f)) < 0.2f);
			TestTrue(FString::Printf(TEXT("no jumps (largest step %.2f deg)"), MaxStep), MaxStep < 1.f);
		});

		It("keeps the clouds moving smoothly when the weather turns windy", [this]()
		{
			const FWindTuning Tuning = StillTuning();
			auto State = MakeWind(90.f, 1.2f, Tuning);
			const FWindTarget Storm{ 90.f, 3.f };
			double MaxStep = 0.0;
			for (int32 Step = 0; Step < 600; ++Step)
			{
				const FVector2D Before = State.CloudOffset;
				WindRules::Advance(State, Storm, Tuning, Frame);
				MaxStep = FMath::Max(MaxStep, (State.CloudOffset - Before).Size());
			}
			// The old clock-based drift (speed x time) jumped by the change of speed times all the
			// seconds so far; integrated, a frame never moves further than the fastest wind allows.
			TestTrue(FString::Printf(TEXT("frame steps within the wind's speed (largest %.4f)"), MaxStep), MaxStep <= 3.0 * Frame + 1e-4);
		});

		It("wanders a little either side of the day's direction", [this]()
		{
			const FWindTuning Tuning;
			float Max = 0.f;
			for (double Seconds = 0.0; Seconds < 10.0 * Tuning.WanderSeconds; Seconds += 0.5)
			{
				Max = FMath::Max(Max, FMath::Abs(WindRules::GetWander(Seconds, Tuning)));
			}
			TestTrue(TEXT("wanders"), Max > 0.5f * Tuning.WanderDegrees);
			TestTrue(TEXT("but not far"), Max <= Tuning.WanderDegrees + 0.01f);
		});
	});

	Describe("Puffs", [this]()
	{
		It("push outward inside their radius and nothing beyond it", [this]()
		{
			FWindPuff Puff;
			Puff.Center = FVector2D(1000.0, 1000.0);
			Puff.Radius = 200.f;
			Puff.Lean = 0.3f;

			const FVector2D Inside = WindRules::SamplePuff(Puff, FVector2D(1100.0, 1000.0));
			TestTrue(TEXT("pushes away from the centre"), Inside.X > 0.0 && FMath::Abs(Inside.Y) < 1e-6);
			TestTrue(TEXT("weaker than at full strength"), Inside.Size() < Puff.Lean);
			TestTrue(TEXT("nothing at the rim"), WindRules::SamplePuff(Puff, FVector2D(1200.0, 1000.0)).IsNearlyZero(1e-6));
			TestTrue(TEXT("nothing beyond"), WindRules::SamplePuff(Puff, FVector2D(1500.0, 1300.0)).IsNearlyZero());
			TestTrue(TEXT("nothing at the very centre"), WindRules::SamplePuff(Puff, Puff.Center).IsNearlyZero(1e-3));
		});

		It("turn round the centre with swirl", [this]()
		{
			FWindPuff Puff;
			Puff.Radius = 200.f;
			Puff.Lean = 0.3f;
			Puff.Outward = 0.f;
			Puff.Swirl = 1.f;
			const FVector2D Push = WindRules::SamplePuff(Puff, FVector2D(100.0, 0.0));
			TestTrue(TEXT("counter-clockwise, at right angles to the centre"), Push.Y > 0.0 && FMath::Abs(Push.X) < 1e-6);
		});

		It("rise, fade and are gone after their lifetime", [this]()
		{
			const FWindTuning Tuning;
			FWindState State = MakeWind(0.f, 1.f, Tuning);
			WindRules::AddPuff(State, WindRules::MakeToolPuff(FVector2D::ZeroVector, Tuning));

			WindRules::Advance(State, FWindTarget{ 0.f, 1.f }, Tuning, 0.25f * Tuning.ToolPuffSeconds);
			const float Early = WindRules::GetActivePuffs(State)[0].Lean;
			WindRules::Advance(State, FWindTarget{ 0.f, 1.f }, Tuning, 0.5f * Tuning.ToolPuffSeconds);
			const float Late = WindRules::GetActivePuffs(State)[0].Lean;
			TestTrue(FString::Printf(TEXT("fades (%.3f then %.3f)"), Early, Late), Late < Early && Late > 0.f);

			WindRules::Advance(State, FWindTarget{ 0.f, 1.f }, Tuning, 0.3f * Tuning.ToolPuffSeconds);
			TestEq(*this, TEXT("gone"), State.Puffs.Num(), 0);
		});

		It("keep at most MaxPuffs, dropping the oldest, with the farmer's steps always among them", [this]()
		{
			const FWindTuning Tuning;
			FWindState State = MakeWind(0.f, 1.f, Tuning);
			State.StepPuff = WindRules::MakeStepPuff(FVector2D(5.0, 5.0), FVector2D(300.0, 0.0), Tuning);
			for (int32 Index = 0; Index < 6; ++Index)
			{
				WindRules::AddPuff(State, WindRules::MakeToolPuff(FVector2D(Index * 1000.0, 0.0), Tuning));
				WindRules::Advance(State, FWindTarget{ 0.f, 1.f }, Tuning, 0.01f);
			}
			const auto Active = WindRules::GetActivePuffs(State);
			TestEq(*this, TEXT("all slots used"), Active.Num(), WindRules::MaxPuffs);
			TestTrue(TEXT("the steps first"), Active[0].Center.Equals(FVector2D(5.0, 5.0)));
			TestTrue(TEXT("then the newest"), Active[1].Center.Equals(FVector2D(5000.0, 0.0)));
			TestTrue(TEXT("oldest dropped"), !State.Puffs.ContainsByPredicate([](const FWindPuff& InPuff) { return InPuff.Center.IsNearlyZero(); }));
		});

		It("make no step puff while the farmer stands still", [this]()
		{
			const FWindTuning Tuning;
			TestTrue(TEXT("standing"), WindRules::MakeStepPuff(FVector2D::ZeroVector, FVector2D(5.0, 0.0), Tuning).Lean == 0.f);
			const auto Walking = WindRules::MakeStepPuff(FVector2D::ZeroVector, FVector2D(0.0, 2.0 * Tuning.StepPuffFullSpeed), Tuning);
			TestTrue(TEXT("full at walking speed"), FMath::IsNearlyEqual(Walking.Lean, Tuning.StepPuffLean));
			TestTrue(TEXT("pushes along the walk"), Walking.Direction.Y > 0.0);
		});
	});

	Describe("Sample", [this]()
	{
		It("leans downwind between the steady lean and the steady lean plus a full gust", [this]()
		{
			const FWindTuning Tuning = StillTuning();
			const auto State = MakeWind(90.f, 1.5f, Tuning);
			for (int32 Index = 0; Index < 40; ++Index)
			{
				const auto Lean = WindRules::Sample(State, Tuning, FVector2D(Index * 433.0, -Index * 251.0));
				const bool bDownwind = FMath::Abs(Lean.X) < 1e-4 && Lean.Y > 0.0;
				const bool bInRange = Lean.Y >= State.Lean - 1e-5 && Lean.Y <= State.Lean * (1.f + Tuning.GustLean) + 1e-5;
				if (!TestTrue(FString::Printf(TEXT("point %d (%.4f, %.4f)"), Index, Lean.X, Lean.Y), bDownwind && bInRange)) break;
			}
		});

		It("adds the puffs on top", [this]()
		{
			const FWindTuning Tuning = StillTuning();
			FWindState State = MakeWind(0.f, 1.f, Tuning);
			const FVector2D Point(10000.0, 0.0);
			const auto Without = WindRules::Sample(State, Tuning, Point);
			FWindPuff Puff;
			Puff.Center = Point + FVector2D(0.0, -50.0);
			Puff.Radius = 200.f;
			Puff.Lean = 0.2f;
			WindRules::AddPuff(State, Puff);
			const auto With = WindRules::Sample(State, Tuning, Point);
			TestTrue(TEXT("the puff's push is added"), (With - Without).Equals(WindRules::SamplePuff(Puff, Point), 1e-6));
		});
	});

	Describe("Weather", [this]()
	{
		It("follows the day's direction and the weather's speed", [this]()
		{
			const USkyLookData& Look = *GetDefault<USkyLookData>();
			const auto Clear = WindRules::MakeTarget(123.f, 1.f, Look.GetWeatherLook(EWeatherType::Clear));
			const auto Storm = WindRules::MakeTarget(123.f, 1.f, Look.GetWeatherLook(EWeatherType::Storm));
			TestTrue(TEXT("direction"), Clear.Yaw == 123.f);
			TestTrue(TEXT("storms blow harder"), Storm.Speed > Clear.Speed);
		});

		It("scales the weather's speed by the day's strength", [this]()
		{
			const auto Clear = GetDefault<USkyLookData>()->GetWeatherLook(EWeatherType::Clear);
			const auto Calm = WindRules::MakeTarget(0.f, 0.5f, Clear);
			const auto Breezy = WindRules::MakeTarget(0.f, 1.1f, Clear);
			TestTrue(TEXT("calm day"), FMath::IsNearlyEqual(Calm.Speed, 0.5f * Clear.WindSpeed, 1e-5f));
			TestTrue(TEXT("breezy day"), FMath::IsNearlyEqual(Breezy.Speed, 1.1f * Clear.WindSpeed, 1e-5f));
			TestTrue(TEXT("never negative"), WindRules::MakeTarget(0.f, -1.f, Clear).Speed == 0.f);
		});
	});

	Describe("Lulls", [this]()
	{
		It("only calm the wind, by at most LullDepth, and reach both ends", [this]()
		{
			const FWindTuning Tuning;
			float Min = 1.f, Max = 0.f;
			for (double Seconds = 0.0; Seconds < 20.0 * Tuning.LullSeconds; Seconds += 0.5)
			{
				const float Lull = WindRules::GetLull(Seconds, Tuning);
				Min = FMath::Min(Min, Lull);
				Max = FMath::Max(Max, Lull);
			}
			TestTrue(FString::Printf(TEXT("never stronger than the day (max %.3f)"), Max), Max <= 1.f);
			TestTrue(FString::Printf(TEXT("never below 1 - depth (min %.3f)"), Min), Min >= 1.f - Tuning.LullDepth - 1e-5f);
			TestTrue(FString::Printf(TEXT("goes deep (min %.3f)"), Min), Min < 1.f - 0.8f * Tuning.LullDepth);
			TestTrue(FString::Printf(TEXT("picks up again (max %.3f)"), Max), Max > 1.f - 0.2f * Tuning.LullDepth);
		});

		It("change the speed slowly", [this]()
		{
			FWindTuning Tuning;
			Tuning.WanderDegrees = 0.f;
			FWindState State = MakeWind(0.f, 1.f, Tuning);
			float MaxStep = 0.f;
			for (int32 Step = 0; Step < 60 * 60; ++Step)
			{
				const float Before = State.Speed;
				WindRules::Advance(State, FWindTarget{ 0.f, 1.f }, Tuning, Frame);
				MaxStep = FMath::Max(MaxStep, FMath::Abs(State.Speed - Before));
				if (!TestTrue(FString::Printf(TEXT("within the day's wind (%.3f)"), State.Speed), State.Speed <= 1.f + 1e-5f && State.Speed >= 1.f - Tuning.LullDepth - 1e-3f)) break;
			}
			TestTrue(FString::Printf(TEXT("no jumps (largest step %.5f)"), MaxStep), MaxStep < 0.001f);
		});
	});
}

#endif
