#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VillageChat.h"
#include "VillageHappenings.h"
#include "VillageLife.h"
#include "VillagePeople.h"
#include "VillagerTalk.h"

#include "TileTestUtils.h"


namespace VillageHappeningsSpecPrivate
{
	constexpr int32 Seed = 1234;

	// A fine noon on a day when anything may happen, with everybody around the farmer.
	FHappeningView MakeView(int32 InPeople = 6)
	{
		FHappeningView View;
		View.Day = 10;
		View.Hour = 12.f;
		View.Farmer = FVector2D(600.0, 0.0);
		View.StillSeconds = 100.f;
		View.QuietSeconds = 100.f;
		for (int32 Villager = 0; Villager < InPeople; ++Villager)
		{
			auto& Person = View.Villagers.AddDefaulted_GetRef();
			Person.Place = FVector2D(600.0 + 350.0 + Villager * 10.0, 0.0);
			Person.bOutside = true;
			Person.bFree = true;
			Person.Hearts = 4;
		}
		return View;
	}

	FVillageHappeningRecord MakeRecord(const TCHAR* InId, int32 InDay, const TCHAR* InEnding, TArray<int32> InCast = { 0 })
	{
		FVillageHappeningRecord Record;
		Record.Happening = FName(InId);
		Record.Day = InDay;
		Record.Ending = InEnding ? FName(InEnding) : NAME_None;
		Record.Cast = MoveTemp(InCast);
		return Record;
	}

	EHappeningBlock Ask(const TCHAR* InId, const FVillageHappeningsSave& InSave, const FHappeningView& InView, bool bInAnyway = false)
	{
		TArray<int32> Cast;
		return VillageHappenings::WhyNot(*VillageHappenings::Find(FName(InId)), VillagePeople::Make(Seed), InSave, InView, Seed, bInAnyway, Cast);
	}

	bool IsAboutNote(const FHappening& InHappening)
	{
		return InHappening.Mark == EVillageMark::Note || FCString::Strcmp(InHappening.Id, TEXT("KickMe")) == 0;
	}
}

BEGIN_DEFINE_SPEC(FVillageHappeningsSpec, "ChillFarmGame.Farming.VillageHappenings", TileTestUtils::SpecFlags)
	void TestBlock(const FString& InWhat, EHappeningBlock InActual, EHappeningBlock InExpected)
	{
		TestEqual(InWhat, FString(VillageHappenings::Describe(InActual)), FString(VillageHappenings::Describe(InExpected)));
	}
END_DEFINE_SPEC(FVillageHappeningsSpec)

