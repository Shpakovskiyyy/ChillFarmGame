// The generated people of the village and what they say (D69).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "DayCycleSubsystem.h"
#include "FarmStation.h"
#include "VillageLifeSubsystem.h"
#include "VillagePeople.h"
#include "VillagerTalk.h"
#include "VillageSchedule.h"
#include "VillageStation.h"
#include "WeatherSubsystem.h"

using namespace TileTestUtils;

namespace VillagerTalkSpecPrivate
{
	constexpr int32 TalkSeed = 7;

	FVillagerMoment MakeTalkMoment(int32 InDay, int32 InHearts = 0)
	{
		FVillagerMoment Moment;
		Moment.Day = InDay;
		Moment.Hearts = InHearts;
		return Moment;
	}

	// Says the next line and remembers it.
	FString SayNext(TConstArrayView<FVillagerLine> InLines, const FVillagerMoment& InMoment, TArray<FVillagerHeard>& InOutHeard)
	{
		const auto* Line = VillagerTalk::Pick(InLines, VillagePeople::Make(TalkSeed), InMoment, InOutHeard, TalkSeed);
		if (!Line) return TEXT("nothing");
		VillagerTalk::Remember(InOutHeard, InMoment.Villager, *Line, InMoment.Day);
		return Line->Id;
	}
}

BEGIN_DEFINE_SPEC(FVillagerTalkSpec, "ChillFarmGame.Farming.VillagerTalk", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillagerTalkSpec)

