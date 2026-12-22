#include "VillageFriends.h"

#include "Birthdays.h"

bool FVillageFriends::IsValidVillager(int32 InVillager) const
{
	return InVillager >= 0 && InVillager < VillageFriends::VillagerCount;
}

FFriendEvent FVillageFriends::Talk(int32 InVillager, int32 InDay)
{
	if (!IsValidVillager(InVillager)) return FFriendEvent();

	auto& State = States[InVillager];
	const int32 HeartsBefore = Friendship::GetHearts(State.Points);
	const auto bApplied = Friendship::Talk(State, InDay);
	State.Points = FMath::Clamp(State.Points, 0, VillageFriends::MaxPoints);
	return FFriendEvent{ bApplied, HeartsBefore, Friendship::GetHearts(State.Points) };
}

FFriendEvent FVillageFriends::Gift(int32 InVillager, EGiftTaste InTaste, int32 InDay)
{
	if (!IsValidVillager(InVillager)) return FFriendEvent();

	auto& State = States[InVillager];
	const int32 Hearts = Friendship::GetHearts(State.Points);
	// The same once-a-day check Friendship::Gift makes, but with the village's own points.
	if (InDay == State.LastGiftDay) return FFriendEvent{ false, Hearts, Hearts };

	const int32 Added = Gifts::GetPoints(InTaste, Birthdays::IsBirthday(InVillager, InDay));
	State.Points = FMath::Clamp(State.Points + Added, 0, VillageFriends::MaxPoints);
	State.LastGiftDay = InDay;
	return FFriendEvent{ true, Hearts, Friendship::GetHearts(State.Points) };
}

void FVillageFriends::Night(int32 InDay)
{
	for (int32 i = 0; i < VillageFriends::VillagerCount; ++i)
	{
		auto& State = States[i];
		const int32 LastContact = FMath::Max(State.LastTalkDay, State.LastGiftDay);
		// Day 0 means never contacted; such a villager does not drift.
		if (LastContact == 0) continue;
		if (InDay - LastContact < VillageFriends::DriftAfterDays) continue;

		// A heart is never lost: the floor is the whole hearts the villager had before the night.
		const int32 FloorPoints = Friendship::GetHearts(State.Points) * Friendship::PointsPerHeart;
		State.Points = FMath::Max(State.Points - VillageFriends::DriftPointsPerNight, FloorPoints);
	}
}

int32 FVillageFriends::TotalHearts() const
{
	int32 Total = 0;
	for (const auto& State : States) Total += Friendship::GetHearts(State.Points);
	return Total;
}

int32 FVillageFriends::Favourite() const
{
	// A strict maximum keeps the lower index on ties; staying at -1 means everyone has 0 points.
	int32 Best = -1;
	int32 BestPoints = 0;
	for (int32 Index = 0; Index < States.Num(); ++Index)
	{
		if (States[Index].Points <= BestPoints) continue;
		BestPoints = States[Index].Points;
		Best = Index;
	}
	return Best;
}

const FFriendState& FVillageFriends::GetState(int32 InVillager) const
{
	check(IsValidVillager(InVillager));
	return States[InVillager];
}

void FVillageFriends::SetStates(const TArray<FFriendState>& InStates)
{
	// A fresh zeroed array, so entries are placed by index and the rest stays default.
	TArray<FFriendState> Zeroed;
	Zeroed.SetNumZeroed(VillageFriends::VillagerCount);
	for (int32 i = 0; i < InStates.Num() && i < VillageFriends::VillagerCount; ++i) Zeroed[i] = InStates[i];
	States = MoveTemp(Zeroed);
}

void FVillageFriendsSave::Save(const FVillageFriends& InFriends)
{
	Entries.Reset(VillageFriends::VillagerCount);
	for (int32 i = 0; i < VillageFriends::VillagerCount; ++i)
	{
		const auto& State = InFriends.GetState(i);

		auto Entry = FVillageFriendSaveEntry();
		Entry.Villager = i;
		Entry.Points = State.Points;
		Entry.LastTalkDay = State.LastTalkDay;
		Entry.LastGiftDay = State.LastGiftDay;
		Entries.Add(Entry);
	}
}

void FVillageFriendsSave::Load(FVillageFriends& OutFriends) const
{
	TArray<FFriendState> States;
	States.SetNumZeroed(VillageFriends::VillagerCount);
	for (const auto& Entry : Entries)
	{
		if (Entry.Villager < 0 || Entry.Villager >= VillageFriends::VillagerCount) continue;

		auto& State = States[Entry.Villager];
		State.Points = Entry.Points;
		State.LastTalkDay = Entry.LastTalkDay;
		State.LastGiftDay = Entry.LastGiftDay;
	}
	OutFriends.SetStates(States);
}
