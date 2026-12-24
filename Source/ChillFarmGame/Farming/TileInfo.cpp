#include "TileInfo.h"

#include "CropGrowth.h"
#include "CropGrowthPoints.h"
#include "CraftBook.h"
#include "CropType.h"
#include "GemRocks.h"
#include "ItemType.h"
#include "ResourceType.h"
#include "WildRules.h"

#define LOCTEXT_NAMESPACE "TileInfo"


namespace TileInfo
{
	FText GetTypeName(ETileType InType)
	{
		switch (InType)
		{
			case ETileType::Grass:    return LOCTEXT("Grass", "Grass");
			case ETileType::Dirt:     return LOCTEXT("Dirt", "Dirt");
			case ETileType::Sand:     return LOCTEXT("Sand", "Sand");
			case ETileType::Rock:     return LOCTEXT("Rock", "Rock");
			case ETileType::Water:    return LOCTEXT("Water", "Water");
			case ETileType::Farmland: return LOCTEXT("Farmland", "Farmland");
			case ETileType::Road:     return LOCTEXT("Road", "Road");
			default:                  return LOCTEXT("Unknown", "Unknown ground");
		}
	}

	FTileDescription Describe(const FTileData& InTile, const FPlantedCrop* InCrop, const FTileResource* InResource,
		float InGrowthSpeed)
	{
		FTileDescription Description;
		Description.Title = InTile.IsSlope()
			? FText::Format(LOCTEXT("Slope", "{0} slope"), GetTypeName(InTile.Type))
			: GetTypeName(InTile.Type);

		if (InCrop && InCrop->Type)
		{
			const auto& Type = *InCrop->Type;
			if (CropGrowth::IsRipe(InCrop->State, Type))
			{
				switch (CropGrowth::GetRipeness(InCrop->State, Type))
				{
					case ECropRipeness::Ripe:     Description.Lines.Add(FText::Format(LOCTEXT("CropRipe", "{0}: ripe, ready to harvest"), Type.DisplayName)); break;
					case ECropRipeness::Overripe: Description.Lines.Add(FText::Format(LOCTEXT("CropOverripe", "{0}: overripe, harvest it soon"), Type.DisplayName)); break;
					default:                      Description.Lines.Add(FText::Format(LOCTEXT("CropRotten", "{0}: rotten, good for compost"), Type.DisplayName)); break;
				}
			}
			else
			{
				Description.Lines.Add(FText::Format(LOCTEXT("CropGrowing", "{0}: stage {1} of {2}, ripe in {3} watered {3}|plural(one=day,other=days)"),
					Type.DisplayName, FText::AsNumber(InCrop->State.Stage + 1), FText::AsNumber(Type.NumStages()),
					FText::AsNumber(CropGrowth::DaysUntilRipe(InCrop->State, Type, InGrowthSpeed))));
				const int32 Speed = FMath::RoundToInt32(InGrowthSpeed * 100.f);
				if (Speed != 100) Description.Lines.Add(FText::Format(LOCTEXT("CropSpeed", "Grows at {0}% speed"), FText::AsNumber(Speed)));
			}
			if (InCrop->State.GiantPart != 0) Description.Lines.Add(LOCTEXT("CropGiant", "Part of a giant crop: harvest it all at once"));
			if (InCrop->State.bPests) Description.Lines.Add(LOCTEXT("CropPests", "Pests: pick them off by hand"));
			if (InCrop->State.Health < CropGrowthPoints::FullHealth)
			{
				Description.Lines.Add(FText::Format(LOCTEXT("CropHealth", "Health {0}%"), FText::AsNumber(InCrop->State.Health)));
			}
		}

		if (InTile.Type == ETileType::Farmland)
		{
			constexpr uint8 MaxWateredLevel = 80;
			if (InTile.Water > MaxWateredLevel)
			{
				Description.Lines.Add(LOCTEXT("Waterlogged", "Waterlogged"));
			}
			else
			{
				Description.Lines.Add(InTile.IsWet()
					? LOCTEXT("Watered", "Watered today")
					: LOCTEXT("Dry", "Dry: needs water today"));
			}
		}

		// Soil only matters where something can grow.
		if (InTile.Type == ETileType::Grass || InTile.Type == ETileType::Dirt || InTile.Type == ETileType::Farmland)
		{
			Description.Lines.Add(FText::Format(LOCTEXT("Soil", "Fertility {0}%, moisture {1}%"),
				FText::AsNumber(InTile.Fertility), FText::AsNumber(InTile.Moisture)));
		}

		if (InResource && InResource->Type)
		{
			const auto& Type = *InResource->Type;
			const auto Name = Type.DisplayName.IsEmpty() ? FText::FromName(Type.GetResourceId()) : Type.DisplayName;
			if (InResource->Growth < 1.f)
			{
				Description.Lines.Add(WildRules::IsSapling(InResource->Growth)
					? FText::Format(LOCTEXT("Sapling", "{0} sapling: cut it now and it will not grow back"), Name)
					: FText::Format(LOCTEXT("YoungTree", "Young {0}, still growing"), Name));
			}
			else Description.Lines.Add(Type.bBlocksMovement
				? FText::Format(LOCTEXT("ResourceBlocks", "{0} stands here"), Name)
				: FText::Format(LOCTEXT("ResourceGrows", "{0} grows here"), Name));

			const auto Gem = GemRocks::Find(InResource);
			const auto* GemItem = Gem.IsSet() ? UCraftBook::Get().FindItem(GemRocks::GetItemId(Gem->Clarity)) : nullptr;
			if (GemItem) Description.Lines.Add(FText::Format(LOCTEXT("HoldsGem", "{0} in it: {1} {1}|plural(one=carat,other=carats)"), GemItem->DisplayName, Gem->Carats));
		}
		else if (InTile.HasFlag(ETileFlags::Occupied))
		{
			Description.Lines.Add(LOCTEXT("Occupied", "Something stands here"));
		}
		return Description;
	}
}

#undef LOCTEXT_NAMESPACE
