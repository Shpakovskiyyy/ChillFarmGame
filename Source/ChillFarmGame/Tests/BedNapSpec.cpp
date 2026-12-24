// Specs for the nap at the bed: what it gives, what it moves on and when it is not offered.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmStation.h"
#include "FarmerEffects.h"
#include "MoonPhaseName.h"
#include "Nap.h"


namespace BedNapSpecPrivate
{
	constexpr float NapHours = Nap::Minutes / 60.f;

	FStationContext MakeBedContext(const FFarmerTestWorld& InTest, float InClockHour)
	{
		FStationContext Context;
		Context.Farmer = InTest.Farmer;
		Context.DayCycle = InTest.World->GetSubsystem<UDayCycleSubsystem>();
		const auto Share = (InClockHour - FarmCalendar::DayStartHour) / (FarmCalendar::DayEndHour - FarmCalendar::DayStartHour);
		Context.DayCycle->RestoreTime(3, Share * UDayCycleSubsystem::GetDayLengthSeconds());
		return Context;
	}

	FStationOption GetNap(const FStationContext& InContext)
	{
		const auto Options = FarmStations::GetOptions(EFarmStationKind::Bed, {}, InContext);
		const auto* Found = Options.FindByPredicate([](const FStationOption& InOption) { return InOption.Verb == EStationVerb::Nap; });
		return Found ? *Found : FStationOption();
	}

	float GetHour(const FStationContext& InContext)
	{
		return FarmCalendar::ToClockHour(InContext.DayCycle->GetTimeOfDay01());
	}
}


BEGIN_DEFINE_SPEC(FBedNapSpec, "ChillFarmGame.Farming.BedNap", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FBedNapSpec)

void FBedNapSpec::Define()
{
	using namespace BedNapSpecPrivate;

	It("gives energy and moves the clock on within the day", [this]()
	{
		FFarmerTestWorld Test;
		const auto Context = MakeBedContext(Test, 13.f);
		Test.Farmer->ChangeEnergy(-60.f);
		const auto Option = GetNap(Context);
		TestTrue(TEXT("Offered"), Option.Verb == EStationVerb::Nap && Option.bEnabled);
		TestTrue(TEXT("Says until when"), Option.Description.ToString().Contains(TEXT("14:30")));

		TestTrue(TEXT("Napped"), FarmStations::Do(Option, Context));
		TestEqual(TEXT("Energy"), Test.Farmer->GetEnergy(), 70.f, 0.01f);
		TestEqual(TEXT("Clock"), GetHour(Context), 14.5f, 0.01f);
		TileTestUtils::TestEq(*this, TEXT("The same day"), Context.DayCycle->GetDay(), 3);
	});

	It("never gives more than the maximum", [this]()
	{
		FFarmerTestWorld Test;
		const auto Context = MakeBedContext(Test, 13.f);
		Test.Farmer->ChangeEnergy(-10.f);
		TestTrue(TEXT("Napped"), FarmStations::Do(GetNap(Context), Context));
		TestEqual(TEXT("Full"), Test.Farmer->GetEnergy(), 100.f, 0.01f);
	});

	It("shortens the effects by the time slept", [this]()
	{
		FFarmerTestWorld Test;
		const auto Context = MakeBedContext(Test, 7.f);
		const auto Tired = UFarmerEffect_Tired::StaticClass();
		Test.Farmer->ApplyEffect(Tired);
		Test.Farmer->ChangeEnergy(-90.f);
		const auto Before = Test.Farmer->GetEffectHoursLeft(Tired);
		TestTrue(TEXT("Napped"), FarmStations::Do(GetNap(Context), Context));
		TestEqual(TEXT("Shorter"), Test.Farmer->GetEffectHoursLeft(Tired), Before - NapHours, 0.01f);

		Test.Farmer->ApplyEffect(Tired, 1.f);
		TestTrue(TEXT("Again"), FarmStations::Do(GetNap(Context), Context));
		TestEqual(TEXT("Slept off"), Test.Farmer->GetEffectHoursLeft(Tired), 0.f);
	});

	It("is not offered to a rested farmer or at the end of the day", [this]()
	{
		FFarmerTestWorld Test;
		auto Context = MakeBedContext(Test, 13.f);
		TestFalse(TEXT("Rested"), GetNap(Context).bEnabled);

		Test.Farmer->ChangeEnergy(-60.f);
		const auto Open = GetNap(Context);
		Context = MakeBedContext(Test, FarmCalendar::DayEndHour - 1.f);
		TestFalse(TEXT("Too late"), GetNap(Context).bEnabled);
		TestFalse(TEXT("The wheel was open too long"), FarmStations::Do(Open, Context));
		TestEqual(TEXT("Nothing given"), Test.Farmer->GetEnergy(), 40.f, 0.01f);
		TestEqual(TEXT("Nor taken"), GetHour(Context), FarmCalendar::DayEndHour - 1.f, 0.01f);
	});

	It("has a name for every moon", [this]()
	{
		for (int32 Phase = 0; Phase < 8; ++Phase)
		{
			TestFalse(TEXT("Named"), MoonPhaseNames::GetText(MoonPhaseNames::Get(Phase / 8.f)).IsEmpty());
		}
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
