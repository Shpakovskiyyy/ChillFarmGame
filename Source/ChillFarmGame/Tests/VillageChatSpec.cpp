// What villagers say to each other and call out to the farmer (D73).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"

#include "VillageChat.h"
#include "VillagePeople.h"

using namespace TileTestUtils;

namespace VillageChatSpecPrivate
{
	FVillagerMoment MakeChatMoment(int32 InVillager, int32 InDay)
	{
		FVillagerMoment Moment;
		Moment.Villager = InVillager;
		Moment.Day = InDay;
		return Moment;
	}
}

BEGIN_DEFINE_SPEC(FVillageChatSpec, "ChillFarmGame.Farming.VillageChat", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageChatSpec)

void FVillageChatSpec::Define()
{
	using namespace VillageChatSpecPrivate;

	It("has lines that are short, and ids that are unique", [this]()
	{
		constexpr int32 MostLetters = 80;
		TSet<FString> Ids;
		for (const auto& Line : VillageChat::GetLines())
		{
			TestFalse(FString::Printf(TEXT("%s is new"), Line.Id), Ids.Contains(Line.Id));
			Ids.Add(Line.Id);
			TestTrue(FString::Printf(TEXT("%s is short"), Line.Id), Line.Text.ToString().Len() <= MostLetters && Line.Reply.ToString().Len() <= MostLetters);
			TestFalse(FString::Printf(TEXT("%s says something"), Line.Id), Line.Text.IsEmpty());
		}
	});

	It("has something of its own for every tie and trait", [this]()
	{
		const auto Lines = VillageChat::GetLines();
		for (int32 Tie = 0; Tie < static_cast<int32>(EVillagerTie::Count); ++Tie)
		{
			TestTrue(FString::Printf(TEXT("Tie %d"), Tie), Lines.ContainsByPredicate([Tie](const FVillageChatLine& InLine) { return InLine.Tie == static_cast<EVillagerTie>(Tie); }));
		}
		for (int32 Trait = 0; Trait < static_cast<int32>(EVillagerTrait::Count); ++Trait)
		{
			for (const auto bCall : { false, true })
			{
				TestTrue(FString::Printf(TEXT("Trait %d"), Trait),
					Lines.ContainsByPredicate([Trait, bCall](const FVillageChatLine& InLine) { return InLine.IsCall() == bCall && InLine.Trait == static_cast<EVillagerTrait>(Trait); }));
			}
		}
	});

	It("always finds a fitting line, and leaves no name open", [this]()
	{
		for (int32 Seed = 0; Seed < 10; ++Seed)
		{
			const auto Folk = VillagePeople::Make(Seed);
			for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
			{
				for (int32 Other = INDEX_NONE; Other < Folk.People.Num(); ++Other)
				{
					if (Other == Villager) continue;
					const auto Moment = MakeChatMoment(Villager, 1 + Seed);
					const auto* Line = VillageChat::Pick(VillageChat::GetLines(), Folk, Moment, Other, {}, Seed);
					if (!TestNotNull(TEXT("A line"), Line)) return;
					TestTrue(TEXT("Fits"), VillageChat::Fits(*Line, Folk, Moment, Other));
					TestTrue(TEXT("A call has no reply"), Line->IsCall() == (Other == INDEX_NONE));
					TestFalse(TEXT("Filled in"), VillageChat::Format(Line->Text, *Line, Folk, Moment, Other).ToString().Contains(TEXT("{")));
					TestFalse(TEXT("Filled in"), VillageChat::Format(Line->Reply, *Line, Folk, Moment, Other).ToString().Contains(TEXT("{")));
				}
			}
		}
	});

	It("does not repeat itself while there is something else to say", [this]()
	{
		constexpr int32 Chats = 12;
		const auto Folk = VillagePeople::Make(5);
		TArray<FName> Recent;
		for (int32 Chat = 0; Chat < Chats; ++Chat)
		{
			const auto* Line = VillageChat::Pick(VillageChat::GetLines(), Folk, MakeChatMoment(0, 4), 1, Recent, Chat);
			if (!TestNotNull(TEXT("A line"), Line)) return;
			TestFalse(FString::Printf(TEXT("%s is new"), Line->Id), Recent.Contains(FName(Line->Id)));
			Recent.Add(FName(Line->Id));
		}
	});

	It("comes back to the oldest line when all are used up", [this]()
	{
		const auto Folk = VillagePeople::Make(5);
		const FVillageChatLine Lines[] = {
			{ .Id = TEXT("One"), .Text = FText::FromString(TEXT("One")), .Reply = FText::FromString(TEXT("Yes")) },
			{ .Id = TEXT("Two"), .Text = FText::FromString(TEXT("Two")), .Reply = FText::FromString(TEXT("Yes")) },
		};
		const auto* Line = VillageChat::Pick(Lines, Folk, MakeChatMoment(0, 4), 1, { FName(TEXT("Two")), FName(TEXT("One")) }, 1);
		if (TestNotNull(TEXT("A line"), Line)) TestEq(*this, TEXT("The oldest"), FString(Line->Id), FString(TEXT("Two")));
	});

	It("speaks of a gift only when it was for somebody else, or their own", [this]()
	{
		const auto Folk = VillagePeople::Make(5);
		auto Moment = MakeChatMoment(0, 4);
		auto& Memory = Moment.Memories.AddDefaulted_GetRef();
		Memory.Deed.Kind = EVillageDeed::GoodGift;
		Memory.Deed.About = 2;
		Memory.News = EVillagerNews::Told;
		Memory.Thing = FText::FromString(TEXT("Berries"));

		FVillageChatLine Line;
		Line.Id = TEXT("Gift");
		Line.Text = FText::FromString(TEXT("{About} got {Thing}"));
		Line.Reply = FText::FromString(TEXT("Yes"));
		Line.Deed = EVillageDeed::GoodGift;
		TestTrue(TEXT("To a third"), VillageChat::Fits(Line, Folk, Moment, 1));
		TestFalse(TEXT("Not to whoever got it"), VillageChat::Fits(Line, Folk, Moment, 2));
		TestEq(*this, TEXT("Named"), VillageChat::Format(Line.Text, Line, Folk, Moment, 1).ToString(), Folk.People[2].Name.ToString() + TEXT(" got Berries"));

		Line.bOwnDeed = true;
		TestFalse(TEXT("Not their own"), VillageChat::Fits(Line, Folk, Moment, 1));
		Memory.Deed.About = 0;
		TestTrue(TEXT("Their own"), VillageChat::Fits(Line, Folk, Moment, 1));
	});

	It("can speak of news on any day", [this]()
	{
		const auto Folk = VillagePeople::Make(5);
		for (int32 Day = 1; Day <= 3; ++Day)
		{
			auto Moment = MakeChatMoment(0, Day);
			Moment.Events.Add(EVillagerEvent::FirstMeeting);
			auto& Memory = Moment.Memories.AddDefaulted_GetRef();
			Memory.Deed.Kind = EVillageDeed::GoodGift;
			Memory.Deed.About = 2;
			Memory.News = EVillagerNews::Told;

			auto bMeeting = false;
			auto bGift = false;
			for (int32 Seed = 0; Seed < 50; ++Seed)
			{
				const auto* Call = VillageChat::Pick(VillageChat::GetLines(), Folk, Moment, INDEX_NONE, {}, Seed);
				const auto* Chat = VillageChat::Pick(VillageChat::GetLines(), Folk, Moment, 1, {}, Seed);
				bMeeting |= Call && Call->Event == EVillagerEvent::FirstMeeting;
				bGift |= Chat && Chat->Deed.IsSet();
			}
			TestTrue(FString::Printf(TEXT("Day %d: the first meeting"), Day), bMeeting);
			TestTrue(FString::Printf(TEXT("Day %d: the gift"), Day), bGift);
		}
	});

	It("gives friends more to say", [this]()
	{
		TestTrue(TEXT("Friends"), VillageChat::GetExchanges(EVillagerTie::OldFriends) > VillageChat::GetExchanges(EVillagerTie::Rivals));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
