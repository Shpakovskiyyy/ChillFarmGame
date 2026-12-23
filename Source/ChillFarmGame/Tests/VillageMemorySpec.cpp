// What villagers remember of the farmer's deeds and how it goes round (D70).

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
#include "VillageMemory.h"
#include "VillagerTalk.h"
#include "VillageStation.h"
#include "WeatherSubsystem.h"

#include "Kismet/GameplayStatics.h"

using namespace TileTestUtils;

namespace VillageMemorySpecPrivate
{
	// 0 and 1 are old friends, 1 and 2 cousins, 0 and 2 rivals. Nobody is shy or a gossip.
	FVillageCast MakeSmallVillage()
	{
		FVillageCast Folk;
		for (const auto* Name : { TEXT("Ash"), TEXT("Bryn"), TEXT("Kit") })
		{
			auto& Person = Folk.People.AddDefaulted_GetRef();
			Person.Name = FText::AsCultureInvariant(FString(Name));
			Person.Traits[0] = EVillagerTrait::Proud;
			Person.Traits[1] = EVillagerTrait::Superstitious;
		}
		Folk.Ties = { EVillagerTie::OldFriends, EVillagerTie::Rivals, EVillagerTie::Cousins };
		return Folk;
	}

	TArray<FVillagerMemory> Ask(const TArray<FVillageDeed>& InDeeds, int32 InVillager, int32 InDay)
	{
		return VillageMemory::GetMemories(InDeeds, MakeSmallVillage(), InVillager, InDay);
	}
}

BEGIN_DEFINE_SPEC(FVillageMemorySpec, "ChillFarmGame.Farming.VillageMemory", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageMemorySpec)

