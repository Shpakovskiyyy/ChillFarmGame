#include "CliffTest.h"

#include "ResourceSubsystem.h"
#include "TileData.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogCliffTest, Log, All);


namespace CliffTestPrivate
{
	constexpr int32 MinPlateauLevels = 2;
	constexpr int32 MaxPlateauLevels = 14;

	int32 ClampLevels(int32 InLevels)
	{
		return FMath::Clamp(InLevels, MinPlateauLevels, MaxPlateauLevels);
	}
}


TArray<CliffTest::FTile> CliffTest::MakeLayout(const FTileGridLayout& InMap, const FIntPoint& InPlayer, int32 InLevels)
{
	constexpr int32 Summit = 12;
	constexpr int32 RunWidth = 3;
	constexpr int32 Width = Summit + 2 * RunWidth;
	constexpr int32 Approach = 2;
	constexpr int32 Depth = Approach + Summit;
	if (!InMap.Contains(InPlayer) || InMap.Size.X < Width) return {};

	const int32 Away = InPlayer.Y >= Depth ? -1 : 1;
	if (!InMap.Contains(InPlayer + FIntPoint(0, Away * Depth))) return {};

	const int32 Left = FMath::Clamp(InPlayer.X - Summit / 2, 0, InMap.Size.X - Width);
	const int32 Levels = CliffTestPrivate::ClampLevels(InLevels);
	const int32 Middle = Levels / 2;
	constexpr int32 RampSetbackTiles = 2;
	constexpr int32 FirstRamp = Approach + RampSetbackTiles;
	const auto Outward = TileData::MakeEdgeSlope(FIntPoint(0, Away));
	const auto Inward = TileData::MakeEdgeSlope(FIntPoint(0, -Away));

	// Leave the near and west faces sheer. Go up the outer strip on the east, turn on the
	// halfway ledge at the far end and come back along the summit to a flat landing.
	TArray<FTile> Tiles;
	Tiles.Reserve(Width * Depth);
	for (int32 Row = 0; Row < Depth; ++Row)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			int32 Height = Row < Approach ? 0 : Levels;
			uint8 Slope = 0;
			if (X >= Summit + RunWidth)
			{
				const int32 Step = Row - FirstRamp;
				Height = FMath::Clamp(Step, 0, Middle);
				if (Step >= 0 && Step < Middle) Slope = Outward;
			}
			else if (X >= Summit && Row >= Approach)
			{
				const int32 Step = Row - FirstRamp;
				Height = FMath::Clamp(Levels - Step - 1, Middle, Levels);
				if (Step >= 0 && Step < Levels - Middle) Slope = Inward;
			}

			const auto Tile = FIntPoint(Left + X, InPlayer.Y + Away * (Row + 1));
			Tiles.Add({ Tile, static_cast<uint8>(Height), Slope });
		}
	}
	return Tiles;
}


namespace CliffTestPrivate
{
	void RaiseMountain(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		if (!InWorld || !InWorld->IsGameWorld()) return;
		auto* Tiles = InWorld->GetSubsystem<UTileWorldSubsystem>();
		const auto* Resources = InWorld->GetSubsystem<UResourceSubsystem>();
		const auto* Player = InWorld->GetFirstPlayerController();
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		FIntPoint Centre;
		const auto* Ground = Tiles && Pawn ? Tiles->FindTileAt(Pawn->GetActorLocation(), &Centre) : nullptr;
		if (!Ground || !Ground->IsGenerated() || !Resources)
		{
			UE_LOG(LogCliffTest, Warning, TEXT("CliffTest needs a player on a generated map"));
			return;
		}

		const int32 Levels = InArgs.IsEmpty() ? CliffTest::DefaultLevels : ClampLevels(FCString::Atoi(*InArgs[0]));
		const auto Mountain = CliffTest::MakeLayout(Tiles->GetLayout(), Centre, Levels);
		if (Mountain.IsEmpty() || Ground->Height + Levels > MAX_uint8)
		{
			UE_LOG(LogCliffTest, Warning, TEXT("No room for CliffTest at (%d, %d)"), Centre.X, Centre.Y);
			return;
		}

		TArray<TPair<FIntPoint, FTileMutation>> Edits;
		Edits.Reserve(Mountain.Num());
		for (const auto& Tile : Mountain)
		{
			const auto& Before = Tiles->GetGrid().GetTile(Tile.Coordinates);
			FTileMutation Edit;
			Edit.SetHeight(static_cast<uint8>(Ground->Height + Tile.Height)).SetSlope(Tile.Slope);
			if (Before.IsWater() || Before.Type == ETileType::Rock) Edit.SetType(ETileType::Grass);

			// ResourceSubsystem follows Occupied in OnTileChanged. Keep other occupants and redraw once.
			if (Resources->HasResource(Tile.Coordinates)) Edit.SetFlag(ETileFlags::Occupied, false);
			Edits.Emplace(Tile.Coordinates, Edit);
		}

		FTileChangeContext Context;
		Context.Source = ETileMutationSource::Gameplay;
		Context.Step = TEXT("CliffTest");
		Context.Instigator = Pawn;
		const int32 Changed = Tiles->MutateTiles(Edits, Context);
		UE_LOG(LogCliffTest, Display, TEXT("CliffTest at (%d, %d), %d levels, %d tiles changed"),
			Centre.X, Centre.Y, Levels, Changed);
	}

	FAutoConsoleCommandWithWorldAndArgs CliffTestCommand(
		TEXT("CFG.World.CliffTest"),
		TEXT("Raise a test plateau beside the player. Levels 2..14 (default 12). Changes persist in saves."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RaiseMountain));
}