void FVillageHappeningsSpec::Define()
{
	using namespace VillageHappeningsSpecPrivate;

	Describe("The book", [this]()
	{
		It("has steps that lead somewhere, roles for everybody who acts and an ending to reach", [this]()
		{
			TSet<FName> Ids;
			for (const auto& Happening : VillageHappenings::GetBook())
			{
				const FString Name(Happening.Id);
				TestFalse(Name + TEXT(": one of a kind"), Ids.Contains(FName(Happening.Id)));
				Ids.Add(FName(Happening.Id));
				TestTrue(Name + TEXT(": roles and steps"), !Happening.Roles.IsEmpty() && !Happening.Steps.IsEmpty());

				TSet<FString> Reached = { Happening.Steps[0].Id };
				auto bEnds = false;
				for (const auto& Step : Happening.Steps)
				{
					const auto Where = Name + TEXT(".") + Step.Id;
					TestTrue(Where + TEXT(": a time limit"), Step.Seconds > 0.f && Step.Seconds <= 120.f);
					TestTrue(Where + TEXT(": a way out"), !Step.Exits.IsEmpty() || !Step.Offers.IsEmpty());
					for (const auto& Act : Step.Acts)
					{
						TestTrue(Where + TEXT(": who acts"), Happening.Roles.IsValidIndex(Act.Role));
						TestTrue(Where + TEXT(": whom they go to"), Act.Move != EHappeningMove::ToRole || Happening.Roles.IsValidIndex(Act.Target));
					}
					for (const auto& Effect : Step.Effects) TestTrue(Where + TEXT(": who does it"), Happening.Roles.IsValidIndex(Effect.Role));
					for (const auto& Exit : Step.Exits)
					{
						if (Exit.Next) TestNotNull(Where + TEXT(": leads to ") + Exit.Next, Happening.FindStep(Exit.Next));
						if (Exit.Next) Reached.Add(Exit.Next);
						bEnds |= !Exit.Next && Exit.Ending;
					}
					for (const auto& Offer : Step.Offers)
					{
						TestNotNull(Where + TEXT(": an offer leads to ") + Offer.Next, Happening.FindStep(Offer.Next));
						Reached.Add(Offer.Next);
					}
					for (const auto& Cue : Step.Cues)
					{
						TestTrue(Where + TEXT(": who speaks"), Happening.Roles.IsValidIndex(Cue.Role));
						// Whoever plays it and whatever it is about, there is something to say, and something else the next time.
						for (int32 Theme = 0; Theme < Happening.Themes; ++Theme)
						{
							int32 Count = 0;
							for (const auto& Line : VillageHappenings::GetLines())
							{
								if (FName(Line.Happening) == FName(Happening.Id) && FName(Line.Cue) == FName(Cue.Line) && !Line.Trait.IsSet() && !Line.Past.IsSet()
									&& (Line.Theme == INDEX_NONE || Line.Theme == Theme)) ++Count;
							}
							TestTrue(FString::Printf(TEXT("%s: lines for %s, theme %d"), *Where, Cue.Line, Theme), Count * Happening.Themes >= 2);
						}
					}
				}
				TestTrue(Name + TEXT(": an ending"), bEnds);
				for (const auto& Step : Happening.Steps) TestTrue(Name + TEXT(": reaches ") + Step.Id, Reached.Contains(Step.Id));
			}
		});

		It("has lines that somebody says, short enough to read", [this]()
		{
			constexpr int32 LongestLine = 80;
			TSet<FName> Ids;
			for (const auto& Line : VillageHappenings::GetLines())
			{
				const FString Name(Line.Id);
				TestFalse(Name + TEXT(": one of a kind"), Ids.Contains(FName(Line.Id)));
				Ids.Add(FName(Line.Id));
				const auto Text = Line.Text.ToString();
				TestTrue(Name + TEXT(": is short: ") + Text, Text.Len() <= LongestLine);
				TestFalse(Name + TEXT(": ends without a full stop"), Text.EndsWith(TEXT(".")));
				const auto* Happening = VillageHappenings::Find(FName(Line.Happening));
				if (!TestNotNull(Name + TEXT(": has a happening"), Happening)) continue;
				const auto bSaid = Happening->Steps.ContainsByPredicate([&Line](const FHappeningStep& InStep)
				{
					return InStep.Cues.ContainsByPredicate([&Line](const FHappeningCue& InCue) { return FName(InCue.Line) == FName(Line.Cue); });
				});
				TestTrue(Name + TEXT(": has its cue"), bSaid);
				TestTrue(Name + TEXT(": is about one of the themes"), Line.Theme < Happening->Themes);
			}
		});

		// Everything but the farmer's back would give it away.
		It("never tells the player about the note", [this]()
		{
			const TCHAR* const Telling[] = { TEXT("note"), TEXT("paper"), TEXT("kick"), TEXT("back"), TEXT("sign"), TEXT("stuck"), TEXT("stick"), TEXT("read"), TEXT("writ"), TEXT("letter"),
				TEXT("pin"), TEXT("behind") };
			const auto Check = [this, &Telling](const FString& InName, const FString& InText)
			{
				// Words that begin like that: "already" says nothing.
				TArray<FString> Said;
				InText.ParseIntoArrayWS(Said);
				for (const auto* Word : Telling)
				{
					TestFalse(InName + TEXT(" does not say ") + Word, Said.ContainsByPredicate([Word](const FString& InWord) { return InWord.StartsWith(Word, ESearchCase::IgnoreCase); }));
				}
			};
			int32 Count = 0;
			for (const auto& Line : VillageHappenings::GetLines())
			{
				if (!IsAboutNote(*VillageHappenings::Find(FName(Line.Happening)))) continue;
				Check(Line.Id, Line.Text.ToString());
				++Count;
			}
			TestTrue(TEXT("there are lines to check"), Count > 30);
			const auto IsNoteTopic = [](const FHappeningTopic& InTopic)
			{
				const auto* Happening = InTopic.IsSet() ? VillageHappenings::Find(FName(InTopic.Happening)) : nullptr;
				return Happening && IsAboutNote(*Happening);
			};
			int32 Later = 0;
			for (const auto& Line : VillagerTalk::GetLines())
			{
				if (!IsNoteTopic(Line.Topic)) continue;
				Check(Line.Id, Line.Text.ToString());
				++Later;
			}
			TestTrue(TEXT("and later ones"), Later > 3);
			for (const auto& Line : VillageChat::GetLines()) TestFalse(FString(Line.Id) + TEXT(": nobody chats about it"), IsNoteTopic(Line.Topic));
			for (const auto& Happening : VillageHappenings::GetBook())
			{
				if (!IsAboutNote(Happening)) continue;
				for (const auto& Step : Happening.Steps)
				{
					TestTrue(FString(Happening.Id) + TEXT(": nothing on the wheel"), Step.Offers.IsEmpty());
					TestFalse(FString(Happening.Id) + TEXT(": no message"), Step.Effects.ContainsByPredicate([](const FHappeningEffect& InEffect) { return InEffect.Kind == EHappeningEffect::Tell; }));
				}
			}
		});
	});

	Describe("Who plays", [this]()
	{
		It("finds a cast for every happening in nearly every village with the right people", [this]()
		{
			constexpr int32 Villages = 60;
			for (const auto& Happening : VillageHappenings::GetBook())
			{
				int32 Found = 0;
				int32 Able = 0;
				for (int32 Index = 0; Index < Villages; ++Index)
				{
					const auto Folk = VillagePeople::Make(Index * 7919);
					// Not every village has somebody who writes poems.
					const auto& Secret = Happening.Roles[0].Secret;
					if (Secret.IsSet() && !Folk.People.ContainsByPredicate([&Secret](const FVillagerPerson& InPerson) { return InPerson.Secret == Secret.GetValue(); })) continue;
					++Able;
					auto View = MakeView();
					for (auto& Person : View.Villagers) Person.Place = FVector2D(600.0 + (Happening.LeastReach + Happening.MostReach) * 0.5, 0.0);
					FVillageHappeningsSave Save;
					if (Happening.Mark != EVillageMark::None) Save.SetMark(Happening.Mark, 0, View.Day);
					const auto Cast = VillageHappenings::ChooseCast(Happening, Folk, Save, View, Index);
					if (Cast.IsEmpty()) continue;
					++Found;
					TestEqual(FString(Happening.Id) + TEXT(": everybody is there once"), TSet<int32>(Cast).Num(), Happening.Roles.Num());
				}
				TestTrue(FString::Printf(TEXT("%s: %d of %d villages"), Happening.Id, Found, Able), Able >= Villages / 2 && Found >= Able * 4 / 5);
			}
		});

		It("does not count on six people", [this]()
		{
			// A town: the same six, eight times over, and only the last few are near.
			auto Folk = VillagePeople::Make(Seed);
			const auto Six = Folk.People;
			while (Folk.People.Num() < 48) Folk.People.Append(Six);
			auto View = MakeView(48);
			for (int32 Villager = 0; Villager < 40; ++Villager) View.Villagers[Villager].Place.X += 50000.0;
			const auto Cast = VillageHappenings::ChooseCast(*VillageHappenings::Find(TEXT("KickMe")), Folk, {}, View, Seed);
			if (TestEqual(TEXT("one plays"), Cast.Num(), 1)) TestTrue(TEXT("from those who are near"), Cast[0] >= 40);
		});

		It("leaves out who is indoors, in a talk or far away", [this]()
		{
			auto View = MakeView();
			for (auto& Person : View.Villagers) Person.bFree = false;
			TestBlock(TEXT("in a talk"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::NobodyFits);
			View = MakeView();
			for (auto& Person : View.Villagers) Person.bOutside = false;
			TestBlock(TEXT("indoors"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::NobodyFits);
			View = MakeView();
			for (auto& Person : View.Villagers) Person.Place.X += 100000.0;
			TestBlock(TEXT("far away"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::NobodyFits);
			View = MakeView();
			View.CanWalkUp = [](int32) { return false; };
			TestBlock(TEXT("across the river"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::NobodyFits);
			TestBlock(TEXT("not even when asked for"), Ask(TEXT("KickMe"), {}, View, true), EHappeningBlock::NobodyFits);
		});
	});

	Describe("When", [this]()
	{
		It("says why something cannot happen", [this]()
		{
			TestBlock(TEXT("a good day"), Ask(TEXT("KickMe"), {}, MakeView()), EHappeningBlock::None);

			auto View = MakeView();
			View.Farmer.Reset();
			TestBlock(TEXT("nobody to see it"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::FarmerAway);
			View = MakeView();
			View.bBusy = true;
			TestBlock(TEXT("in a menu"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::FarmerBusy);
			TestBlock(TEXT("in a menu, whatever is asked for"), Ask(TEXT("KickMe"), {}, View, true), EHappeningBlock::FarmerBusy);
			View = MakeView();
			View.Day = 2;
			TestBlock(TEXT("a new farmer"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::TooSoon);
			View = MakeView();
			View.Hour = 7.f;
			TestBlock(TEXT("early in the morning"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::WrongHour);
			View = MakeView();
			View.Farmer = FVector2D(20000.0, 0.0);
			TestBlock(TEXT("far from the well"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::WrongPlace);
			View = MakeView();
			View.StillSeconds = 0.f;
			TestBlock(TEXT("walking by"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::NotStill);
			View = MakeView();
			View.QuietSeconds = 1.f;
			TestBlock(TEXT("just arrived"), Ask(TEXT("KickMe"), {}, View), EHappeningBlock::JustNow);
			TestBlock(TEXT("nothing to smile at"), Ask(TEXT("NoteSmile"), {}, MakeView()), EHappeningBlock::NoMark);
			TestBlock(TEXT("not even when asked for"), Ask(TEXT("NoteSmile"), {}, MakeView(), true), EHappeningBlock::NoMark);
		});

		It("is rare: a quiet day follows, then it gets likelier, and the same one rests", [this]()
		{
			FVillageHappeningsSave Save;
			Save.Record(MakeRecord(TEXT("KickMe"), 10, TEXT("Left")));
			TestFalse(TEXT("not twice a day"), VillageHappenings::IsDay(Save, Seed, 10));
			TestFalse(TEXT("not the day after"), VillageHappenings::IsDay(Save, Seed, 11));
			TestTrue(TEXT("for sure after five"), VillageHappenings::IsDay(Save, Seed, 15));
			int32 Days = 0;
			constexpr int32 Seeds = 400;
			for (int32 Index = 0; Index < Seeds; ++Index) if (VillageHappenings::IsDay(Save, Index, 12)) ++Days;
			TestTrue(FString::Printf(TEXT("about half of the second days: %d of %d"), Days, Seeds), Days > Seeds * 2 / 5 && Days < Seeds * 3 / 5);

			auto View = MakeView();
			View.Day = 20;
			TestBlock(TEXT("the same one rests"), Ask(TEXT("KickMe"), Save, View), EHappeningBlock::Resting);
			View.Day = 31;
			TestBlock(TEXT("and comes again"), Ask(TEXT("KickMe"), Save, View), EHappeningBlock::None);
		});

		It("tries again what came to nothing, but not all day", [this]()
		{
			FVillageHappeningsSave Save;
			Save.Record(MakeRecord(TEXT("KickMe"), 10, nullptr));
			TestBlock(TEXT("again"), Ask(TEXT("KickMe"), Save, MakeView()), EHappeningBlock::None);
			Save.Record(MakeRecord(TEXT("KickMe"), 10, nullptr));
			TestBlock(TEXT("tomorrow"), Ask(TEXT("KickMe"), Save, MakeView()), EHappeningBlock::Enough);
		});

		It("is not stopped for good when the clock is set back", [this]()
		{
			FVillageHappeningsSave Save;
			Save.Record(MakeRecord(TEXT("KickMe"), 90, TEXT("Left")));
			TestBlock(TEXT("on day 10"), Ask(TEXT("KickMe"), Save, MakeView()), EHappeningBlock::None);
			TestTrue(TEXT("nobody remembers the future"), VillageHappenings::GetMemories(Save, 0, 10).IsEmpty());
		});
	});

	Describe("The note", [this]()
	{
		It("draws smiles, then more, and comes off", [this]()
		{
			FVillageHappeningsSave Save;
			Save.SetMark(EVillageMark::Note, 0, 10);
			TestBlock(TEXT("no second note"), Ask(TEXT("KickMe"), Save, MakeView(), true), EHappeningBlock::HasMark);
			TestBlock(TEXT("smiles first"), Ask(TEXT("NoteSmile"), Save, MakeView()), EHappeningBlock::None);
			TestBlock(TEXT("nobody helps yet"), Ask(TEXT("NotePeel"), Save, MakeView()), EHappeningBlock::AfterOthers);

			TArray<int32> Cast;
			const auto Folk = VillagePeople::Make(Seed);
			for (int32 Index = 0; Index < 30; ++Index)
			{
				const auto* Smile = VillageHappenings::Find(TEXT("NoteSmile"));
				if (VillageHappenings::WhyNot(*Smile, Folk, Save, MakeView(), Index, false, Cast) == EHappeningBlock::None) TestFalse(TEXT("not whoever did it"), Cast.Contains(0));
			}

			Save.Record(MakeRecord(TEXT("NoteSmile"), 10, TEXT("Seen"), { 1 }));
			Save.Record(MakeRecord(TEXT("NoteSmile"), 10, TEXT("Seen"), { 2 }));
			Save.Record(MakeRecord(TEXT("NoteWhisper"), 10, TEXT("Seen"), { 3, 4 }));
			TestBlock(TEXT("on some days somebody helps"), Ask(TEXT("NotePeel"), Save, MakeView(), true), EHappeningBlock::None);
			for (int32 Index = 0; Index < 30; ++Index)
			{
				const auto* Smile = VillageHappenings::Find(TEXT("NoteSmile"));
				if (VillageHappenings::WhyNot(*Smile, Folk, Save, MakeView(), Index, false, Cast) == EHappeningBlock::None) TestFalse(TEXT("nobody smiles twice"), Cast[0] == 1 || Cast[0] == 2);
			}
		});

		It("lasts until the night", [this]()
		{
			FVillageLife Life;
			Life.Happenings.SetMark(EVillageMark::Note, 3, 10);
			TestNotNull(TEXT("on the day"), Life.Happenings.FindMark(EVillageMark::Note, 10));
			TestNull(TEXT("not on another day, when the clock was set"), Life.Happenings.FindMark(EVillageMark::Note, 11));
			Life.RunNight(10);
			TestTrue(TEXT("gone in the morning"), Life.Happenings.Marks.IsEmpty());
		});
	});

	Describe("What is left", [this]()
	{
		It("is nothing for an old save", [this]()
		{
			const FVillageLife Life;
			TestTrue(TEXT("no records and no marks"), Life.Happenings.Records.IsEmpty() && Life.Happenings.Marks.IsEmpty());
			TestTrue(TEXT("no memories"), VillageHappenings::GetMemories(Life.Happenings, 0, 50).IsEmpty());
			TestBlock(TEXT("and it can begin"), Ask(TEXT("KickMe"), Life.Happenings, MakeView()), EHappeningBlock::None);
		});

		It("is remembered from the next day on, for two weeks", [this]()
		{
			FVillageHappeningsSave Save;
			Save.Record(MakeRecord(TEXT("KickMe"), 10, TEXT("Left"), { 3 }));
			Save.Record(MakeRecord(TEXT("NoteKick"), 10, nullptr, { 4 }));
			TestTrue(TEXT("not on the day itself"), VillageHappenings::GetMemories(Save, 3, 10).IsEmpty());
			const auto Memories = VillageHappenings::GetMemories(Save, 3, 11);
			if (TestEqual(TEXT("not what came to nothing"), Memories.Num(), 1)) TestEqual(TEXT("their part"), Memories[0].Role, 0);
			TestEqual(TEXT("others heard of it"), VillageHappenings::GetMemories(Save, 1, 11)[0].Role, static_cast<int32>(INDEX_NONE));
			TestTrue(TEXT("forgotten"), VillageHappenings::GetMemories(Save, 3, 10 + VillageHappenings::RememberDays + 1).IsEmpty());
			Save.Record(MakeRecord(TEXT("KickMe"), 10 + VillageHappenings::RecordDays + 1, TEXT("Left")));
			TestEqual(TEXT("the save does not grow for ever"), Save.Records.Num(), 1);
		});

		It("gives villagers something to say, about scenes and endings that exist", [this]()
		{
			const auto Check = [this](const TCHAR* InId, const FHappeningTopic& InTopic)
			{
				if (!InTopic.IsSet()) return;
				const auto* Happening = VillageHappenings::Find(FName(InTopic.Happening));
				if (!TestNotNull(FString(InId) + TEXT(": a scene"), Happening)) return;
				TestTrue(FString(InId) + TEXT(": a role and a theme"), InTopic.Role < Happening->Roles.Num() && InTopic.Theme < Happening->Themes);
				if (!InTopic.Ending) return;
				auto bEnds = false;
				for (const auto& Other : VillageHappenings::GetBook())
				{
					for (const auto& Step : Other.Steps)
					{
						for (const auto& Exit : Step.Exits) bEnds |= &Other == Happening && Exit.Ending && FCString::Strcmp(Exit.Ending, InTopic.Ending) == 0;
						for (const auto& Effect : Step.Effects)
						{
							bEnds |= Effect.Kind == EHappeningEffect::Amend && FCString::Strcmp(Effect.Happening, InTopic.Happening) == 0 && FCString::Strcmp(Effect.Ending, InTopic.Ending) == 0;
						}
					}
				}
				TestTrue(FString(InId) + TEXT(": an ending"), bEnds);
			};
			for (const auto& Line : VillagerTalk::GetLines()) Check(Line.Id, Line.Topic);
			for (const auto& Line : VillageChat::GetLines()) Check(Line.Id, Line.Topic);
		});

		It("comes up in one talk a day, and in chats only among those who were not in it", [this]()
		{
			const auto Folk = VillagePeople::Make(Seed);
			FVillageHappeningsSave Save;
			Save.Record(MakeRecord(TEXT("Race"), 10, TEXT("Won"), { 2 }));
			Save.Record(MakeRecord(TEXT("Applause"), 11, TEXT("Joined"), { 2, 3, 4 }));
			FVillagerMoment Moment;
			Moment.Villager = 2;
			Moment.Day = 12;
			Moment.Happenings = VillageHappenings::GetMemories(Save, Moment.Villager, Moment.Day);
			TArray<FVillagerHeard> Heard;
			int32 Count = 0;
			for (int32 Talk = 0; Talk < VillagerTalk::LinesPerDay; ++Talk)
			{
				const auto* Line = VillagerTalk::Pick(VillagerTalk::GetLines(), Folk, Moment, Heard, Seed);
				if (!TestNotNull(TEXT("something to say"), Line)) return;
				if (Line->Topic.IsSet()) ++Count;
				VillagerTalk::Remember(Heard, Moment.Villager, *Line, Moment.Day);
			}
			TestEqual(TEXT("once"), Count, 1);

			const auto* Race = VillageChat::GetLines().FindByPredicate([](const FVillageChatLine& InLine) { return FCString::Strcmp(InLine.Id, TEXT("NewsRace")) == 0; });
			if (!TestNotNull(TEXT("the news"), Race)) return;
			TestFalse(TEXT("not by who was in it"), VillageChat::Fits(*Race, Folk, Moment, 1));
			Moment.Villager = 0;
			Moment.Happenings = VillageHappenings::GetMemories(Save, Moment.Villager, Moment.Day);
			TestFalse(TEXT("not to who was in it"), VillageChat::Fits(*Race, Folk, Moment, 2));
			TestTrue(TEXT("among the others"), VillageChat::Fits(*Race, Folk, Moment, 1));
			TestTrue(TEXT("with the name"), VillageChat::Format(Race->Text, *Race, Folk, Moment, 1).ToString().Contains(Folk.People[2].Name.ToString()));
		});

		It("changes the theme and the words of the next time", [this]()
		{
			const auto& Whisper = *VillageHappenings::Find(TEXT("NoteWhisper"));
			FVillageHappeningsSave Save;
			TSet<int32> Themes;
			for (int32 Time = 0; Time < Whisper.Themes; ++Time)
			{
				auto Record = MakeRecord(Whisper.Id, 10 + Time, TEXT("Seen"));
				Record.Theme = VillageHappenings::PickTheme(Whisper, Save, Seed);
				Themes.Add(Record.Theme);
				Save.Record(MoveTemp(Record));
			}
			TestEqual(TEXT("each theme once before any comes back"), Themes.Num(), Whisper.Themes);

			const auto Person = VillagePeople::Make(Seed).People[0];
			TArray<FName> Said;
			for (int32 Time = 0; Time < 5; ++Time)
			{
				const auto* Line = VillageHappenings::PickLine(VillageHappenings::GetLines(), TEXT("KickMe"), TEXT("Greet"), 0, Person, Said, Time);
				if (!TestNotNull(TEXT("a line"), Line)) return;
				TestFalse(FString::Printf(TEXT("%s is new"), Line->Id), Said.Contains(FName(Line->Id)) && Time < 4);
				Said.Add(FName(Line->Id));
			}
		});
	});
}

#endif