void FVillageMemorySpec::Define()
{
	using namespace VillageMemorySpecPrivate;

	Describe("A deed", [this]()
	{
		It("is kept once a day, and the first of its kind is marked", [this]()
		{
			TArray<FVillageDeed> Deeds;
			VillageMemory::Record(Deeds, EVillageDeed::Donation, INDEX_NONE, 3);
			VillageMemory::Record(Deeds, EVillageDeed::Donation, INDEX_NONE, 3);
			VillageMemory::Record(Deeds, EVillageDeed::Donation, INDEX_NONE, 4);
			VillageMemory::Record(Deeds, EVillageDeed::GoodGift, 1, 4);
			if (!TestEq(*this, TEXT("Three"), Deeds.Num(), 3)) return;
			TestTrue(TEXT("The first"), Deeds[0].bFirst);
			TestFalse(TEXT("The second"), Deeds[1].bFirst);
			TestTrue(TEXT("Another kind"), Deeds[2].bFirst);
		});

		It("is forgotten after a season, unless it was the first", [this]()
		{
			TArray<FVillageDeed> Deeds;
			VillageMemory::Record(Deeds, EVillageDeed::GoodGift, 0, 1);
			VillageMemory::Record(Deeds, EVillageDeed::GoodGift, 0, 5);
			const auto Later = Ask(Deeds, 0, 34);
			if (TestEq(*this, TEXT("Only the first"), Later.Num(), 1)) TestTrue(TEXT("From long ago"), Later[0].News == EVillagerNews::LongAgo);

			VillageMemory::Record(Deeds, EVillageDeed::GoodGift, 0, 34);
			TestEq(*this, TEXT("The second is dropped"), Deeds.Num(), 2);
			TestFalse(TEXT("The new one is no first"), Deeds[1].bFirst);
		});
	});

	Describe("News", [this]()
	{
		It("goes round through friends rather than rivals", [this]()
		{
			TArray<FVillageDeed> Deeds;
			VillageMemory::Record(Deeds, EVillageDeed::GoodGift, 0, 10);

			TestEq(*this, TEXT("Their own, not yet a memory"), Ask(Deeds, 0, 11).Num(), 0);
			const auto Own = Ask(Deeds, 0, 12);
			if (TestEq(*this, TEXT("Their own"), Own.Num(), 1)) TestTrue(TEXT("Own"), Own[0].News == EVillagerNews::Own);

			TestEq(*this, TEXT("The friend, the same day"), Ask(Deeds, 1, 10).Num(), 0);
			const auto Friend = Ask(Deeds, 1, 11);
			if (TestEq(*this, TEXT("The friend, a day later"), Friend.Num(), 1))
			{
				TestTrue(TEXT("Told"), Friend[0].News == EVillagerNews::Told);
				TestEq(*this, TEXT("By the one who got it"), Friend[0].Teller, 0);
			}

			// The rival would hear of it on day 14, their cousin tells them on day 12.
			TestEq(*this, TEXT("The rival, a day later"), Ask(Deeds, 2, 11).Num(), 0);
			const auto Rival = Ask(Deeds, 2, 12);
			if (TestEq(*this, TEXT("The rival, two days later"), Rival.Num(), 1))
			{
				TestTrue(TEXT("Relayed"), Rival[0].News == EVillagerNews::Relayed);
				TestEq(*this, TEXT("By the cousin"), Rival[0].Teller, 1);
			}
			TestEq(*this, TEXT("Still news"), Ask(Deeds, 2, 24).Num(), 1);
			TestEq(*this, TEXT("Old news"), Ask(Deeds, 2, 25).Num(), 0);
		});

		It("is quick from a gossip and slow from the shy", [this]()
		{
			auto Folk = MakeSmallVillage();
			TestEq(*this, TEXT("Rivals"), VillageMemory::GetDelay(Folk, 0, 2), 4);
			Folk.People[0].Traits[0] = EVillagerTrait::Gossip;
			TestEq(*this, TEXT("A gossip"), VillageMemory::GetDelay(Folk, 0, 2), 3);
			TestEq(*this, TEXT("Never the same day"), VillageMemory::GetDelay(Folk, 0, 1), 1);
			Folk.People[0].Traits[0] = EVillagerTrait::Shy;
			TestEq(*this, TEXT("Shy"), VillageMemory::GetDelay(Folk, 0, 2), 5);
		});

		It("of a donation reaches everybody by the next day", [this]()
		{
			TArray<FVillageDeed> Deeds;
			VillageMemory::Record(Deeds, EVillageDeed::Donation, INDEX_NONE, 10);
			for (int32 Villager = 0; Villager < 3; ++Villager)
			{
				TestEq(*this, TEXT("Not yet"), Ask(Deeds, Villager, 10).Num(), 0);
				const auto Known = Ask(Deeds, Villager, 11);
				if (TestEq(*this, TEXT("Known"), Known.Num(), 1)) TestTrue(TEXT("Told"), Known[0].News == EVillagerNews::Told);
			}
		});
	});

	Describe("A line about a deed", [this]()
	{
		It("names whom it was for and who told it", [this]()
		{
			const FVillagerLine Line = { .Id = TEXT("Passed"), .Text = INVTEXT("{Teller}: {Other}, {Thing}"), .Deed = EVillageDeed::GoodGift, .News = EVillagerNews::Relayed };
			const auto Folk = MakeSmallVillage();
			TArray<FVillageDeed> Deeds;
			VillageMemory::Record(Deeds, EVillageDeed::GoodGift, 0, 10);

			FVillagerMoment Moment;
			Moment.Villager = 2;
			Moment.Memories = Ask(Deeds, 2, 11);
			TestFalse(TEXT("Has not heard"), VillagerTalk::Fits(Line, Folk, Moment));
			Moment.Memories = Ask(Deeds, 2, 12);
			Moment.Memories[0].Thing = INVTEXT("Honey");
			TestTrue(TEXT("Has heard"), VillagerTalk::Fits(Line, Folk, Moment));
			TestEq(*this, TEXT("Text"), VillagerTalk::Format(Line, Folk, Moment).ToString(), FString(TEXT("Bryn: Ash, Honey")));
		});

		It("looks at the tie to the one it was for", [this]()
		{
			const FVillagerLine Line = { .Id = TEXT("Rival"), .Text = INVTEXT("Rival"), .Tie = EVillagerTie::Rivals, .Deed = EVillageDeed::GoodGift, .News = EVillagerNews::Told };
			const auto Folk = MakeSmallVillage();
			TArray<FVillageDeed> Deeds;
			VillageMemory::Record(Deeds, EVillageDeed::GoodGift, 0, 10);

			FVillagerMoment Moment;
			Moment.Villager = 2;
			Moment.Memories = Ask(Deeds, 2, 14);
			TestTrue(TEXT("The rival"), VillagerTalk::Fits(Line, Folk, Moment));
			Moment.Villager = 1;
			Moment.Memories = Ask(Deeds, 1, 14);
			TestFalse(TEXT("The friend"), VillagerTalk::Fits(Line, Folk, Moment));
		});

		It("comes after the day's events and before the weather, whatever else it asks for", [this]()
		{
			const FVillagerLine Event = { .Id = TEXT("Event"), .Event = EVillagerEvent::FestivalToday };
			const FVillagerLine Deed = { .Id = TEXT("Deed"), .Trait = EVillagerTrait::Proud, .Tie = EVillagerTie::Rivals, .Deed = EVillageDeed::GoodGift, .MinHearts = 1 };
			const FVillagerLine Rain = { .Id = TEXT("Rain"), .Sky = EVillagerSky::Rain };
			const FVillagerLine Gossip = { .Id = TEXT("Gossip"), .Trait = EVillagerTrait::Gossip, .OtherPast = EVillagerPast::Cook, .MinHearts = 1 };
			TestTrue(TEXT("Event"), VillagerTalk::GetScore(Event) > VillagerTalk::GetScore(Deed));
			TestTrue(TEXT("Deed"), VillagerTalk::GetScore(Deed) > VillagerTalk::GetScore(Rain));
			TestTrue(TEXT("Weather"), VillagerTalk::GetScore(Rain) > VillagerTalk::GetScore(Gossip));
		});

		It("is said once a day", [this]()
		{
			const FVillagerLine Lines[] = {
				{ .Id = TEXT("One"), .Text = INVTEXT("One"), .Deed = EVillageDeed::GoodGift },
				{ .Id = TEXT("Two"), .Text = INVTEXT("Two"), .Deed = EVillageDeed::GoodGift },
				{ .Id = TEXT("Any"), .Text = INVTEXT("Any") },
			};
			const auto Folk = MakeSmallVillage();
			TArray<FVillageDeed> Deeds;
			VillageMemory::Record(Deeds, EVillageDeed::GoodGift, 0, 10);

			FVillagerMoment Moment;
			Moment.Day = 12;
			Moment.Memories = Ask(Deeds, 0, 12);
			TArray<FVillagerHeard> Heard;
			const auto* First = VillagerTalk::Pick(Lines, Folk, Moment, Heard, 0);
			if (!TestNotNull(TEXT("A line"), First)) return;
			TestTrue(TEXT("The deed first"), First->Deed.IsSet());
			VillagerTalk::Remember(Heard, 0, *First, Moment.Day);
			const auto* Second = VillagerTalk::Pick(Lines, Folk, Moment, Heard, 0);
			if (TestNotNull(TEXT("Another line"), Second)) TestFalse(TEXT("Then something else"), Second->Deed.IsSet());
		});

		It("only uses names that the deed has", [this]()
		{
			for (const auto& Line : VillagerTalk::GetLines())
			{
				const auto Text = Line.Text.ToString();
				const auto bPublic = Line.Deed.IsSet() && (Line.Deed.GetValue() == EVillageDeed::Donation || Line.Deed.GetValue() == EVillageDeed::Prize);
				if (Text.Contains(TEXT("{Thing}"))) TestTrue(FString::Printf(TEXT("%s has a thing"), Line.Id), Line.Deed.IsSet() && !bPublic);
				if (Text.Contains(TEXT("{Teller}"))) TestTrue(FString::Printf(TEXT("%s has a teller"), Line.Id), Line.Deed.IsSet() && Line.News == EVillagerNews::Relayed);
				if (bPublic) TestFalse(FString::Printf(TEXT("%s is about nobody"), Line.Id), Text.Contains(TEXT("{Other}")) || Line.Tie.IsSet());
			}
		});
	});

	Describe("In the village", [this]()
	{
		It("a gift is remembered by name, also after a load", [this]()
		{
			FFarmerTestWorld Test;
			Test.World->GetSubsystem<UTileWorldSubsystem>()->SetGrid(MakeGrid({ TEXT("GG") }));
			const auto* Honey = UCraftBook::Get().FindItem(UCraftBook::HoneyId);
			Test.Farmer->AddItem(FItemKey::OfGoods(Honey), 1);

			FStationContext Context;
			Context.Farmer = Test.Farmer;
			Context.DayCycle = Test.World->GetSubsystem<UDayCycleSubsystem>();
			Context.DayCycle->RestoreTime(2, 0.f);
			Context.Weather = Test.World->GetSubsystem<UWeatherSubsystem>();
			Context.Village = Test.World->GetSubsystem<UVillageLifeSubsystem>();
			Context.Villager = 0;
			const auto Options = VillageStation::GetVillagerOptions(Context);
			if (!TestEq(*this, TEXT("Talk and a gift"), Options.Num(), 2)) return;
			// The first talk is about who they are.
			VillageStation::Do(Options[0], Context);
			TestTrue(TEXT("Given"), VillageStation::Do(Options[1], Context));

			auto* Save = NewObject<UFarmSaveGame>();
			Test.World->GetSubsystem<UFarmSaveSubsystem>()->Capture(*Save);
			TArray<uint8> Bytes;
			UGameplayStatics::SaveGameToMemory(Save, Bytes);
			const auto* Loaded = Cast<UFarmSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
			if (!TestNotNull(TEXT("Read back"), Loaded)) return;
			Context.Village->Restore(Loaded->Village);

			const auto& Deeds = Context.Village->GetLife().Deeds;
			if (!TestEq(*this, TEXT("One deed"), Deeds.Num(), 1)) return;
			TestTrue(TEXT("A good gift"), Deeds[0].Kind == EVillageDeed::GoodGift && Deeds[0].About == 0 && Deeds[0].Day == 2);
			TestTrue(TEXT("The honey"), FarmSave::ResolveItem(Deeds[0].Thing) == Honey);

			// The day's events come first, but they run out: no line is said twice in these days.
			auto bHeard = false;
			for (int32 Day = 4; Day <= 8; ++Day)
			{
				Context.DayCycle->RestoreTime(Day, 0.f);
				for (int32 Talk = 0; Talk < VillagerTalk::LinesPerDay; ++Talk)
				{
					VillageStation::Do(Options[0], Context);
					if (VillageStation::GetMessage(Options[0], Context).ToString().Contains(Honey->DisplayName.ToString())) bHeard = true;
				}
			}
			TestTrue(TEXT("Talks about it"), bHeard);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
