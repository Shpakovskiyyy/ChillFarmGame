// The village's stories: the book, who plays them, their steps, endings, lines and save (D71).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "CraftBook.h"
#include "DayCycleSubsystem.h"
#include "FarmSaveGame.h"
#include "FarmSaveSubsystem.h"
#include "FarmStation.h"
#include "ItemType.h"
#include "TileWorldSubsystem.h"
#include "VillageLifeSubsystem.h"
#include "VillageSchedule.h"
#include "VillageStation.h"
#include "VillageStories.h"
#include "VillagerTalk.h"
#include "WeatherSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace VillageStoriesSpecPrivate
{
	constexpr int32 StorySeed = 7;

	const FVillageStory* FindInBook(const TCHAR* InId)
	{
		return VillageStories::GetBook().FindByPredicate([InId](const FVillageStory& InStory) { return FName(InStory.Id) == FName(InId); });
	}

	// The first pair with this tie begins the story at its first step.
	FVillageStoryRecord MakeRecord(const TCHAR* InId, const FVillageCast& InCast, EVillagerTie InTie)
	{
		FVillageStoryRecord Record;
		Record.Story = FName(InId);
		for (int32 First = 0; First < InCast.People.Num(); ++First)
		{
			for (int32 Second = First + 1; Second < InCast.People.Num(); ++Second)
			{
				if (InCast.GetTie(First, Second) != InTie) continue;
				Record.First = First;
				Record.Second = Second;
				return Record;
			}
		}
		return Record;
	}

	int32 GetFriendPoints(const FVillageLife& InLife, int32 InVillager)
	{
		for (const auto& Entry : InLife.Friends.Entries) if (Entry.Villager == InVillager) return Entry.Points;
		return 0;
	}

	bool HasStepLine(const FVillageStory& InStory, int32 InStep, EVillageStoryRole InRole, EVillagerWant InWant, int32 InChoice)
	{
		return VillagerTalk::GetLines().ContainsByPredicate([&InStory, InStep, InRole, InWant, InChoice](const FVillagerLine& InLine)
		{
			return InLine.Story && FName(InLine.Story) == FName(InStory.Id) && InLine.StoryStep == InStep && InLine.StoryRole == InRole
				&& (!InLine.Want.IsSet() || InLine.Want.GetValue() == InWant) && (InLine.Choice == INDEX_NONE || InLine.Choice == InChoice);
		});
	}

	// The option for a verb, by its answer.
	bool UseOption(const FStationContext& InContext, EStationVerb InVerb, int32 InSlot = 0)
	{
		const auto Options = VillageStation::GetVillagerOptions(InContext);
		const auto* Option = Options.FindByPredicate([InVerb, InSlot](const FStationOption& InOption) { return InOption.Verb == InVerb && InOption.Slot == InSlot; });
		return Option && Option->bEnabled && VillageStation::Do(*Option, InContext);
	}
}

BEGIN_DEFINE_SPEC(FVillageStoriesSpec, "ChillFarmGame.Farming.VillageStories", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageStoriesSpec)

