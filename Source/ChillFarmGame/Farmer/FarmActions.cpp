#include "FarmActions.h"

#include "ChopHits.h"
#include "CraftBook.h"
#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "FarmlandRevert.h"
#include "GemRocks.h"
#include "ItemType.h"
#include "ResourceSubsystem.h"
#include "TileMutation.h"
#include "TileWorldSubsystem.h"
#include "ToolArea.h"
#include "WeatherSubsystem.h"
#include "WeedRules.h"
#include "WildSubsystem.h"

#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarmActions, Log, All);


namespace FarmActionsPrivate
{
	// How the resource on the tile is gathered; nullptr without one, or for one that gives nothing.
	const FGatherRule* FindGatherRule(const UWorld* InWorld, const FIntPoint& InTile)
	{
		const auto* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
		const auto* Resource = Resources ? Resources->FindResource(InTile) : nullptr;
		const auto* Rule = Resource && Resource->Type ? UCraftBook::Get().FindGatherRule(Resource->Type->GetResourceId()) : nullptr;
		return Rule && Rule->Gives.Item ? Rule : nullptr;
	}

	// One hit on a tree or rock. The last one clears the tile and gives the goods.
	bool Gather(UFarmerComponent& InFarmer, UWorld& InWorld, const FIntPoint& InTile, FFarmActionResult& OutResult)
	{
		const auto* Rule = FindGatherRule(&InWorld, InTile);
		if (!Rule) return false;

		// A tree that is still growing back falls sooner and gives less.
		auto* Resources = InWorld.GetSubsystem<UResourceSubsystem>();
		const float Growth = Resources->FindResource(InTile)->Growth;
		const int32 Level = InFarmer.GetToolLevel(Rule->Tool);
		// A rock with a gem gives the gem and no stone. A book without gems has plain rocks.
		const auto Gem = GemRocks::Find(Resources->FindResource(InTile));
		const auto* GemItem = Gem.IsSet() ? UCraftBook::Get().FindItem(GemRocks::GetItemId(Gem->Clarity)) : nullptr;
		const int32 Needed = GemItem ? GemRocks::GetHits(*Gem, Level) : WildRules::ScaleBySize(ChopHits::Get(Rule->Toughness, Level), Growth);
		OutResult.HitsLeft = FMath::Max(0, Needed - InFarmer.AddGatherHit(InTile));
		if (OutResult.HitsLeft > 0) return true;

		InFarmer.ResetGatherHits();
		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TEXT("Gather");
		Context.Instigator = InFarmer.GetOwner();
		if (!Resources->RemoveResource(InTile, Context)) return false;
		if (auto* Wild = InWorld.GetSubsystem<UWildSubsystem>(); Wild && Rule->Tool == EFarmTool::Axe) Wild->NoteFelled(InTile, Growth);

		const UItemType* Given = GemItem ? GemItem : Rule->Gives.Item.Get();
		const int32 Count = GemItem ? Gem->Carats : WildRules::ScaleBySize(Rule->Gives.Count, Growth);
		InFarmer.AddItem(FItemKey::OfGoods(Given), Count);
		OutResult.Item = Given;
		OutResult.Yield = Count;
		return true;
	}

	// What the pulled weeds are good for: now and then a compost.
	void GiveWeeds(UFarmerComponent& InFarmer, const UWorld& InWorld, const FIntPoint& InTile, FFarmActionResult& OutResult)
	{
		const auto* Weather = InWorld.GetSubsystem<UWeatherSubsystem>();
		const auto* DayCycle = InWorld.GetSubsystem<UDayCycleSubsystem>();
		const int32 Seed = Weather && Weather->HasSeed() ? Weather->GetSeed() : 0;
		if (!WeedRules::GivesCompost(Seed, DayCycle ? DayCycle->GetDay() : 1, InTile)) return;

		const auto* Compost = UCraftBook::Get().FindItem(UCraftBook::CompostId);
		if (!Compost) return;
		InFarmer.AddItem(FItemKey::OfGoods(Compost), 1);
		OutResult.Item = Compost;
		OutResult.Yield = 1;
	}
}


