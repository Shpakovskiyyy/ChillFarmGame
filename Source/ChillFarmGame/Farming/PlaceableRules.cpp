#include "PlaceableRules.h"

#include "Beehive.h"
#include "CompostBin.h"
#include "CropType.h"
#include "PlaceableType.h"
#include "PreserveJar.h"
#include "RainBarrel.h"
#include "ResourceRules.h"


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
}
