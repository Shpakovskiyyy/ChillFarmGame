// Console commands to check the workshops in a running game, also without a window:
//
//   CFG.Workshop.Place Id      crafts nothing: puts a placeable (SmokeHouse) into the backpack and stands it on the
//                              nearest tile where it fits
//   CFG.Workshop.Use Verb      Load, Take or Make: does the first such choice at every workshop that has one
//   CFG.Workshop.Report        what is in every workshop, and the goods carried

#include "ChillFarmGamePlayerController.h"
#include "CraftBook.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "ItemRules.h"
#include "PlaceableSubsystem.h"
#include "PlaceableType.h"
#include "PlacedThings.h"
#include "TileWorldSubsystem.h"
#include "Workshops.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGWorkshopDebug, Log, All);


namespace WorkshopDebugPrivate
{
	// The farmer component sits on the controller, which does not move: positions come from the pawn.
	const APawn* FindWorkshopPawn(const UWorld* InWorld)
	{
		const auto* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
		return Controller ? Controller->GetPawn() : nullptr;
	}

	constexpr int32 SearchRadius = 8;

	UFarmerComponent* FindFarmer(const UWorld* InWorld)
	{
		const auto* Controller = InWorld ? Cast<AChillFarmGamePlayerController>(InWorld->GetFirstPlayerController()) : nullptr;
		return Controller ? Controller->GetFarmer() : nullptr;
	}

	void PlaceNearby(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Farmer = FindFarmer(InWorld);
		auto* Placeables = InWorld ? InWorld->GetSubsystem<UPlaceableSubsystem>() : nullptr;
		const auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		const auto* Type = InArgs.Num() == 1 ? Cast<UPlaceableType>(UCraftBook::Get().FindItem(FName(*InArgs[0]))) : nullptr;
		FIntPoint Standing;
		if (!Farmer || !Placeables || !Tiles || !Type || !FindWorkshopPawn(InWorld) || !Tiles->FindTileAt(FindWorkshopPawn(InWorld)->GetActorLocation(), &Standing))
		{
			UE_LOG(LogCFGWorkshopDebug, Warning, TEXT("Not placed: no farmer on a tile, or no such placeable"));
			return;
		}

		Farmer->AddItem(FItemKey::OfGoods(Type), 1);
		for (int32 Ring = 1; Ring <= SearchRadius; ++Ring)
		{
			for (int32 Y = -Ring; Y <= Ring; ++Y)
			{
				for (int32 X = -Ring; X <= Ring; ++X)
				{
					const auto Tile = Standing + FIntPoint(X, Y);
					if (!PlacedThings::Place(*Type, Tile, Standing, *Placeables, *Farmer)) continue;
					UE_LOG(LogCFGWorkshopDebug, Log, TEXT("%s stands on %s"), *Type->GetName(), *Tile.ToString());
					return;
				}
			}
		}
		UE_LOG(LogCFGWorkshopDebug, Warning, TEXT("%s fits nowhere near"), *Type->GetName());
	}

	void Use(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Farmer = FindFarmer(InWorld);
		auto* Placeables = InWorld ? InWorld->GetSubsystem<UPlaceableSubsystem>() : nullptr;
		if (!Farmer || !Placeables || InArgs.Num() != 1) return;
		const auto Verb = InArgs[0] == TEXT("Load") ? EThingVerb::LoadGoods : InArgs[0] == TEXT("Take") ? EThingVerb::EmptyWorkshop : EThingVerb::MakeGoods;

		TArray<FIntPoint> Where;
		Placeables->GetThings().GetKeys(Where);
		for (const auto& Tile : Where)
		{
			const auto Name = Placeables->FindThing(Tile)->Type->GetName();
			for (const auto& Option : PlacedThings::GetOptions(*Placeables->FindThing(Tile), *Farmer))
			{
				if (Option.Verb != Verb) continue;
				FText Message;
				const auto bDone = PlacedThings::Do(Option, Tile, *Placeables, *Farmer, Message);
				UE_LOG(LogCFGWorkshopDebug, Log, TEXT("%s: %s: %s"), *Name, *Option.Label.ToString(), bDone ? *Message.ToString() : TEXT("not done"));
				break;
			}
		}
	}

	void Report(UWorld* InWorld)
	{
		const auto* Farmer = FindFarmer(InWorld);
		const auto* Placeables = InWorld ? InWorld->GetSubsystem<UPlaceableSubsystem>() : nullptr;
		const auto* DayCycle = InWorld ? InWorld->GetSubsystem<UDayCycleSubsystem>() : nullptr;
		if (!Farmer || !Placeables || !DayCycle) return;

		UE_LOG(LogCFGWorkshopDebug, Log, TEXT("Day %d"), DayCycle->GetDay());
		for (const auto& Pair : Placeables->GetThings())
		{
			if (!Pair.Value.Type || !Workshops::TakesTime(Pair.Value.Type->Kind)) continue;
			const auto Made = Workshops::GetResult(Pair.Value);
			UE_LOG(LogCFGWorkshopDebug, Log, TEXT("  %s at %s: %s x%d after %d min, %d h to go%s"), *Pair.Value.Type->GetName(), *Pair.Key.ToString(),
				*ItemRules::GetName(Made.Item).ToString(), Made.Count, Pair.Value.MinutesWorked, Workshops::GetHoursLeft(Pair.Value, false),
				Made.bFinished ? TEXT(", finished") : TEXT(""));
		}
		for (const auto& Stack : Farmer->GetInventory().GetStacks())
		{
			UE_LOG(LogCFGWorkshopDebug, Log, TEXT("  Carried: %s x%d, %dg each"), *ItemRules::GetName(Stack.GetKey()).ToString(), Stack.Count,
				ItemRules::GetSellPrice(Stack.GetKey()));
		}
	}

	FAutoConsoleCommandWithWorldAndArgs PlaceCommand(TEXT("CFG.Workshop.Place"), TEXT("Stands a placeable, by its id, on the nearest tile where it fits."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PlaceNearby));
	FAutoConsoleCommandWithWorldAndArgs UseCommand(TEXT("CFG.Workshop.Use"), TEXT("Load, Take or Make: the first such choice at every workshop."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Use));
	FAutoConsoleCommandWithWorld ReportCommand(TEXT("CFG.Workshop.Report"), TEXT("Logs what is in every workshop and what is carried."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&Report));
}

#endif // !UE_BUILD_SHIPPING
