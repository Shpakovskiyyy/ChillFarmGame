// Console commands to check upgrades, gems and clay in a running game, also without a window:
//
//   CFG.Upgrade.Give Money Wood   gold and wood for the farmer
//   CFG.Upgrade.All               one more level of the pickaxe, axe, backpack and henhouse, paid for
//   CFG.Upgrade.MineGem           breaks the nearest rock with a gem in it, from where the farmer stands
//   CFG.Upgrade.PickClay          picks all of today's clay
//   CFG.Upgrade.Report            levels, capacity, hens, the map's gem rocks, clay, and the goods carried

#include "AnimalSubsystem.h"
#include "ChillFarmGamePlayerController.h"
#include "CraftBook.h"
#include "FarmActions.h"
#include "FarmerComponent.h"
#include "FarmStation.h"
#include "GemRocks.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "ResourceSubsystem.h"
#include "TileWorldSubsystem.h"
#include "WildSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGUpgradeDebug, Log, All);


namespace UpgradeDebugPrivate
{
	// The farmer component sits on the controller, which does not move: positions come from the pawn.
	const APawn* FindUpgradePawn(const UWorld* InWorld)
	{
		const auto* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
		return Controller ? Controller->GetPawn() : nullptr;
	}

	UFarmerComponent* FindUpgradeFarmer(const UWorld* InWorld)
	{
		const auto* Controller = InWorld ? Cast<AChillFarmGamePlayerController>(InWorld->GetFirstPlayerController()) : nullptr;
		return Controller ? Controller->GetFarmer() : nullptr;
	}

	void Give(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Farmer = FindUpgradeFarmer(InWorld);
		if (!Farmer || InArgs.Num() != 2) return;
		Farmer->AddMoney(FCString::Atoi(*InArgs[0]));
		Farmer->AddItem(FItemKey::OfGoods(UCraftBook::Get().FindItem(UCraftBook::WoodId)), FCString::Atoi(*InArgs[1]));
	}

	void UpgradeAll(UWorld* InWorld)
	{
		auto* Farmer = FindUpgradeFarmer(InWorld);
		if (!Farmer) return;
		FStationContext Context;
		Context.Farmer = Farmer;
		Context.Animals = InWorld->GetSubsystem<UAnimalSubsystem>();

		const auto DoAll = [&Context](EFarmStationKind InKind, TFunctionRef<bool(const FStationOption&)> InWanted)
		{
			for (const auto& Option : FarmStations::GetOptions(InKind, {}, Context))
			{
				if (!InWanted(Option)) continue;
				const auto bDone = FarmStations::Do(Option, Context);
				UE_LOG(LogCFGUpgradeDebug, Log, TEXT("%s (%s): %s"), *Option.Label.ToString(), *Option.Detail.ToString(), bDone ? TEXT("done") : TEXT("not done"));
			}
		};
		DoAll(EFarmStationKind::Workbench, [](const FStationOption& InOption)
		{
			const auto bNewTool = InOption.Tool == EFarmTool::Pickaxe || InOption.Tool == EFarmTool::Axe;
			return InOption.Verb == EStationVerb::UpgradeBackpack || (InOption.Verb == EStationVerb::Upgrade && bNewTool);
		});
		DoAll(EFarmStationKind::Henhouse, [](const FStationOption& InOption)
		{
			return InOption.Verb == EStationVerb::BuildHenhouse || InOption.Verb == EStationVerb::UpgradeHenhouse;
		});
	}

	void MineGem(UWorld* InWorld)
	{
		auto* Farmer = FindUpgradeFarmer(InWorld);
		const auto* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		FIntPoint Standing;
		if (!Farmer || !Resources || !Tiles || !FindUpgradePawn(InWorld) || !Tiles->FindTileAt(FindUpgradePawn(InWorld)->GetActorLocation(), &Standing)) return;

		TOptional<FIntPoint> Nearest;
		for (const auto& Pair : Resources->GetResources())
		{
			if (!GemRocks::Find(&Pair.Value).IsSet()) continue;
			if (!Nearest.IsSet() || (Pair.Key - Standing).SizeSquared() < (Nearest.GetValue() - Standing).SizeSquared()) Nearest = Pair.Key;
		}
		if (!Nearest.IsSet())
		{
			UE_LOG(LogCFGUpgradeDebug, Warning, TEXT("No rock on this map holds a gem"));
			return;
		}

		const auto Tile = Nearest.GetValue();
		constexpr int32 MostHits = 20;
		for (int32 Hit = 1; Hit <= MostHits; ++Hit)
		{
			const auto Result = FarmActions::Execute(*Farmer, TileFarming::EFarmAction::Mine, Tile, FFarmToolSlot::MakeTool(EFarmTool::Pickaxe), FIntPoint(1, 0));
			if (!Result.Item) continue;
			UE_LOG(LogCFGUpgradeDebug, Log, TEXT("The rock at %s gave %s x%d after %d hits"), *Tile.ToString(), *Result.Item->GetName(), Result.Yield, Hit);
			return;
		}
		UE_LOG(LogCFGUpgradeDebug, Warning, TEXT("The rock at %s did not break"), *Tile.ToString());
	}

