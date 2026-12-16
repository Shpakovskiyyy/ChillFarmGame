#include "FarmActions.h"

#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "FarmerComponent.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarmActions, Log, All);


namespace FarmActions
{
	TileFarming::FFarmActionInput MakeInput(const UFarmerComponent& InFarmer, const FIntPoint& InTile, const FFarmToolSlot& InSlot)
	{
		const auto* World = InFarmer.GetWorld();
		const auto* Crops = World ? World->GetSubsystem<UCropSubsystem>() : nullptr;

		TileFarming::FFarmActionInput Input;
		Input.bHasCrop = Crops && Crops->HasCrop(InTile);
		Input.bCropRipe = Crops && Crops->CanHarvest(InTile);
		Input.bHasSeed = Crops && InSlot.Tool == EFarmTool::Seeds && CropGrowth::IsPlantable(InSlot.Seed)
			&& InFarmer.GetInventory().Has(EItemKind::Seed, InSlot.Seed);
		return Input;
	}

	FFarmActionResult Execute(UFarmerComponent& InFarmer, TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot)
	{
		FFarmActionResult Result;

		auto* World = InFarmer.GetWorld();
		auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		auto* Crops = World ? World->GetSubsystem<UCropSubsystem>() : nullptr;
		if (!TileWorld || !Crops || !TileWorld->HasTiles()) return Result;

		const auto* Tile = TileWorld->GetGrid().FindTile(InTile);
		if (!Tile || !TileFarming::IsActionAllowed(InAction, *Tile, MakeInput(InFarmer, InTile, InSlot))) return Result;

		switch (InAction)
		{
			case TileFarming::EFarmAction::Harvest:
			{
				// The crop may be gone after the harvest; its type is an asset and stays.
				const auto* Crop = Crops->FindCrop(InTile);
				const auto* Type = Crop ? Crop->Type.Get() : nullptr;
				const int32 Yield = Type ? Crops->Harvest(InTile) : 0;
				if (Yield <= 0) return Result;

				InFarmer.AddItem(EItemKind::Produce, Type, Yield);
				Result.Crop = Type;
				Result.Yield = Yield;
				UE_LOG(LogFarmActions, Log, TEXT("Harvested %d x %s at (%d, %d)"), Yield, *Type->DisplayName.ToString(), InTile.X, InTile.Y);
				break;
			}
			case TileFarming::EFarmAction::Plant:
			{
				if (!InSlot.Seed || !Crops->Plant(InTile, *InSlot.Seed)) return Result;
				InFarmer.RemoveItem(EItemKind::Seed, InSlot.Seed, 1);
				break;
			}
			default:
			{
				FTileMutation Mutation;
				FTileChangeContext Context;
				Context.Source = ETileMutationSource::Gameplay;
				Context.Instigator = InFarmer.GetOwner();
				if (!TileFarming::MakeActionMutation(InAction, Mutation, Context.Step)) return Result;
				if (TileWorld->MutateTile(InTile, Mutation, Context) == ETileField::None) return Result;
				break;
			}
		}

		Result.bDone = true;
		return Result;
	}
}
