#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VillageHappeningRun.h"
#include "VillagePeople.h"

#include "TileTestUtils.h"


namespace VillageHappeningRunSpecPrivate
{
	constexpr float Second = 1.f;
	constexpr int32 Seed = 77;

	// Everybody who plays stands around the farmer and does at once what they are told.
	struct FPlayedScene
	{
		FVillageCast Folk = VillagePeople::Make(Seed);
		FHappeningView View;
		FHappeningRun Run;
		TArray<EHappeningEffect> Done;
		TArray<FString> Steps;

		explicit FPlayedScene(const FHappening& InHappening)
		{
			View.Farmer = FVector2D(3000.0, 0.0);
			View.Prop = FVector2D(5000.0, 0.0);
			TArray<int32> Cast;
			for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
			{
				auto& Person = View.Villagers.AddDefaulted_GetRef();
				Person.Place = FVector2D(3150.0, 0.0);
				Person.bOutside = true;
				Person.bThere = true;
				if (Villager < InHappening.Roles.Num()) Cast.Add(Villager);
			}
			Run.Start(InHappening, Cast, 0, Seed, {});
		}

		void Pass(float InSeconds)
		{
			for (float Passed = 0.f; Passed < InSeconds && Run.IsRunning(); Passed += Second)
			{
				Run.Advance(Second, View, Folk);
				if (Run.GetStep() && (Steps.IsEmpty() || Steps.Last() != Run.GetStep()->Id)) Steps.Add(Run.GetStep()->Id);
				for (const auto& Effect : Run.TakeEffects()) Done.Add(Effect.Kind);
			}
		}
	};

	const FHappening& Get(const TCHAR* InId) { return *VillageHappenings::Find(FName(InId)); }
}

BEGIN_DEFINE_SPEC(FVillageHappeningRunSpec, "ChillFarmGame.Farming.VillageHappeningRun", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageHappeningRunSpec)

void FVillageHappeningRunSpec::Define()
{
	using namespace VillageHappeningRunSpecPrivate;

	It("puts the note on: they come, greet, go round, pat and leave", [this]()
	{
		FPlayedScene Scene(Get(TEXT("KickMe")));
		Scene.Pass(120.f);
		TestFalse(TEXT("over"), Scene.Run.IsRunning());
		TestEqual(TEXT("in order"), FString::Join(Scene.Steps, TEXT(" ")), FString(TEXT("Come Greet Round Pat Leave")));
		TestTrue(TEXT("the note is there"), Scene.Done.Contains(EHappeningEffect::SetMark));
		const auto Record = Scene.Run.MakeRecord(10);
		TestEqual(TEXT("how it ended"), Record.Ending, FName(TEXT("Left")));
		TestEqual(TEXT("what was said"), Record.Said.Num(), 2);
	});

	It("takes the note off and remembers that", [this]()
	{
		FPlayedScene Scene(Get(TEXT("NotePeel")));
		Scene.Pass(120.f);
		TestTrue(TEXT("gone"), Scene.Done.Contains(EHappeningEffect::ClearMark));
		TestTrue(TEXT("amended"), Scene.Done.Contains(EHappeningEffect::Amend));
	});

	It("comes to nothing when the farmer walks away before the pat", [this]()
	{
		FPlayedScene Scene(Get(TEXT("KickMe")));
		Scene.Pass(2.f);
		Scene.View.Farmer = FVector2D(50000.0, 0.0);
		Scene.Pass(60.f);
		TestFalse(TEXT("over"), Scene.Run.IsRunning());
		TestFalse(TEXT("no note"), Scene.Done.Contains(EHappeningEffect::SetMark));
		TestTrue(TEXT("no ending"), Scene.Run.MakeRecord(10).Ending.IsNone());
	});

	It("waits while the farmer is in a menu", [this]()
	{
		FPlayedScene Scene(Get(TEXT("KickMe")));
		Scene.Pass(2.f);
		const auto* Before = Scene.Run.GetStep();
		Scene.View.bBusy = true;
		Scene.Pass(300.f);
		TestTrue(TEXT("still at the same step"), Scene.Run.IsRunning() && Scene.Run.GetStep() == Before);
	});

	It("always ends, whatever the farmer does and wherever everybody is", [this]()
	{
		constexpr float LongEnough = 1200.f;
		for (const auto& Happening : VillageHappenings::GetBook())
		{
			for (int32 Case = 0; Case < 8; ++Case)
			{
				FPlayedScene Scene(Happening);
				const auto bThere = (Case & 1) != 0;
				for (auto& Person : Scene.View.Villagers) Person.bThere = bThere;
				Scene.View.StillSeconds = (Case & 2) != 0 ? LongEnough : 0.f;
				Scene.View.bRunning = (Case & 4) != 0;
				Scene.Pass(LongEnough);
				TestFalse(FString::Printf(TEXT("%s, case %d is over"), Happening.Id, Case), Scene.Run.IsRunning());
			}
		}
	});

	It("ends at every step when the farmer leaves", [this]()
	{
		for (const auto& Happening : VillageHappenings::GetBook())
		{
			for (int32 Seconds = 1; Seconds < 60; Seconds += 6)
			{
				FPlayedScene Scene(Happening);
				Scene.Pass(Seconds);
				Scene.View.Farmer.Reset();
				Scene.Pass(130.f);
				TestFalse(FString::Printf(TEXT("%s after %d s"), Happening.Id, Seconds), Scene.Run.IsRunning());
			}
		}
	});

	It("gives nothing for an answer that is not there", [this]()
	{
		FPlayedScene Scene(Get(TEXT("KickMe")));
		Scene.Pass(1.f);
		TestFalse(TEXT("no such offer"), Scene.Run.Answer(0, Scene.Folk));
	});
}

#endif