	void PickClay(UWorld* InWorld)
	{
		auto* Farmer = FindUpgradeFarmer(InWorld);
		const auto* Wild = InWorld ? InWorld->GetSubsystem<UWildSubsystem>() : nullptr;
		if (!Farmer || !Wild) return;
		TArray<FIntPoint> Spots;
		for (const auto& Pair : Wild->GetForage()) if (Pair.Value == EForageKind::Clay) Spots.Add(Pair.Key);
		for (const auto& Tile : Spots)
		{
			const auto Result = FarmActions::Execute(*Farmer, TileFarming::EFarmAction::Pick, Tile, FFarmToolSlot::MakeTool(EFarmTool::Hand), FIntPoint(1, 0));
			UE_LOG(LogCFGUpgradeDebug, Log, TEXT("Clay at %s: %d"), *Tile.ToString(), Result.Yield);
		}
	}

	void Report(UWorld* InWorld)
	{
		const auto* Farmer = FindUpgradeFarmer(InWorld);
		const auto* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
		const auto* Wild = InWorld ? InWorld->GetSubsystem<UWildSubsystem>() : nullptr;
		const auto* Animals = InWorld ? InWorld->GetSubsystem<UAnimalSubsystem>() : nullptr;
		if (!Farmer || !Resources || !Wild || !Animals) return;

		UE_LOG(LogCFGUpgradeDebug, Log, TEXT("Pickaxe %d, axe %d, backpack %d (carries %.0f), henhouse %d (%d places)"), Farmer->GetToolLevel(EFarmTool::Pickaxe),
			Farmer->GetToolLevel(EFarmTool::Axe), Farmer->GetBackpackLevel(), Farmer->GetCarryCapacity(), Animals->GetYard().Tier, Animals->GetYard().GetPlaces());
		int32 Gems = 0;
		for (const auto& Pair : Resources->GetResources()) if (GemRocks::Find(&Pair.Value).IsSet()) ++Gems;
		int32 Clay = 0;
		for (const auto& Pair : Wild->GetForage()) if (Pair.Value == EForageKind::Clay) ++Clay;
		const auto* Tiles = InWorld->GetSubsystem<UTileWorldSubsystem>();
		FIntPoint Standing;
		if (Tiles && FindUpgradePawn(InWorld) && Tiles->FindTileAt(FindUpgradePawn(InWorld)->GetActorLocation(), &Standing))
		{
			int32 Banks = 0;
			constexpr int32 Reach = WildRules::ForageMaxDistance;
			for (int32 Y = -Reach; Y <= Reach; ++Y)
			{
				for (int32 X = -Reach; X <= Reach; ++X)
				{
					const auto* Tile = Tiles->GetGrid().FindTile(Standing + FIntPoint(X, Y));
					if (Tile && !Tile->IsWater() && Tiles->GetGrid().HasNeighborOfType(Standing + FIntPoint(X, Y), ETileType::Water)) ++Banks;
				}
			}
			UE_LOG(LogCFGUpgradeDebug, Log, TEXT("Standing on %s, %d tiles beside water near enough for clay"), *Standing.ToString(), Banks);
		}
		UE_LOG(LogCFGUpgradeDebug, Log, TEXT("%d rocks with a gem, %d spots of clay, %dg"), Gems, Clay, Farmer->GetMoney());
		for (const auto& Stack : Farmer->GetInventory().GetStacks())
		{
			UE_LOG(LogCFGUpgradeDebug, Log, TEXT("  Carried: %s x%d"), *ItemRules::GetName(Stack.GetKey()).ToString(), Stack.Count);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GiveCommand(TEXT("CFG.Upgrade.Give"), TEXT("Money Wood: gives the farmer both."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Give));
	FAutoConsoleCommandWithWorld AllCommand(TEXT("CFG.Upgrade.All"), TEXT("Buys the next pickaxe, axe, backpack and henhouse."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&UpgradeAll));
	FAutoConsoleCommandWithWorld MineCommand(TEXT("CFG.Upgrade.MineGem"), TEXT("Breaks the nearest rock with a gem."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&MineGem));
	FAutoConsoleCommandWithWorld ClayCommand(TEXT("CFG.Upgrade.PickClay"), TEXT("Picks all of today's clay."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&PickClay));
	FAutoConsoleCommandWithWorld ReportCommand(TEXT("CFG.Upgrade.Report"), TEXT("Logs upgrade levels, gem rocks, clay and the goods carried."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&Report));
}

#endif // !UE_BUILD_SHIPPING
