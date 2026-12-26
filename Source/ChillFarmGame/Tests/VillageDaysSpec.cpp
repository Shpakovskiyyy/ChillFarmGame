// What villagers do with their free hours, and where that puts them (D76).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"

#include "Birthdays.h"
#include "FarmCalendar.h"
#include "Festivals.h"
#include "VillageDays.h"
#include "VillageJobs.h"
#include "VillageLayout.h"
#include "VillagePeople.h"
#include "VillagerPosts.h"
#include "VillageSchedule.h"

using namespace TileTestUtils;

namespace VillageDaysSpecPrivate
{
	constexpr int32 DaysMapSize = 80;
	constexpr int32 DaysToTry = 30;
	constexpr int32 SeedsToTry = 12;

	// A village on flat grass with a pond to the west.
	FVillagePlan MakeDaysVillage(FTileGrid& OutGrid, int32 InSeed)
	{
		constexpr int32 PondEast = 18;
		OutGrid = FTileGrid(MakeLayout(DaysMapSize, DaysMapSize));
		for (int32 Y = 0; Y < DaysMapSize; ++Y)
		{
			for (int32 X = 0; X < DaysMapSize; ++X)
			{
				const auto bPond = X > 8 && X < PondEast && Y > 30 && Y < 50;
				OutGrid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetType(bPond ? ETileType::Water : ETileType::Grass).SetBiome(EBiomeType::Plains));
			}
		}

		FVillagePlan Plan;
		Plan.Centre = FIntPoint(DaysMapSize / 2, DaysMapSize / 2);
		Plan.Buildings = VillageLayout::Build(OutGrid, Plan.Centre, InSeed);
		for (const auto& Building : Plan.Buildings)
		{
			for (int32 Y = 0; Y < Building.Size.Y; ++Y)
			{
				for (int32 X = 0; X < Building.Size.X; ++X) OutGrid.ApplyMutation(Building.NW + FIntPoint(X, Y), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			}
		}
		return Plan;
	}
}

BEGIN_DEFINE_SPEC(FVillageDaysSpec, "ChillFarmGame.Farming.VillageDays", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageDaysSpec)

