// The jobs of a town: each has its own name, a picture that exists and presents that can be given.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CraftBook.h"
#include "CropBook.h"
#include "CropType.h"
#include "FarmItems.h"
#include "FishType.h"
#include "ItemType.h"
#include "JournalIcons.h"
#include "TileTestUtils.h"
#include "VillageJobs.h"
#include "VillageSchedule.h"

using namespace TileTestUtils;

namespace VillageJobsSpecPrivate
{
	TSet<FName> GetPresents()
	{
		TSet<FName> Ids;
		for (const auto& Item : UCraftBook::Get().Items) if (Item) Ids.Add(Item->GetItemId());
		for (const auto& Crop : UCropBook::Get().Crops) if (Crop) Ids.Add(Crop->GetCropId());
		if (const auto* Egg = FarmItems::GetEgg()) Ids.Add(Egg->GetItemId());
		for (const auto* Fish : FarmItems::GetFish()) if (Fish) Ids.Add(Fish->GetItemId());
		return Ids;
	}
}

BEGIN_DEFINE_SPEC(FVillageJobsSpec, "ChillFarmGame.Farming.VillageJobs", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FVillageJobsSpec)

void FVillageJobsSpec::Define()
{
	using namespace VillageJobsSpecPrivate;

	It("have names of their own, a picture and a place of their own at work", [this]()
	{
		TSet<FString> Names;
		TSet<FString> Places;
		for (int32 Villager = 0; Villager < VillageSchedule::TownsfolkCount; ++Villager)
		{
			const auto& Job = VillageJobs::Get(Villager);
			const auto Name = Job.Name.ToString();
			Names.Add(Name);
			TestTrue(Name + TEXT(" has a picture"), JournalIcons::GetAll().Contains(Job.Picture));
			TestTrue(Name + TEXT(" has room at work"), Job.Place < VillageJobs::CountWorkers(Villager));
			if (Job.bShop) TestTrue(Name + TEXT(" has a shop"), Job.Workplace.IsSet() && Job.Place == 0);
			if (!Job.Workplace.IsSet()) continue;

			auto bTaken = false;
			Places.Add(FString::Printf(TEXT("%d %d %d"), static_cast<int32>(Job.Workplace.GetValue()), Job.Building, Job.Place), &bTaken);
			TestFalse(Name + TEXT(" stands where nobody else does"), bTaken);
		}
		TestEq(*this, TEXT("Names"), Names.Num(), VillageSchedule::TownsfolkCount);
		TestTrue(TEXT("The innkeeper"), VillageJobs::Get(VillageJobs::Innkeeper).Workplace == EVillageBuildingKind::Inn);
	});

	It("like presents that exist, each in one way", [this]()
	{
		const auto Presents = GetPresents();
		for (int32 Villager = 0; Villager < VillageSchedule::TownsfolkCount; ++Villager)
		{
			const auto& Job = VillageJobs::Get(Villager);
			TSet<FName> Seen;
			for (const auto* Taste : { &Job.Loved, &Job.Liked, &Job.Disliked })
			{
				TestFalse(Job.Name.ToString() + TEXT(" cares"), Taste->IsEmpty());
				for (const auto& Id : *Taste)
				{
					const auto What = Job.Name.ToString() + TEXT(", ") + Id.ToString();
					TestTrue(What + TEXT(" exists"), Presents.Contains(Id));
					TestFalse(What + TEXT(" once"), Seen.Contains(Id));
					Seen.Add(Id);
				}
			}
		}
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
