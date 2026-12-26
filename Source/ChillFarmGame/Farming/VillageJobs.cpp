#include "VillageJobs.h"

#include "CraftBook.h"
#include "VillageSchedule.h"

#define LOCTEXT_NAMESPACE "VillageLife"


namespace VillageJobsPrivate
{
	constexpr int32 Gardener = 5;

	TArray<FVillagerJob> MakeJobs()
	{
		using EKind = EVillageBuildingKind;
		using Book = UCraftBook;
		return {
			{ .Name = LOCTEXT("Keeper", "Storekeeper"), .Workplace = EKind::GeneralStore, .bShop = true, .Picture = TEXT("Preserves"), .Color = FLinearColor(0.2f, 0.36f, 0.5f),
				.Loved = { Book::HoneyId, TEXT("Apple") }, .Liked = { TEXT("Pear"), TEXT("Carrot"), TEXT("Pumpkin"), Book::BerriesId }, .Disliked = { Book::StoneId, Book::CrabId } },
			// Not a shop to others: customers would stand between the farmer and the stall.
			{ .Name = LOCTEXT("SeedSeller", "Seed seller"), .Workplace = EKind::SeedStall, .Picture = TEXT("Seeds"), .Color = FLinearColor(0.75f, 0.6f, 0.2f),
				.Loved = { Book::HerbsId, TEXT("Pear") }, .Liked = { Book::MushroomId, TEXT("Tomato"), TEXT("Pea"), Book::HoneyId }, .Disliked = { Book::WoodId, Book::StoneId } },
			{ .Name = LOCTEXT("Blacksmith", "Blacksmith"), .Workplace = EKind::Smithy, .bShop = true, .Picture = TEXT("Pickaxe"), .Color = FLinearColor(0.12f, 0.12f, 0.14f),
				.Loved = { Book::MushroomId, Book::CrabId }, .Liked = { TEXT("Potato"), TEXT("Leek"), TEXT("Corn"), Book::StoneId }, .Disliked = { Book::HerbsId } },
			{ .Name = LOCTEXT("FeedSeller", "Feed seller"), .Workplace = EKind::FeedStore, .bShop = true, .Picture = TEXT("Wheat"), .Color = FLinearColor(0.55f, 0.3f, 0.1f),
				.Loved = { Book::BreadId, TEXT("Corn") }, .Liked = { TEXT("Wheat"), TEXT("Kale"), Book::FlourId, Book::AppleId }, .Disliked = { Book::MushroomId, Book::CrabId } },
			// Berries and cabbage make good dyes.
			{ .Name = LOCTEXT("Weaver", "Weaver"), .Workplace = EKind::Weaver, .Picture = TEXT("Wool"), .Color = FLinearColor(0.5f, 0.15f, 0.3f),
				.Loved = { Book::BerriesId, TEXT("Cabbage") }, .Liked = { TEXT("Tomato"), TEXT("Bean"), Book::HerbsId, Book::HoneyId }, .Disliked = { Book::ClayId, Book::StoneId } },
			{ .Name = LOCTEXT("Gardener", "Gardener"), .Picture = TEXT("WateringCan"), .Color = FLinearColor(0.15f, 0.4f, 0.15f),
				.Loved = { Book::CompostId, TEXT("Pumpkin") }, .Liked = { TEXT("Carrot"), TEXT("Pea"), Book::ClayId, Book::HerbsId }, .Disliked = { Book::SapId, Book::CrabId } },

			// From here on only in a town.
			{ .Name = LOCTEXT("Innkeeper", "Innkeeper"), .Workplace = EKind::Inn, .bShop = true, .bEvenings = true, .Picture = TEXT("CiderCask"), .Color = FLinearColor(0.45f, 0.1f, 0.08f),
				.Loved = { TEXT("Cider"), TEXT("SmokedTrout") }, .Liked = { Book::BreadId, Book::ButterId, TEXT("Potato"), Book::WoodId }, .Disliked = { Book::CompostId, Book::SapId } },
			{ .Name = LOCTEXT("Baker", "Baker"), .Workplace = EKind::Bakery, .bShop = true, .Picture = TEXT("Bread"), .Color = FLinearColor(0.8f, 0.68f, 0.48f),
				.Loved = { Book::ButterId, Book::BerriesId }, .Liked = { Book::FlourId, Book::MilkId, Book::HoneyId, TEXT("Pumpkin") }, .Disliked = { Book::BreadId, Book::StoneId } },
			{ .Name = LOCTEXT("Carpenter", "Carpenter"), .Workplace = EKind::Carpenter, .bShop = true, .Picture = TEXT("Axe"), .Color = FLinearColor(0.42f, 0.24f, 0.1f),
				.Loved = { Book::WoodId, TEXT("CheeseGrade2") }, .Liked = { Book::SapId, TEXT("Potato"), TEXT("Bean"), Book::BreadId }, .Disliked = { Book::ClayId } },
			{ .Name = LOCTEXT("Mayor", "Mayor"), .Workplace = EKind::TownHall, .Picture = TEXT("Notebook"), .Color = FLinearColor(0.28f, 0.1f, 0.4f),
				.Loved = { TEXT("Topaz"), TEXT("CheeseGrade3") }, .Liked = { Book::HoneyId, TEXT("Cider"), TEXT("Pear"), Book::ClothId }, .Disliked = { Book::CompostId, TEXT("Chub") } },
			{ .Name = LOCTEXT("Healer", "Healer"), .Workplace = EKind::Clinic, .bShop = true, .Picture = TEXT("DriedHerbs"), .Color = FLinearColor(0.72f, 0.78f, 0.74f),
				.Loved = { Book::HerbsId, TEXT("DriedHerbs") }, .Liked = { Book::HoneyId, TEXT("Kale"), TEXT("Carrot"), Book::ClothId }, .Disliked = { TEXT("Cider") } },
			{ .Name = LOCTEXT("Ringer", "Bell ringer"), .Workplace = EKind::Chapel, .Picture = TEXT("Moon"), .Color = FLinearColor(0.3f, 0.32f, 0.36f),
				.Loved = { TEXT("Quartz"), TEXT("Apple") }, .Liked = { Book::BreadId, TEXT("Leek"), Book::MilkId, TEXT("DriedMushroom") }, .Disliked = { Book::CrabId } },
			{ .Name = LOCTEXT("FruitSeller", "Fruit seller"), .Workplace = EKind::MarketStall, .bShop = true, .Picture = TEXT("Apple"), .Color = FLinearColor(0.7f, 0.12f, 0.1f),
				.Loved = { Book::BerriesId, TEXT("CheeseGrade1") }, .Liked = { TEXT("Apple"), TEXT("Pear"), TEXT("Tomato"), Book::MilkId }, .Disliked = { TEXT("Leek") } },
			{ .Name = LOCTEXT("Fishmonger", "Fishmonger"), .Workplace = EKind::MarketStall, .Building = 1, .bShop = true, .Picture = TEXT("Trout"), .Color = FLinearColor(0.1f, 0.42f, 0.48f),
				.Loved = { TEXT("Trout"), Book::CrabId }, .Liked = { TEXT("Chub"), Book::ButterId, TEXT("Potato"), TEXT("Leek") }, .Disliked = { Book::HoneyId } },
			{ .Name = LOCTEXT("Potter", "Potter"), .Workplace = EKind::MarketStall, .Building = 2, .bShop = true, .Picture = TEXT("ClayPot"), .Color = FLinearColor(0.62f, 0.27f, 0.13f),
				.Loved = { Book::ClayId, TEXT("Corn") }, .Liked = { Book::WoodId, TEXT("Pumpkin"), Book::AppleId, Book::MushroomId }, .Disliked = { TEXT("ClayPot"), TEXT("Chub") } },
			{ .Name = LOCTEXT("Cowherd", "Cowherd"), .Workplace = EKind::Barn, .Picture = TEXT("Milk"), .Color = FLinearColor(0.3f, 0.36f, 0.16f),
				.Loved = { TEXT("Corn"), TEXT("Pumpkin") }, .Liked = { TEXT("Carrot"), TEXT("Cabbage"), Book::BreadId, TEXT("Cider") }, .Disliked = { Book::MilkId } },
			{ .Name = LOCTEXT("Henkeeper", "Henkeeper"), .Workplace = EKind::Henhouse, .Picture = TEXT("Egg"), .Color = FLinearColor(0.78f, 0.42f, 0.12f),
				.Loved = { TEXT("Wheat"), Book::HoneyId }, .Liked = { TEXT("Corn"), TEXT("Pea"), Book::FlourId, TEXT("Kale") }, .Disliked = { TEXT("Egg") } },
			{ .Name = LOCTEXT("InnCook", "Inn cook"), .Workplace = EKind::Inn, .Place = 1, .bEvenings = true, .Picture = TEXT("Mushroom"), .Color = FLinearColor(0.68f, 0.64f, 0.56f),
				.Loved = { Book::MushroomId, TEXT("Tomato") }, .Liked = { TEXT("Leek"), TEXT("Trout"), Book::HerbsId, TEXT("Egg") }, .Disliked = { Book::StoneId, Book::SapId } },
			{ .Name = LOCTEXT("Apprentice", "Smith's apprentice"), .Workplace = EKind::Smithy, .Place = 1, .Picture = TEXT("Stone"), .Color = FLinearColor(0.34f, 0.2f, 0.14f),
				.Loved = { TEXT("Bread"), TEXT("Amethyst") }, .Liked = { Book::StoneId, TEXT("Apple"), TEXT("SmokedChub"), Book::MilkId }, .Disliked = { TEXT("Cabbage"), TEXT("Kale") } },
			{ .Name = LOCTEXT("Clerk", "Town clerk"), .Workplace = EKind::TownHall, .Place = 1, .Picture = TEXT("Coin"), .Color = FLinearColor(0.14f, 0.18f, 0.34f),
				.Loved = { TEXT("DriedMushroom"), TEXT("Pear") }, .Liked = { Book::HerbsId, TEXT("Bean"), Book::ButterId, Book::ClothId }, .Disliked = { Book::ClayId, Book::CompostId } },
			{ .Name = LOCTEXT("Fiddler", "Fiddler"), .Picture = TEXT("Festival"), .Color = FLinearColor(0.12f, 0.5f, 0.36f),
				.Loved = { TEXT("Cider"), Book::SapId }, .Liked = { Book::HoneyId, Book::WoodId, Book::BerriesId, Book::BreadId }, .Disliked = { Book::StoneId } },
			{ .Name = LOCTEXT("Beekeeper", "Beekeeper"), .Picture = TEXT("Beehive"), .Color = FLinearColor(0.85f, 0.55f, 0.05f),
				.Loved = { TEXT("Pear"), Book::HerbsId }, .Liked = { TEXT("Apple"), TEXT("Pea"), TEXT("Bean"), Book::WoodId }, .Disliked = { Book::HoneyId, TEXT("SmokedTrout") } },
			{ .Name = LOCTEXT("Tailor", "Tailor"), .Picture = TEXT("Cloth"), .Color = FLinearColor(0.55f, 0.3f, 0.55f),
				.Loved = { Book::ClothId, Book::WoolId }, .Liked = { TEXT("Tomato"), Book::ButterId, Book::BerriesId, TEXT("Carrot") }, .Disliked = { Book::ClayId, Book::SapId } },
			{ .Name = LOCTEXT("Storyteller", "Storyteller"), .Picture = TEXT("Campfire"), .Color = FLinearColor(0.2f, 0.28f, 0.42f),
				.Loved = { TEXT("DriedHerbs"), Book::MushroomId }, .Liked = { TEXT("Cider"), Book::AppleId, Book::WoodId, TEXT("Quartz") }, .Disliked = { TEXT("Potato") } },
		};
	}

	const TArray<FVillagerJob>& GetJobs()
	{
		static const auto Jobs = MakeJobs();
		check(Jobs.Num() == VillageSchedule::TownsfolkCount);
		return Jobs;
	}
}


namespace VillageJobs
{
	const FVillagerJob& Get(int32 InVillager)
	{
		const auto& Jobs = VillageJobsPrivate::GetJobs();
		return Jobs[Jobs.IsValidIndex(InVillager) ? InVillager : VillageJobsPrivate::Gardener];
	}

	int32 CountWorkers(int32 InVillager)
	{
		const auto& Own = Get(InVillager);
		if (!Own.Workplace.IsSet()) return 1;

		int32 Count = 0;
		for (const auto& Job : VillageJobsPrivate::GetJobs()) if (Job.Workplace == Own.Workplace && Job.Building == Own.Building) ++Count;
		return Count;
	}
}

#undef LOCTEXT_NAMESPACE
