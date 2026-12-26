#include "VillagePeople.h"

#include "Math/RandomStream.h"

#define LOCTEXT_NAMESPACE "VillagePeople"


namespace VillagePeoplePrivate
{
	// Names that suit anyone. New ones go anywhere, but they rename the people of existing worlds.
	const TCHAR* const Names[] = {
		TEXT("Rowan"), TEXT("Wren"), TEXT("Alder"), TEXT("Briar"), TEXT("Sorrel"), TEXT("Quill"), TEXT("Robin"), TEXT("Marlow"),
		TEXT("Linden"), TEXT("Ellis"), TEXT("Hollis"), TEXT("Perrin"), TEXT("Merle"), TEXT("Sage"), TEXT("Tully"), TEXT("Arden"),
		TEXT("Jory"), TEXT("Lark"), TEXT("Reed"), TEXT("Ash"), TEXT("Bryn"), TEXT("Emery"), TEXT("Kit"), TEXT("Tansy"),
	};
	static_assert(UE_ARRAY_COUNT(Names) >= VillageSchedule::TownsfolkCount);

	// Every part of a person has numbers of its own, so a new part changes none of the others.
	enum class EPart : int32
	{
		Names,
		Ties,
		Age,
		Traits,
		Past,
		Want,
		Secret,
		NewcomerTies,
	};

	FRandomStream MakePartStream(int32 InSeed, EPart InPart, int32 InVillager = 0)
	{
		constexpr int32 PeopleSalt = 0x9E09;
		const auto Village = HashCombine(GetTypeHash(InSeed), GetTypeHash(PeopleSalt));
		return FRandomStream(static_cast<int32>(HashCombine(HashCombine(Village, GetTypeHash(static_cast<int32>(InPart))), GetTypeHash(InVillager))));
	}

	bool AreOpposites(EVillagerTrait InFirst, EVillagerTrait InSecond)
	{
		const auto Is = [InFirst, InSecond](EVillagerTrait InOne, EVillagerTrait InOther)
		{
			return (InFirst == InOne && InSecond == InOther) || (InFirst == InOther && InSecond == InOne);
		};
		return Is(EVillagerTrait::Shy, EVillagerTrait::Gossip) || Is(EVillagerTrait::Grumpy, EVillagerTrait::Cheerful);
	}

	template <typename ValueType>
	void Shuffle(TArray<ValueType>& InOutValues, FRandomStream InStream)
	{
		for (int32 Index = InOutValues.Num() - 1; Index > 0; --Index) InOutValues.Swap(Index, InStream.RandHelper(Index + 1));
	}

	// The values of a part in the order they are given out, so that two villagers get the same one as late as possible.
	template <typename EnumType>
	TArray<EnumType> ShufflePart(int32 InSeed, EPart InPart)
	{
		TArray<EnumType> Values;
		for (int32 Value = 0; Value < static_cast<int32>(EnumType::Count); ++Value) Values.Add(static_cast<EnumType>(Value));
		Shuffle(Values, MakePartStream(InSeed, InPart));
		return Values;
	}

	// The place of a pair in a list of all pairs: 0-1, 0-2, ... 1-2, ...
	int32 GetPairIndex(int32 InVillager, int32 InOther, int32 InCount)
	{
		const int32 Low = FMath::Min(InVillager, InOther);
		const int32 High = FMath::Max(InVillager, InOther);
		return Low * (2 * InCount - Low - 1) / 2 + High - Low - 1;
	}

	// What the people a town adds are to everyone else. In a crowd most are only neighbours.
	EVillagerTie DrawTie(const FRandomStream& InStream)
	{
		constexpr float FriendChance = 0.08f;
		constexpr float CousinChance = 0.05f;
		constexpr float RivalChance = 0.04f;
		const auto Draw = InStream.FRand();
		if (Draw < FriendChance) return EVillagerTie::OldFriends;
		if (Draw < FriendChance + CousinChance) return EVillagerTie::Cousins;
		return Draw < FriendChance + CousinChance + RivalChance ? EVillagerTie::Rivals : EVillagerTie::Neighbours;
	}

	// The ties of a village, by pair.
	TArray<EVillagerTie> MakeVillageTies(int32 InSeed)
	{
		// Stories need people who like each other and people who do not. The rest is chance, and half of it
		// neighbours: in a village where everybody is a rival or a cousin, neither means much.
		constexpr int32 Count = VillageSchedule::VillagerCount;
		constexpr int32 PairCount = Count * (Count - 1) / 2;
		auto Stream = MakePartStream(InSeed, EPart::Ties);
		TArray<EVillagerTie> Ties = { EVillagerTie::Rivals, EVillagerTie::OldFriends };
		constexpr int32 LastTie = static_cast<int32>(EVillagerTie::Neighbours);
		while (Ties.Num() < PairCount) Ties.Add(static_cast<EVillagerTie>(FMath::Min(Stream.RandHelper(LastTie * 2), LastTie)));
		Shuffle(Ties, Stream);
		return Ties;
	}