void FVillagerTalkSpec::Define()
{
	using namespace VillagerTalkSpecPrivate;

	Describe("The people", [this]()
	{
		It("are the same for a seed and differ between seeds", [this]()
		{
			TSet<FString> Names;
			for (int32 Seed = 0; Seed < 20; ++Seed)
			{
				const auto Folk = VillagePeople::Make(Seed);
				TestEq(*this, TEXT("The same name"), Folk.People[0].Name.ToString(), VillagePeople::Make(Seed).People[0].Name.ToString());
				Names.Add(Folk.People[0].Name.ToString());
			}
			TestTrue(TEXT("Different names"), Names.Num() > 5);
		});

		It("make sense in every world", [this]()
		{
			for (int32 Seed = 0; Seed < 200; ++Seed)
			{
				const auto Folk = VillagePeople::Make(Seed);
				if (!TestEq(*this, TEXT("Everyone"), Folk.People.Num(), VillageSchedule::VillagerCount)) return;

				TSet<FString> Names;
				TSet<EVillagerPast> Pasts;
				for (const auto& Person : Folk.People)
				{
					Pasts.Add(Person.Past);
					Names.Add(Person.Name.ToString());
					TestTrue(TEXT("Grown up"), Person.Age >= VillagePeople::YoungestAge && Person.Age <= VillagePeople::OldestAge);
					TestTrue(TEXT("Two traits"), Person.Traits[0] != Person.Traits[1]);
					TestFalse(TEXT("Grumpy and cheerful"), Person.Has(EVillagerTrait::Grumpy) && Person.Has(EVillagerTrait::Cheerful));
					TestFalse(TEXT("Shy and a gossip"), Person.Has(EVillagerTrait::Shy) && Person.Has(EVillagerTrait::Gossip));
				}
				TestEq(*this, TEXT("Names of their own"), Names.Num(), Folk.People.Num());
				TestEq(*this, TEXT("Pasts of their own"), Pasts.Num(), Folk.People.Num());
				TestTrue(TEXT("Rivals"), Folk.Ties.Contains(EVillagerTie::Rivals));
				TestTrue(TEXT("Friends"), Folk.Ties.Contains(EVillagerTie::OldFriends));
				for (int32 One = 0; One < Folk.People.Num(); ++One)
				{
					for (int32 Other = 0; Other < Folk.People.Num(); ++Other) TestTrue(TEXT("The same from both sides"), Folk.GetTie(One, Other) == Folk.GetTie(Other, One));
				}
			}
		});
	});

	It("The people of a town are those of a village and more", [this]()
	{
		constexpr int32 Villagers = VillageSchedule::VillagerCount;
		for (int32 Seed = 0; Seed < 100; ++Seed)
		{
			const auto Village = VillagePeople::Make(Seed);
			const auto Town = VillagePeople::Make(Seed, VillageSchedule::TownsfolkCount);
			if (!TestEq(*this, TEXT("Everyone"), Town.People.Num(), VillageSchedule::TownsfolkCount)) return;

			TSet<FString> Names;
			for (const auto& Person : Town.People) Names.Add(Person.Name.ToString());
			TestEq(*this, TEXT("Names of their own"), Names.Num(), Town.People.Num());
			for (int32 One = 0; One < Villagers; ++One)
			{
				const auto& Before = Village.People[One];
				const auto& Now = Town.People[One];
				TestTrue(TEXT("The same person"), Before.Name.EqualTo(Now.Name) && Before.Age == Now.Age && Before.Traits[0] == Now.Traits[0]
					&& Before.Traits[1] == Now.Traits[1] && Before.Past == Now.Past && Before.Want == Now.Want && Before.Secret == Now.Secret);
				for (int32 Other = 0; Other < Villagers; ++Other) if (Other != One) TestTrue(TEXT("The same ties"), Village.GetTie(One, Other) == Town.GetTie(One, Other));
			}
			for (int32 One = 0; One < Town.People.Num(); ++One)
			{
				for (int32 Other = 0; Other < One; ++Other) TestTrue(TEXT("The same from both sides"), Town.GetTie(One, Other) == Town.GetTie(Other, One));
			}
		}
	});

	Describe("A line", [this]()
	{
		It("about the moment comes before one about anything", [this]()
		{
			const FVillagerLine Lines[] = {
				{ .Id = TEXT("Any"), .Text = INVTEXT("Any") },
				{ .Id = TEXT("Rain"), .Text = INVTEXT("Rain"), .Sky = EVillagerSky::Rain },
				{ .Id = TEXT("Festival"), .Text = INVTEXT("Festival"), .Event = EVillagerEvent::FestivalToday },
			};
			TArray<FVillagerHeard> Heard;
			auto Moment = MakeTalkMoment(1);
			Moment.Sky = EVillagerSky::Rain;
			Moment.Events.Add(EVillagerEvent::FestivalToday);
			TestEq(*this, TEXT("First"), SayNext(Lines, Moment, Heard), FString(TEXT("Festival")));
			TestEq(*this, TEXT("Second"), SayNext(Lines, Moment, Heard), FString(TEXT("Rain")));
			TestEq(*this, TEXT("Third"), SayNext(Lines, Moment, Heard), FString(TEXT("Any")));
			TestEq(*this, TEXT("Nothing to add"), SayNext(Lines, Moment, Heard), FString(TEXT("Any")));
			TestEq(*this, TEXT("Each kept once"), Heard.Num(), 3);
		});

		It("is not repeated before its time, unless there is nothing else", [this]()
		{
			const FVillagerLine Lines[] = {
				{ .Id = TEXT("Better"), .Text = INVTEXT("Better"), .MinHearts = 1, .RepeatDays = 5 },
				{ .Id = TEXT("Any"), .Text = INVTEXT("Any"), .RepeatDays = 5 },
			};
			TArray<FVillagerHeard> Heard;
			TestEq(*this, TEXT("Day 1"), SayNext(Lines, MakeTalkMoment(1, 1), Heard), FString(TEXT("Better")));
			TestEq(*this, TEXT("Day 2"), SayNext(Lines, MakeTalkMoment(2, 1), Heard), FString(TEXT("Any")));
			TestEq(*this, TEXT("Day 3, the oldest"), SayNext(Lines, MakeTalkMoment(3, 1), Heard), FString(TEXT("Better")));
			TestEq(*this, TEXT("Day 8, rested"), SayNext(Lines, MakeTalkMoment(8, 1), Heard), FString(TEXT("Better")));
		});

		It("waits for the hearts it needs", [this]()
		{
			const FVillagerLine Lines[] = { { .Id = TEXT("Secret"), .Text = INVTEXT("Secret"), .MinHearts = 4 } };
			TArray<FVillagerHeard> Heard;
			TestEq(*this, TEXT("A stranger"), SayNext(Lines, MakeTalkMoment(1, 3), Heard), FString(TEXT("nothing")));
			TestEq(*this, TEXT("A friend"), SayNext(Lines, MakeTalkMoment(1, 4), Heard), FString(TEXT("Secret")));
		});

		It("has an id of its own and fits on the screen", [this]()
		{
			constexpr int32 LongestLine = 100;
			TSet<FString> Ids;
			for (const auto& Line : VillagerTalk::GetLines())
			{
				TestFalse(FString::Printf(TEXT("%s is used twice"), Line.Id), Ids.Contains(Line.Id));
				Ids.Add(Line.Id);
				TestTrue(FString::Printf(TEXT("%s is short enough"), Line.Id), Line.Text.ToString().Len() <= LongestLine);
			}
		});

		It("is there for everybody, without any hearts", [this]()
		{
			for (int32 Seed = 0; Seed < 50; ++Seed)
			{
				const auto Folk = VillagePeople::Make(Seed);
				for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
				{
					auto Moment = MakeTalkMoment(1);
					Moment.Villager = Villager;
					int32 Count = 0;
					for (const auto& Line : VillagerTalk::GetLines())
					{
						if (!VillagerTalk::Fits(Line, Folk, Moment)) continue;
						++Count;
						const auto Text = VillagerTalk::Format(Line, Folk, Moment).ToString();
						TestFalse(FString::Printf(TEXT("%s is filled in"), Line.Id), Text.Contains(TEXT("{")));
					}
					TestTrue(TEXT("Enough for three days"), Count >= 3 * VillagerTalk::LinesPerDay);
				}
			}
		});
	});

	Describe("In the village", [this]()
	{
		It("a stranger says who they are, and only once", [this]()
		{
			FFarmerTestWorld Test;
			FStationContext Context;
			Context.Farmer = Test.Farmer;
			Context.DayCycle = Test.World->GetSubsystem<UDayCycleSubsystem>();
			Context.DayCycle->RestoreTime(2, 0.f);
			Context.Weather = Test.World->GetSubsystem<UWeatherSubsystem>();
			Context.Village = Test.World->GetSubsystem<UVillageLifeSubsystem>();
			Context.Villager = 0;

			const auto Options = VillageStation::GetVillagerOptions(Context);
			const auto Name = VillagePeople::Make(Context.Weather->HasSeed() ? Context.Weather->GetSeed() : 0).People[0].Name.ToString();
			TestTrue(TEXT("Talked"), VillageStation::Do(Options[0], Context));
			const auto First = VillageStation::GetMessage(Options[0], Context).ToString();
			TestTrue(TEXT("Their name"), First.StartsWith(Name));
			TestEq(*this, TEXT("Remembered"), Context.Village->GetLife().Heard[0].Line, FName(TEXT("MeetKeeper")));

			VillageStation::Do(Options[0], Context);
			TestTrue(TEXT("Something else"), VillageStation::GetMessage(Options[0], Context).ToString() != First);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
