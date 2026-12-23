// Console commands to look at abandoned fields in a running game without waiting for the nights:
//
//   CFG.Farming.GrowWeeds [Radius]  tills the free ground around the farmer: weeds on both sides, crops in the
//                              middle row. 2 tiles to each side unless told otherwise.
//   CFG.Farming.RotCrops       tills the free ground around the farmer: crops that fall tonight, some of them seed
//                              themselves. Follow it with CFG.Farming.NextDay.

#include "CropBook.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "FarmlandRevert.h"
#include "TileFarming.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGWeedDebug, Log, All);


namespace WeedDebugPrivate
{
	constexpr int32 PatchRadius = 2;
	constexpr int32 LargestRadius = 40;

	void GrowWeeds(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const int32 Radius = InArgs.IsEmpty() ? PatchRadius : FMath::Clamp(FCString::Atoi(*InArgs[0]), 1, LargestRadius);
		auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		auto* Crops = InWorld ? InWorld->GetSubsystem<UCropSubsystem>() : nullptr;
		auto* Fields = InWorld ? InWorld->GetSubsystem<UFarmlandRevertSubsystem>() : nullptr;
		const auto* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		FIntPoint Standing;
		if (!Tiles || !Crops || !Fields || !Pawn || !Tiles->FindTileAt(Pawn->GetActorLocation(), &Standing))
		{
			UE_LOG(LogCFGWeedDebug, Warning, TEXT("No weeds: no farmer on a tile"));
			return;
		}

		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TileFarming::TillStep;

		// Farmland on one side of the crops, a field that has turned to dirt on the other.
		auto Tracked = Fields->GetTracked();
		for (int32 Y = -Radius; Y <= Radius; ++Y)
		{
			for (int32 X = -Radius; X <= Radius; ++X)
			{
				const auto Point = Standing + FIntPoint(X, Y);
				const auto* Tile = Tiles->GetGrid().FindTile(Point);
				if (!Tile || !TileFarming::CanTill(*Tile)) continue;

				Tiles->MutateTile(Point, Y > 0 ? FarmlandRevert::MakeRevertToDirt() : TileFarming::MakeTill(), Context);
				if (Y == 0)
				{
					if (!UCropBook::Get().Crops.IsEmpty()) Crops->Plant(Point, *UCropBook::Get().Crops[0]);
					continue;
				}
				Tracked.Add(Point, Y > 0 ? FarmlandRevert::FNeglectedTile{ EFarmlandRevertStage::Dirt, 0 }
					: FarmlandRevert::FNeglectedTile{ EFarmlandRevertStage::Farmland, FarmlandRevert::GetNightsToWeeds() });
			}
		}
		Fields->SetTracked(Tracked);
		UE_LOG(LogCFGWeedDebug, Display, TEXT("%d tiles with weeds around (%d, %d)"), Fields->GetWeedyTiles().Num(), Standing.X, Standing.Y);
	}

	void RotCrops(UWorld* InWorld)
	{
		auto* Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		auto* Crops = InWorld ? InWorld->GetSubsystem<UCropSubsystem>() : nullptr;
		const auto* Controller = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		FIntPoint Standing;
		if (!Tiles || !Crops || !Pawn || UCropBook::Get().Crops.IsEmpty() || !Tiles->FindTileAt(Pawn->GetActorLocation(), &Standing))
		{
			UE_LOG(LogCFGWeedDebug, Warning, TEXT("No crops: no farmer on a tile, or no crop types"));
			return;
		}

		// A crop that does not grow back, on its last night.
		const UCropType* Type = nullptr;
		for (const auto& Known : UCropBook::Get().Crops) if (!Type && Known && Known->RegrowStage == INDEX_NONE) Type = Known;
		if (!Type) return;
		FCropState Rotten;
		Rotten.Stage = static_cast<uint8>(Type->GetLastStage());
		Rotten.NightsRipe = static_cast<uint8>(CropGrowth::Windows.RipeDays + CropGrowth::Windows.OverripeDays + CropGrowth::Windows.RottenDays - 1);

		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TileFarming::TillStep;
		int32 Planted = 0;
		for (int32 Y = -PatchRadius; Y <= PatchRadius; ++Y)
		{
			for (int32 X = -PatchRadius; X <= PatchRadius; ++X)
			{
				const auto Point = Standing + FIntPoint(X, Y);
				const auto* Tile = Tiles->GetGrid().FindTile(Point);
				if (!Tile || !TileFarming::CanTill(*Tile)) continue;
				Tiles->MutateTile(Point, TileFarming::MakeTill(), Context);
				if (Crops->RestoreCrop(Point, *Type, Rotten)) ++Planted;
			}
		}
		UE_LOG(LogCFGWeedDebug, Display, TEXT("%d rotten crops around (%d, %d) fall tonight"), Planted, Standing.X, Standing.Y);
	}

	FAutoConsoleCommandWithWorldAndArgs GrowWeedsCommand(
		TEXT("CFG.Farming.GrowWeeds"),
		TEXT("Turns the free ground around the farmer into a field with crops and weeds. Takes how many tiles to each side."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GrowWeeds));

	FAutoConsoleCommandWithWorld RotCropsCommand(
		TEXT("CFG.Farming.RotCrops"),
		TEXT("Turns the free ground around the farmer into a field of rotten crops that fall tonight."),
		FConsoleCommandWithWorldDelegate::CreateStatic(&RotCrops));
}

#endif