namespace FarmActions
{
	TileFarming::FFarmActionInput MakeInput(const UFarmerComponent& InFarmer, const FIntPoint& InTile, const FFarmToolSlot& InSlot)
	{
		const auto* World = InFarmer.GetWorld();
		const auto* Crops = World ? World->GetSubsystem<UCropSubsystem>() : nullptr;

		TileFarming::FFarmActionInput Input;
		Input.bHasCrop = Crops && Crops->HasCrop(InTile);
		Input.bCropRipe = Crops && Crops->CanHarvest(InTile);
		Input.bCropHasPests = Crops && Crops->HasPests(InTile);
		Input.bHasSeed = Crops && InSlot.Tool == EFarmTool::Seeds && CropGrowth::IsPlantable(InSlot.Seed)
			&& InFarmer.GetInventory().Has(EItemKind::Seed, InSlot.Seed);
		const auto* Fields = World ? World->GetSubsystem<UFarmlandRevertSubsystem>() : nullptr;
		Input.bHasWeeds = Fields && Fields->HasWeeds(InTile);
		Input.bCanHasRoom = InFarmer.GetCanWater() < InFarmer.GetCanCapacity();
		const auto* Rule = FarmActionsPrivate::FindGatherRule(World, InTile);
		Input.bHasTree = Rule && Rule->Tool == EFarmTool::Axe;
		Input.bHasRock = Rule && Rule->Tool == EFarmTool::Pickaxe;
		const auto* Wild = World ? World->GetSubsystem<UWildSubsystem>() : nullptr;
		Input.bHasPick = Wild && Wild->FindPick(InTile).IsValid();
		Input.bHasCompost = InFarmer.GetInventory().Has(FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::CompostId)));
		Input.bCropTakesCompost = Crops && Crops->CanFertilize(InTile);
		return Input;
	}

	FIntPoint GetFacing(const FIntPoint& InStanding, const FIntPoint& InTarget, const FVector& InForward)
	{
		const auto Delta = InTarget - InStanding;
		const auto Along = Delta == FIntPoint::ZeroValue ? FVector2D(InForward) : FVector2D(Delta.X, Delta.Y);
		if (FMath::Abs(Along.X) >= FMath::Abs(Along.Y)) return FIntPoint(Along.X < 0.0 ? -1 : 1, 0);
		return FIntPoint(0, Along.Y < 0.0 ? -1 : 1);
	}

	TArray<FIntPoint> GetTiles(const UFarmerComponent& InFarmer, TileFarming::EFarmAction InAction, const FIntPoint& InTarget, const FIntPoint& InFacing)
	{
		TArray<FIntPoint> Tiles = { InTarget };
		const auto bWater = InAction == TileFarming::EFarmAction::Water;
		if (InAction != TileFarming::EFarmAction::Till && !bWater) return Tiles;

		const auto* World = InFarmer.GetWorld();
		const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		const auto* Target = TileWorld ? TileWorld->GetGrid().FindTile(InTarget) : nullptr;
		if (!Target) return Tiles;

		const int32 Level = InFarmer.GetToolLevel(FarmTools::ToolFor(InAction));
		for (const auto& Each : ToolArea::Get(InTarget, InFacing, Level))
		{
			if (bWater && Tiles.Num() >= InFarmer.GetCanWater()) break;
			const auto* Tile = Each == InTarget ? nullptr : TileWorld->GetGrid().FindTile(Each);
			if (!Tile || Tile->Height != Target->Height) continue;
			if (TileFarming::IsActionAllowed(InAction, *Tile, TileFarming::FFarmActionInput())) Tiles.Add(Each);
		}
		return Tiles;
	}

	FFarmActionResult Execute(UFarmerComponent& InFarmer, TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot,
		const FIntPoint& InFacing)
	{
		FFarmActionResult Result;
		Result.Tiles = 1;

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
				const auto Harvest = Crops->GetHarvest(InTile);
				const int32 Yield = Type ? Crops->Harvest(InTile) : 0;
				if (Yield <= 0) return Result;

				Result.Yield = Yield;
				if (Harvest.bRotten)
				{
					Result.Item = UCraftBook::Get().FindItem(UCraftBook::RottenCropId);
					InFarmer.AddItem(FItemKey::OfGoods(Result.Item), Yield);
				}
				else
				{
					Result.Crop = Type;
					Result.Quality = Harvest.Quality;
					InFarmer.AddItem(FItemKey::OfCrop(EItemKind::Produce, Type, Harvest.Quality), Yield);
				}
				UE_LOG(LogFarmActions, Log, TEXT("Harvested %d x %s at (%d, %d)"), Yield, *Type->DisplayName.ToString(), InTile.X, InTile.Y);
				break;
			}
			case TileFarming::EFarmAction::Plant:
			{
				if (!InSlot.Seed || !Crops->Plant(InTile, *InSlot.Seed)) return Result;
				InFarmer.RemoveItem(EItemKind::Seed, InSlot.Seed, 1);
				break;
			}
			case TileFarming::EFarmAction::Fertilize:
			{
				if (!InFarmer.RemoveItem(FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::CompostId)), 1)) return Result;

				FTileChangeContext Context;
				Context.Source = ETileMutationSource::Gameplay;
				Context.Instigator = InFarmer.GetOwner();
				FTileMutation Mutation;
				if (TileFarming::MakeActionMutation(InAction, *Tile, Mutation, Context.Step)) TileWorld->MutateTile(InTile, Mutation, Context);
				Crops->Fertilize(InTile);
				break;
			}
			case TileFarming::EFarmAction::ClearPests:
			{
				if (!Crops->ClearPests(InTile)) return Result;
				break;
			}
			case TileFarming::EFarmAction::ClearWeeds:
			{
				auto* Fields = World->GetSubsystem<UFarmlandRevertSubsystem>();
				if (!Fields || !Fields->ClearWeeds(InTile)) return Result;
				FarmActionsPrivate::GiveWeeds(InFarmer, *World, InTile, Result);
				break;
			}
			case TileFarming::EFarmAction::DigUp:
			{
				if (!Crops->DigUp(InTile)) return Result;
				break;
			}
			case TileFarming::EFarmAction::Refill:
			{
				if (InFarmer.RefillCan() <= 0) return Result;
				break;
			}
			case TileFarming::EFarmAction::Pick:
			{
				auto* Wild = World->GetSubsystem<UWildSubsystem>();
				const auto Picked = Wild ? Wild->Pick(InTile, InFarmer.GetToolLevel(EFarmTool::Hoe)) : FWildPick();
				if (!Picked.IsValid()) return Result;
				InFarmer.AddItem(FItemKey::OfGoods(Picked.Item), Picked.Count);
				Result.Item = Picked.Item;
				Result.Yield = Picked.Count;
				break;
			}
			case TileFarming::EFarmAction::Chop:
			case TileFarming::EFarmAction::Mine:
			{
				if (!FarmActionsPrivate::Gather(InFarmer, *World, InTile, Result)) return Result;
				break;
			}
			default:
			{
				FTileChangeContext Context;
				Context.Source = ETileMutationSource::Gameplay;
				Context.Instigator = InFarmer.GetOwner();

				// Each field starts at its own water level. Apply the edits together so the ground is redrawn once.
				const auto Tiles = GetTiles(InFarmer, InAction, InTile, InFacing);
				TArray<TPair<FIntPoint, FTileMutation>> Edits;
				Edits.Reserve(Tiles.Num());
				for (const auto& Point : Tiles)
				{
					const auto& Data = TileWorld->GetGrid().GetTile(Point);
					FTileMutation Mutation;
					if (!TileFarming::MakeActionMutation(InAction, Data, Mutation, Context.Step)) return Result;
					Edits.Emplace(Point, Mutation);
				}

				Result.Tiles = TileWorld->MutateTiles(Edits, Context);
				if (Result.Tiles <= 0) return Result;
				break;
			}
		}

		Result.bDone = true;
		return Result;
	}
}
