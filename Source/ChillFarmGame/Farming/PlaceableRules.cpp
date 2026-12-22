#include "PlaceableRules.h"

#include "Beehive.h"
#include "CompostBin.h"
#include "CrabPot.h"
#include "CropType.h"
#include "FruitTree.h"
#include "PlaceableType.h"
#include "PreserveJar.h"
#include "RainBarrel.h"
#include "ResourceRules.h"
#include "SapTap.h"


namespace PlaceableRules
{
	bool CanPlaceOn(const FTileData& InTile, bool bInHasCrop, bool bInFarmerStandsThere)
	{
		if (bInHasCrop || bInFarmerStandsThere || InTile.HasFlag(ETileFlags::Occupied)) return false;
		return ResourceRules::CanStandOn(InTile) || (InTile.Type == ETileType::Farmland && !InTile.IsSlope());
	}

	void PassNight(FPlacedThing& InOutThing, const FPlaceableNight& InNight)
	{
		if (!InOutThing.Type) return;
		switch (InOutThing.Type->Kind)
		{
			case EPlaceableKind::RainBarrel:
				InOutThing.Amount = RainBarrel::Collect(InOutThing.Amount, InNight.Weather);
				break;
			case EPlaceableKind::Beehive:
			{
				const auto bWet = InNight.Weather == EWeatherType::Rain || InNight.Weather == EWeatherType::Storm;
				InOutThing.Amount = Beehive::AfterNight(InOutThing.Amount, InNight.Flowers, InNight.Season, bWet);
				break;
			}
			case EPlaceableKind::PreserveJar:
			{
				FPreserveJar Jar;
				Jar.bFull = InOutThing.Crop != nullptr;
				Jar.NightsLeft = InOutThing.NightsLeft;
				PreserveJar::PassNight(Jar);
				InOutThing.NightsLeft = Jar.NightsLeft;
				break;
			}
			case EPlaceableKind::CompostBin:
			{
				FCompostBin Bin = { InOutThing.Waiting, InOutThing.Amount, InOutThing.NightsWorked };
				CompostBin::Night(Bin);
				InOutThing.Waiting = Bin.Waiting;
				InOutThing.Amount = Bin.Ready;
				InOutThing.NightsWorked = Bin.Days;
				break;
			}
			case EPlaceableKind::SapTap:
				if (InNight.Trees < 1 || ++InOutThing.NightsWorked < SapTap::DaysPerLitre) break;
				InOutThing.Amount = FMath::Min(InOutThing.Amount + SapTap::Litres(InOutThing.NightsWorked, InNight.Trees), SapTap::TankCapacity);
				InOutThing.NightsWorked = 0;
				break;
			case EPlaceableKind::CrabPot:
				// A full pot keeps its bait.
				if (InOutThing.Amount >= CrabPot::PotCapacity) break;
				InOutThing.Amount += CrabPot::Crabs(1, InOutThing.Waiting);
				InOutThing.Waiting = CrabPot::BaitLeft(1, InOutThing.Waiting);
				break;
			case EPlaceableKind::FruitTree:
			{
				FFruitTreeState Tree = { InOutThing.NightsWorked, InOutThing.Amount, InOutThing.Waiting };
				FruitTree::NextDay(Tree, InOutThing.Type->FruitSeasons.Contains(InNight.Season));
				InOutThing.NightsWorked = Tree.Age;
				InOutThing.Amount = Tree.Fruit;
				InOutThing.Waiting = Tree.DaysSinceFruit;
				break;
			}
			case EPlaceableKind::Campfire:
				// Even a full fire lit at the latest bedtime has burnt down by dawn.
				InOutThing.Amount = 0;
				break;
			default:
				break;
		}
	}

	bool IsFlowerOf(const FIntPoint& InCrop, const FIntPoint& InHive)
	{
		const auto Offset = InCrop - InHive;
		return Offset.X * Offset.X + Offset.Y * Offset.Y <= FlowerRadius * FlowerRadius;
	}

	bool IsJarReady(const FPlacedThing& InThing)
	{
		return InThing.Type && InThing.Type->Kind == EPlaceableKind::PreserveJar && InThing.Crop && InThing.NightsLeft <= 0;
	}

	bool IsFireLit(const FPlacedThing& InThing)
	{
		return InThing.Type && InThing.Type->Kind == EPlaceableKind::Campfire && InThing.Amount > 0;
	}

	uint8 GetTreeStage(const FPlacedThing& InThing)
	{
		if (!InThing.Type || InThing.Type->Kind != EPlaceableKind::FruitTree) return 0;
		if (InThing.Amount > 0) return 3;
		if (InThing.NightsWorked >= FruitTree::MatureAge) return 2;
		return InThing.NightsWorked >= FruitTree::MatureAge / 2 ? 1 : 0;
	}
}