void FVillageDaysSpec::Define()
{
	using namespace VillageDaysSpecPrivate;

	Describe("The plans", [this]()
	{
		It("are the same for the same day", [this]()
		{
			const auto Folk = VillagePeople::Make(3);
			for (int32 Day = 1; Day <= DaysToTry; ++Day)
			{
				const auto First = VillageDays::Make(Folk, 3, Day);
				const auto Second = VillageDays::Make(Folk, 3, Day);
				TestTrue(TEXT("Seats"), First.Seats == Second.Seats);
				for (int32 Villager = 0; Villager < First.Outings.Num(); ++Villager)
				{
					if (!TestEq(*this, TEXT("Outings"), First.Outings[Villager].Num(), Second.Outings[Villager].Num())) return;
					for (int32 Index = 0; Index < First.Outings[Villager].Num(); ++Index)
					{
						TestTrue(TEXT("Activity"), First.Outings[Villager][Index].Activity == Second.Outings[Villager][Index].Activity);
					}
				}
			}
		});

		It("bring everyone to several places in two weeks", [this]()
		{
			for (int32 Seed = 0; Seed < SeedsToTry; ++Seed)
			{
				const auto Folk = VillagePeople::Make(Seed);
				TArray<TSet<EVillageActivity>> Done;
				Done.SetNum(Folk.People.Num());
				for (int32 Day = 1; Day <= 14; ++Day)
				{
					const auto Plan = VillageDays::Make(Folk, Seed, Day);
					for (int32 Villager = 0; Villager < Done.Num(); ++Villager) for (const auto& Outing : Plan.Outings[Villager]) Done[Villager].Add(Outing.Activity);
				}
				for (const auto& Activities : Done) TestTrue(FString::Printf(TEXT("Seed %d: at least three"), Seed), Activities.Num() >= 3);
			}
		});

		It("never overlap, and two friends plan the same", [this]()
		{
			int32 Visits = 0;
			for (int32 Seed = 0; Seed < SeedsToTry; ++Seed)
			{
				const auto Folk = VillagePeople::Make(Seed);
				for (int32 Day = 1; Day <= DaysToTry; ++Day)
				{
					const auto Plan = VillageDays::Make(Folk, Seed, Day);
					for (int32 Villager = 0; Villager < Plan.Outings.Num(); ++Villager)
					{
						auto Until = 0.f;
						for (const auto& Outing : Plan.Outings[Villager])
						{
							TestTrue(TEXT("After the one before"), Outing.From >= Until && Outing.To > Outing.From);
							Until = Outing.To;
							if (Outing.Activity != EVillageActivity::Friend) continue;

							++Visits;
							const auto* Other = Plan.Find(Outing.With, Outing.From);
							if (!TestNotNull(TEXT("The friend is free"), Other)) return;
							TestTrue(TEXT("Together"), Other->Activity == EVillageActivity::Friend && Other->With == Villager && Other->To == Outing.To && Other->bHost != Outing.bHost);
							TestTrue(TEXT("Close"), VillageDays::AreClose(Folk, Villager, Outing.With));
						}
					}
				}
			}
			TestTrue(TEXT("Friends meet"), Visits > 0);
		});

		It("leave out the water for whoever cannot swim", [this]()
		{
			for (int32 Seed = 0; Seed < SeedsToTry * 3; ++Seed)
			{
				const auto Folk = VillagePeople::Make(Seed);
				for (int32 Day = 1; Day <= DaysToTry; ++Day)
				{
					const auto Plan = VillageDays::Make(Folk, Seed, Day);
					for (int32 Villager = 0; Villager < Plan.Outings.Num(); ++Villager)
					{
						if (Folk.People[Villager].Secret != EVillagerSecret::CannotSwim) continue;
						for (const auto& Outing : Plan.Outings[Villager]) TestTrue(TEXT("Not by the water"), Outing.Activity != EVillageActivity::Water);
					}
				}
			}
		});
	});

	Describe("The plans of a town", [this]()
	{
		It("send people to the shops and the inn, and close neither", [this]()
		{
			int32 Errands = 0;
			int32 InnGuests = 0;
			for (int32 Seed = 0; Seed < SeedsToTry; ++Seed)
			{
				const auto Folk = VillagePeople::Make(Seed, VillageSchedule::TownsfolkCount);
				for (int32 Day = 1; Day <= DaysToTry; ++Day)
				{
					const auto Plan = VillageDays::Make(Folk, Seed, Day);
					for (int32 Villager = 0; Villager < Plan.Outings.Num(); ++Villager)
					{
						const auto Where = FString::Printf(TEXT("Seed %d, day %d, villager %d"), Seed, Day, Villager);
						const auto& Outings = Plan.Outings[Villager];
						for (int32 Index = 0; Index < Outings.Num(); ++Index)
						{
							const auto& Outing = Outings[Index];
							for (int32 Other = Index + 1; Other < Outings.Num(); ++Other)
							{
								TestTrue(Where + TEXT(": one thing at a time"), Outing.To <= Outings[Other].From || Outings[Other].To <= Outing.From);
							}
							if (Outing.Activity != EVillageActivity::Visit) continue;

							const auto bEvening = Outing.From >= VillageSchedule::GetShopHours().Close;
							TestTrue(Where + TEXT(": to a shop"), VillageJobs::Get(Outing.With).bShop && Outing.With != Villager);
							TestTrue(Where + TEXT(": room for them"), Outing.Slot < (bEvening ? VillageDays::MaxInnGuests : VillageDays::MaxCustomers));
							if (bEvening) TestEq(*this, Where + TEXT(": in the evening the inn"), Outing.With, VillageJobs::Innkeeper);
							else TestFalse(Where + TEXT(": their own shop stays open"), VillageJobs::Get(Villager).bShop);

							const auto* Host = Plan.Find(Outing.With, Outing.From);
							TestTrue(Where + TEXT(": somebody is there"), !Birthdays::IsBirthday(Outing.With, Day) && (!Host || Host->Activity == EVillageActivity::Work));
							++(bEvening ? InnGuests : Errands);
						}
					}
				}
			}
			TestTrue(TEXT("Errands"), Errands > SeedsToTry * DaysToTry);
			TestTrue(TEXT("Guests at the inn"), InnGuests > SeedsToTry * DaysToTry);
		});

		It("bring only those who are close to a birthday", [this]()
		{
			const auto Folk = VillagePeople::Make(3, VillageSchedule::TownsfolkCount);
			int32 Checked = 0;
			for (int32 Day = 1; Day <= FarmCalendar::DaysPerSeason * 4; ++Day)
			{
				int32 Who = INDEX_NONE;
				int32 Birthdayers = 0;
				for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
				{
					if (!Birthdays::IsBirthday(Villager, Day)) continue;
					Who = Villager;
					++Birthdayers;
				}
				// On the closed day the free hours end when the party begins.
				const auto Shop = VillageSchedule::GetShopHours();
				if (Birthdayers != 1 || !Festivals::GetName(Day).IsEmpty() || ShopHours::GetWeekday(Day) == Shop.ClosedWeekday) continue;

				++Checked;
				const auto Plan = VillageDays::Make(Folk, 3, Day);
				const auto Evening = Shop.Close + 0.1f;
				for (int32 Villager = 0; Villager < Folk.People.Num(); ++Villager)
				{
					if (Villager == Who || VillageJobs::Get(Villager).bEvenings) continue;
					const auto bPlans = Plan.Find(Villager, Evening) != nullptr;
					TestEq(*this, FString::Printf(TEXT("Day %d, villager %d has plans of their own"), Day, Villager), bPlans, !VillageDays::AreClose(Folk, Villager, Who));
				}
			}
			TestTrue(TEXT("Birthdays"), Checked > 0);
		});
	});

	Describe("The places", [this]()
	{
		It("keep the shops staffed and give nobody the same tile", [this]()
		{
			const auto Shop = VillageSchedule::GetShopHours();
			for (int32 Seed = 0; Seed < SeedsToTry; ++Seed)
			{
				FTileGrid Grid;
				const auto Village = MakeDaysVillage(Grid, Seed);
				if (!TestTrue(TEXT("A village"), !Village.Buildings.IsEmpty())) return;
				const auto Spots = VillagePosts::FindSpots(Village, Grid);
				TestTrue(TEXT("Spots by the water"), !Spots.Water.IsEmpty());
				TestTrue(TEXT("Spots to stroll to"), Spots.Stroll.Num() > 2);

				const auto Folk = VillagePeople::Make(Seed);
				for (int32 Day = 1; Day <= DaysToTry; ++Day)
				{
					const auto Plan = VillageDays::Make(Folk, Seed, Day);
					for (auto Hour = 6.f; Hour < 24.f; Hour += 0.25f)
					{
						TSet<FIntPoint> Taken;
						for (int32 Villager = 0; Villager < VillageSchedule::VillagerCount; ++Villager)
						{
							const auto What = FString::Printf(TEXT("Seed %d, day %d, hour %.2f, villager %d"), Seed, Day, Hour, Villager);
							const auto Post = VillagePosts::GetPlannedPost(Villager, Village, Grid, Plan, Spots, Hour, false, Shop);
							const auto bLunch = Hour >= VillageSchedule::LunchStart && Hour < VillageSchedule::LunchEnd;
							if (Villager < VillageSchedule::ShopkeeperCount && ShopHours::IsOpen(Day, Hour, Shop) && !bLunch && !Birthdays::IsBirthday(Villager, Day))
							{
								if (!TestTrue(What + TEXT(": at the shop"), Post == VillagePosts::GetPost(Villager, Village, Grid, Day, Hour, false, Shop))) return;
							}
							if (Post.bIndoors) continue;

							if (!TestFalse(What + TEXT(": a tile of their own"), Taken.Contains(Post.Tile))) return;
							Taken.Add(Post.Tile);
							const auto* Tile = Grid.FindTile(Post.Tile);
							if (!TestTrue(What + TEXT(": dry and free"), Tile && Tile->Type != ETileType::Water && !Tile->HasFlag(ETileFlags::Occupied))) return;
						}
					}
				}
			}
		});

		It("bring two friends next to each other", [this]()
		{
			int32 Visits = 0;
			int32 OnSquare = 0;
			for (int32 Seed = 0; Seed < SeedsToTry; ++Seed)
			{
				FTileGrid Grid;
				const auto Village = MakeDaysVillage(Grid, Seed);
				const auto Spots = VillagePosts::FindSpots(Village, Grid);
				const auto Folk = VillagePeople::Make(Seed);
				for (int32 Day = 1; Day <= DaysToTry; ++Day)
				{
					const auto Plan = VillageDays::Make(Folk, Seed, Day);
					for (int32 Villager = 0; Villager < Plan.Outings.Num(); ++Villager)
					{
						for (const auto& Outing : Plan.Outings[Villager])
						{
							if (Outing.Activity != EVillageActivity::Friend) continue;
							const auto One = VillagePosts::GetPlannedPost(Villager, Village, Grid, Plan, Spots, Outing.From, false, VillageSchedule::GetShopHours());
							const auto Other = VillagePosts::GetPlannedPost(Outing.With, Village, Grid, Plan, Spots, Outing.From, false, VillageSchedule::GetShopHours());
							const auto Apart = One.Tile - Other.Tile;
							++Visits;
							// Without room at the house they have their seats on the square.
							const auto IsSeat = [&Village](const FIntPoint& InTile) { return FMath::Max(FMath::Abs(InTile.X - Village.Centre.X), FMath::Abs(InTile.Y - Village.Centre.Y)) <= 2; };
							if (IsSeat(One.Tile) && IsSeat(Other.Tile))
							{
								++OnSquare;
								continue;
							}
							TestTrue(FString::Printf(TEXT("Seed %d, day %d, hour %.1f, pair %d at %s and %s: outside and near"), Seed, Day, Outing.From, Outing.Slot,
								*One.Tile.ToString(), *Other.Tile.ToString()),
								!One.bIndoors && !Other.bIndoors && FMath::Max(FMath::Abs(Apart.X), FMath::Abs(Apart.Y)) <= 2);
						}
					}
				}
			}
			TestTrue(FString::Printf(TEXT("%d of %d meet at a house"), Visits - OnSquare, Visits), Visits > 0 && OnSquare * 5 < Visits);
		});

		It("give way to the rain", [this]()
		{
			FTileGrid Grid;
			const auto Village = MakeDaysVillage(Grid, 1);
			const auto Spots = VillagePosts::FindSpots(Village, Grid);
			const auto Folk = VillagePeople::Make(1);
			const auto Shop = VillageSchedule::GetShopHours();
			for (int32 Day = 1; Day <= DaysToTry; ++Day)
			{
				const auto Plan = VillageDays::Make(Folk, 1, Day);
				for (auto Hour = 6.f; Hour < 24.f; Hour += 0.5f)
				{
					for (int32 Villager = 0; Villager < VillageSchedule::VillagerCount; ++Villager)
					{
						const auto Post = VillagePosts::GetPlannedPost(Villager, Village, Grid, Plan, Spots, Hour, true, Shop);
						// Only a birthday brings them out, and then to a seat of the day.
						if (VillageSchedule::GetPlace(Villager, Day, Hour, true, Shop) == VillageSchedule::EVillagerLocation::Square)
						{
							TestTrue(TEXT("A birthday"), Birthdays::IsBirthday(Villager, Day) && !Post.bIndoors);
							continue;
						}
						TestTrue(TEXT("As without plans"), Post == VillagePosts::GetPost(Villager, Village, Grid, Day, Hour, true, Shop));
					}
				}
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