	FText GetTraitName(EVillagerTrait InTrait)
	{
		switch (InTrait)
		{
			case EVillagerTrait::Shy:      return LOCTEXT("Shy", "shy");
			case EVillagerTrait::Gossip:   return LOCTEXT("Gossip", "a gossip");
			case EVillagerTrait::Grumpy:   return LOCTEXT("Grumpy", "grumpy");
			case EVillagerTrait::Cheerful: return LOCTEXT("Cheerful", "cheerful");
			case EVillagerTrait::Proud:    return LOCTEXT("Proud", "proud");
			default:                       return LOCTEXT("Superstitious", "superstitious");
		}
	}
}


EVillagerTie FVillageCast::GetTie(int32 InVillager, int32 InOther) const
{
	if (InVillager == InOther || !People.IsValidIndex(InVillager) || !People.IsValidIndex(InOther)) return EVillagerTie::Neighbours;
	return Ties[VillagePeoplePrivate::GetPairIndex(InVillager, InOther, People.Num())];
}

void FVillageCast::SetTie(int32 InVillager, int32 InOther, EVillagerTie InTie)
{
	if (InVillager == InOther || !People.IsValidIndex(InVillager) || !People.IsValidIndex(InOther)) return;
	Ties[VillagePeoplePrivate::GetPairIndex(InVillager, InOther, People.Num())] = InTie;
}


namespace VillagePeople
{
	FVillageCast Make(int32 InSeed, int32 InCount)
	{
		using namespace VillagePeoplePrivate;
		const int32 Count = FMath::Clamp(InCount, VillageSchedule::VillagerCount, VillageSchedule::TownsfolkCount);
		FVillageCast Folk;

		TArray<const TCHAR*> Pool(Names, UE_ARRAY_COUNT(Names));
		Shuffle(Pool, MakePartStream(InSeed, EPart::Names));
		const auto Pasts = ShufflePart<EVillagerPast>(InSeed, EPart::Past);
		const auto Wants = ShufflePart<EVillagerWant>(InSeed, EPart::Want);
		const auto Secrets = ShufflePart<EVillagerSecret>(InSeed, EPart::Secret);
		for (int32 Villager = 0; Villager < Count; ++Villager)
		{
			auto& Person = Folk.People.AddDefaulted_GetRef();
			Person.Name = FText::AsCultureInvariant(FString(Pool[Villager]));
			Person.Age = MakePartStream(InSeed, EPart::Age, Villager).RandRange(YoungestAge, OldestAge);
			Person.Past = Pasts[Villager % Pasts.Num()];
			Person.Want = Wants[Villager % Wants.Num()];
			Person.Secret = Secrets[Villager % Secrets.Num()];

			TArray<EVillagerTrait> Traits;
			for (int32 Trait = 0; Trait < static_cast<int32>(EVillagerTrait::Count); ++Trait) Traits.Add(static_cast<EVillagerTrait>(Trait));
			Shuffle(Traits, MakePartStream(InSeed, EPart::Traits, Villager));
			Person.Traits[0] = Traits[0];
			Person.Traits[1] = AreOpposites(Traits[0], Traits[1]) ? Traits[2] : Traits[1];
		}

		constexpr int32 Villagers = VillageSchedule::VillagerCount;
		const auto VillageTies = MakeVillageTies(InSeed);
		const auto NewcomerStream = MakePartStream(InSeed, EPart::NewcomerTies);
		Folk.Ties.Init(EVillagerTie::Neighbours, Count * (Count - 1) / 2);
		for (int32 Other = 1; Other < Count; ++Other)
		{
			for (int32 One = 0; One < Other; ++One)
			{
				Folk.SetTie(One, Other, Other < Villagers ? VillageTies[GetPairIndex(One, Other, Villagers)] : DrawTie(NewcomerStream));
			}
		}
		return Folk;
	}

	FText DescribeTraits(const FVillagerPerson& InPerson)
	{
		return FText::Format(LOCTEXT("Traits", "They are {0} and {1}"), VillagePeoplePrivate::GetTraitName(InPerson.Traits[0]), VillagePeoplePrivate::GetTraitName(InPerson.Traits[1]));
	}

	FText DescribePast(const FVillagerPerson& InPerson)
	{
		switch (InPerson.Past)
		{
			case EVillagerPast::Sailor:     return LOCTEXT("Sailor", "Once a sailor");
			case EVillagerPast::Miner:      return LOCTEXT("Miner", "Once a miner");
			case EVillagerPast::Performer:  return LOCTEXT("Performer", "Once a travelling performer");
			case EVillagerPast::Clockmaker: return LOCTEXT("Clockmaker", "Once a clockmaker");
			case EVillagerPast::Shepherd:   return LOCTEXT("Shepherd", "Once a shepherd");
			default:                        return LOCTEXT("Cook", "Once a cook in a big house");
		}
	}
}

#undef LOCTEXT_NAMESPACE