void FVillageStoriesSpec::Define()
{
	using namespace VillageStoriesSpecPrivate;

	Describe("The book", [this]()
	{
		It("has a line for everybody it sends the farmer to, and an ending for every answer", [this]()
		{
			for (const auto& Story : VillageStories::GetBook())
			{
				int32 Answers = 0;
				for (int32 Index = 0; Index < Story.Steps.Num(); ++Index)
				{
					const auto& Step = Story.Steps[Index];
					const auto Where = FString::Printf(TEXT("%s, step %d"), Story.Id, Index);
					TestFalse(Where + TEXT(": a hint"), Step.Hint.IsEmpty());
					if (Step.Goal == EVillageStoryGoal::Wait)
					{
						TestTrue(Where + TEXT(": days"), Step.Days > 0);
						continue;
					}
					if (Step.Goal == EVillageStoryGoal::Bring)
					{
						TestNotNull(Where + TEXT(": the item"), UCraftBook::Get().FindItem(Step.Item));
						TestTrue(Where + TEXT(": how many"), Step.Count > 0 && Step.Answers.Num() == 1);
					}
					for (int32 Choice = 0; Choice < FMath::Max(1, Answers); ++Choice)
					{
						for (int32 Want = 0; Want < static_cast<int32>(EVillagerWant::Count); ++Want)
						{
							const auto Wanted = static_cast<EVillagerWant>(Want);
							TestTrue(Where + TEXT(": a line"), HasStepLine(Story, Index, Step.Who, Wanted, Choice));
							const auto Other = Step.Who == EVillageStoryRole::First ? EVillageStoryRole::Second : EVillageStoryRole::First;
							if (Step.bEither) TestTrue(Where + TEXT(": the other's line"), HasStepLine(Story, Index, Other, Wanted, Choice));
						}
					}
					if (Step.Goal == EVillageStoryGoal::Choose) Answers = Step.Answers.Num();
				}
				TestTrue(FString::Printf(TEXT("%s has a choice"), Story.Id), Answers > 1);
				TestEq(*this, FString::Printf(TEXT("%s has its endings"), Story.Id), Story.Endings.Num(), Answers);
			}
		});

		It("is known to every line about a story", [this]()
		{
			for (const auto& Line : VillagerTalk::GetLines())
			{
				if (!Line.Story)
				{
					TestFalse(FString::Printf(TEXT("%s has no second"), Line.Id), !Line.Topic.IsSet() && Line.Text.ToString().Contains(TEXT("{Second}")));
					continue;
				}
				const auto* Story = FindInBook(Line.Story);
				if (!TestNotNull(FString::Printf(TEXT("%s has a story"), Line.Id), Story)) continue;
				TestTrue(FString::Printf(TEXT("%s has a step"), Line.Id),
					Line.StoryStep == INDEX_NONE || Line.StoryStep == VillageStories::Done || Story->Steps.IsValidIndex(Line.StoryStep));
			}
		});
	});

	Describe("A story", [this]()
	{
		It("begins among friends only, one at a time", [this]()
		{
			const auto Folk = VillagePeople::Make(StorySeed);
			FVillageLife Life;
			TestFalse(TEXT("Not for a stranger"), VillageStories::TryStart(Life, Folk, StorySeed, 3));
			for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager) Life.AddFriendPoints(Villager, Friendship::PointsPerHeart);
			TestTrue(TEXT("With a heart each"), VillageStories::TryStart(Life, Folk, StorySeed, 3));
			TestTrue(TEXT("The ladder"), Life.Stories[0].Story == FName(TEXT("Ladder")));
			TestTrue(TEXT("Between rivals"), Folk.GetTie(Life.Stories[0].First, Life.Stories[0].Second) == EVillagerTie::Rivals);
			TestFalse(TEXT("No second one"), VillageStories::TryStart(Life, Folk, StorySeed, 30));
		});

		It("is there for every world, and they all come to an end", [this]()
		{
			for (int32 Seed = 0; Seed < 50; ++Seed)
			{
				FVillageLife Life;
				for (int32 Villager = 0; Villager < VillagePeople::Make(Seed).People.Num(); ++Villager) Life.AddFriendPoints(Villager, 5 * Friendship::PointsPerHeart);

				int32 Day = 1;
				TSet<FName> Told;
				while (Day < 400)
				{
					VillageStories::Update(Life, Day);
					if (const auto* Step = VillageStories::GetStep(Life.Stories))
					{
						if (Step->Goal != EVillageStoryGoal::Wait) VillageStories::Advance(Life, Day, 0);
					}
					else if (VillageStories::TryStart(Life, VillageStories::GetPeople(Seed, Life.Stories), Seed, Day))
					{
						Told.Add(Life.Stories.Last().Story);
					}
					++Day;
				}
				TestTrue(TEXT("Over"), !Life.Stories.IsEmpty() && Life.Stories.Last().bDone);
				TestEq(*this, TEXT("All of them"), Told.Num(), VillageStories::GetBook().Num());
				// The dream once for each of them.
				TestEq(*this, TEXT("Told"), Life.Stories.Num(), VillageStories::GetBook().Num() - 1 + VillageSchedule::VillagerCount);
			}
		});

		It("rests for some days before the next", [this]()
		{
			const auto Folk = VillagePeople::Make(StorySeed);
			FVillageLife Life;
			for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager) Life.AddFriendPoints(Villager, 5 * Friendship::PointsPerHeart);
			auto& Record = Life.Stories.Add_GetRef(MakeRecord(TEXT("Ladder"), Folk, EVillagerTie::Rivals));
			Record.StepDay = 10;
			Record.Step = FindInBook(TEXT("Ladder"))->Steps.Num();
			Record.bDone = true;
			TestFalse(TEXT("Too soon"), VillageStories::TryStart(Life, Folk, StorySeed, 10 + VillageStories::RestDays - 1));
			TestTrue(TEXT("Rested"), VillageStories::TryStart(Life, Folk, StorySeed, 10 + VillageStories::RestDays));
		});

		It("waits as long as a step says", [this]()
		{
			FVillageLife Life;
			auto& Record = Life.Stories.Add_GetRef(MakeRecord(TEXT("Dream"), VillagePeople::Make(StorySeed), EVillagerTie::Rivals));
			Record.Step = 2;
			Record.StepDay = 10;
			Life.RunNight(11);
			TestEq(*this, TEXT("Two days later"), Life.Stories[0].Step, 2);
			Life.RunNight(12);
			TestEq(*this, TEXT("Three days later"), Life.Stories[0].Step, 3);
		});
	});

	Describe("In the village", [this]()
	{
		It("the ladder is played to its peaceful end, also across a load", [this]()
		{
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			FStationContext Context;
			Context.Farmer = Test.Farmer;
			Context.DayCycle = Test.World->GetSubsystem<UDayCycleSubsystem>();
			Context.DayCycle->RestoreTime(5, 0.f);
			Context.Weather = Test.World->GetSubsystem<UWeatherSubsystem>();
			Context.Village = Test.World->GetSubsystem<UVillageLifeSubsystem>();
			const int32 Seed = Context.Weather->HasSeed() ? Context.Weather->GetSeed() : 0;

			const auto& Life = Context.Village->GetLife();
			const auto Record = MakeRecord(TEXT("Ladder"), VillagePeople::Make(Seed), EVillagerTie::Rivals);
			Context.Village->Change().Stories.Add(Record);

			// The second has nothing to say yet.
			Context.Villager = Record.Second;
			UseOption(Context, EStationVerb::Talk);
			TestEq(*this, TEXT("Not their turn"), Life.Stories[0].Step, 0);
			Context.Villager = Record.First;
			UseOption(Context, EStationVerb::Talk);
			TestEq(*this, TEXT("Heard the first"), Life.Stories[0].Step, 1);
			Context.Villager = Record.Second;
			UseOption(Context, EStationVerb::Talk);
			TestEq(*this, TEXT("Heard the second"), Life.Stories[0].Step, 2);

			Context.Villager = Record.First;
			TestFalse(TEXT("Without the stone"), UseOption(Context, EStationVerb::Story));
			const auto Stone = FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::StoneId));
			Test.Farmer->AddItem(Stone, 12);
			TestTrue(TEXT("With it"), UseOption(Context, EStationVerb::Story));
			TestEq(*this, TEXT("Ten taken"), Test.Farmer->GetInventory().Count(Stone), 2);

			auto* Save = NewObject<UFarmSaveGame>();
			Test.World->GetSubsystem<UFarmSaveSubsystem>()->Capture(*Save);
			TArray<uint8> Bytes;
			UGameplayStatics::SaveGameToMemory(Save, Bytes);
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Loaded)) return;
			Context.Village->Restore(Loaded->Village);
			if (!TestEq(*this, TEXT("Still told"), Life.Stories.Num(), 1)) return;
			TestEq(*this, TEXT("Where it was"), Life.Stories[0].Step, 3);

			Context.Villager = Record.Second;
			Test.Farmer->AddItem(FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::WoodId)), 10);
			TestTrue(TEXT("The wood"), UseOption(Context, EStationVerb::Story));

			const int32 Before = GetFriendPoints(Life, Record.First);
			constexpr int32 PeaceAnswer = 2;
			TestTrue(TEXT("Peace"), UseOption(Context, EStationVerb::Story, PeaceAnswer));
			TestTrue(TEXT("Over"), Life.Stories[0].bDone);
			TestTrue(TEXT("Better friends"), GetFriendPoints(Life, Record.First) > Before);
			TestTrue(TEXT("No longer rivals"), VillageStories::GetPeople(Seed, Life.Stories).GetTie(Record.First, Record.Second) == EVillagerTie::OldFriends);
			TestFalse(TEXT("Nothing more to answer"), UseOption(Context, EStationVerb::Story));
		});

		It("a story goes on when the day's lines are used up", [this]()
		{
			const FVillagerLine Lines[] = {
				{ .Id = TEXT("One"), .Text = INVTEXT("One") },
				{ .Id = TEXT("Two"), .Text = INVTEXT("Two") },
				{ .Id = TEXT("Three"), .Text = INVTEXT("Three") },
				{ .Id = TEXT("Four"), .Text = INVTEXT("Four") },
				{ .Id = TEXT("Step"), .Text = INVTEXT("{Other}"), .Story = TEXT("Ladder"), .StoryStep = 1, .StoryRole = EVillageStoryRole::Second, .RepeatDays = 1 },
			};
			const auto Folk = VillagePeople::Make(StorySeed);
			auto Record = MakeRecord(TEXT("Ladder"), Folk, EVillagerTie::Rivals);
			FVillagerMoment Moment;
			Moment.Villager = Record.Second;
			TArray<FVillagerHeard> Heard;
			for (int32 Talk = 0; Talk < VillagerTalk::LinesPerDay; ++Talk)
			{
				VillagerTalk::Remember(Heard, Record.Second, *VillagerTalk::Pick(Lines, Folk, Moment, Heard, StorySeed), Moment.Day);
			}

			Record.Step = 1;
			Moment.Stories = VillageStories::GetParts(MakeArrayView(&Record, 1), Record.Second);
			const auto* Line = VillagerTalk::Pick(Lines, Folk, Moment, Heard, StorySeed);
			if (!TestNotNull(TEXT("A line"), Line)) return;
			TestEq(*this, TEXT("The story's"), FString(Line->Id), FString(TEXT("Step")));

			// The step is over by the time the text is made.
			Record.Step = 2;
			Moment.Stories = VillageStories::GetParts(MakeArrayView(&Record, 1), Record.Second);
			TestEq(*this, TEXT("The name stays"), VillagerTalk::Format(*Line, Folk, Moment).ToString(), Folk.People[Record.First].Name.ToString());
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
