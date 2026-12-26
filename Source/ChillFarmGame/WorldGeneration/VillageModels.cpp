#include "VillageModels.h"

#include "FarmModels.h"
#include "VillageBoxes.h"


namespace VillageModelsPrivate
{
	struct FModel
	{
		const TCHAR* Name;
		// Its wider side, in world units.
		double Width;
		TOptional<FVector> Chimney;
		// Of the footprint. The smallest things reach over the edge of their tile.
		FVector Fill = FVector::OneVector;
	};

	const FModel Farmhouse = { TEXT("Farmhouse"), 437.5, FVector(95.0, -108.0, 450.0) };
	const FModel Lodge = { TEXT("LodgeStilt"), 470.3, {} };

	const FModel& GetModel(const FVillageBuilding& InBuilding)
	{
		// Villagers stand on the tiles around the well, so it is narrow for its height.
		static const FModel Well = { TEXT("VillageWell"), 210.7, {}, FVector(1.45, 1.45, 1.8) };
		static const FModel Noticeboard = { TEXT("Noticeboard"), 186.3, {}, FVector(1.58) };
		static const FModel Store = { TEXT("GeneralStore"), 485.5, {} };
		static const FModel Smithy = { TEXT("Smithy"), 257.9, {} };
		static const FModel Stall = { TEXT("SeedStall"), 234.3, {} };
		static const FModel Barn = { TEXT("Barn"), 422.7, {} };
		static const FModel WideWell = { TEXT("VillageWell"), 210.7, {} };
		static const FModel Henhouse = { TEXT("Henhouse"), 200.0, {} };
		static const FModel Missing = { TEXT(""), 100.0, {} };
		switch (InBuilding.Kind)
		{
			case EVillageBuildingKind::Well:         return InBuilding.Size.X > 1 ? WideWell : Well;
			case EVillageBuildingKind::Noticeboard:  return Noticeboard;
			case EVillageBuildingKind::GeneralStore: return Store;
			case EVillageBuildingKind::Smithy:       return Smithy;
			case EVillageBuildingKind::SeedStall:    return Stall;
			case EVillageBuildingKind::MarketStall:  return Stall;
			case EVillageBuildingKind::FeedStore:
			case EVillageBuildingKind::Barn:         return Barn;
			case EVillageBuildingKind::Henhouse:     return Henhouse;
			case EVillageBuildingKind::House:        break;
			default:                                 return Missing;
		}
		// One house in three is a lodge.
		constexpr uint32 HousesPerLodge = 3;
		return GetTypeHash(InBuilding.NW) % HousesPerLodge == 0 ? Lodge : Farmhouse;
	}
}

namespace VillageModels
{
	FLook GetLook(const FVillageBuilding& InBuilding, float InTileSize)
	{
		const auto& Model = VillageModelsPrivate::GetModel(InBuilding);
		FLook Look;
		Look.Name = Model.Name;
		Look.Chimney = Model.Chimney;
		Look.Scale = Model.Fill * (FMath::Min(InBuilding.Size.X, InBuilding.Size.Y) * InTileSize / Model.Width);
		return Look;
	}

	FTransform GetTransform(const FVillageBuilding& InBuilding, const FTileGridLayout& InLayout, uint8 InGroundLevel)
	{
		constexpr double ModelYaw = -90.0;
		const auto Middle = (InLayout.TileCenter(InBuilding.NW, InGroundLevel) + InLayout.TileCenter(InBuilding.GetMax(), InGroundLevel)) * 0.5;
		return FTransform(FRotator(0.0, VillageBoxes::YawOf(InBuilding.Facing) + ModelYaw, 0.0), Middle, GetLook(InBuilding, InLayout.TileSize).Scale);
	}

	TOptional<FVector> FindSmoke(const FVillageBuilding& InBuilding, const FTileGridLayout& InLayout, uint8 InGroundLevel)
	{
		const auto Look = GetLook(InBuilding, InLayout.TileSize);
		if (FarmModels::FindPath(Look.Name))
		{
			if (!Look.Chimney) return {};
			return GetTransform(InBuilding, InLayout, InGroundLevel).TransformPosition(*Look.Chimney);
		}
		const auto Boxes = VillageBoxes::Place(InBuilding, InLayout, InGroundLevel);
		if (!Boxes.Chimney) return {};
		return Boxes.Chimney->Centre + FVector(0.0, 0.0, Boxes.Chimney->HalfSize.Z);
	}
}
