// CFG.Terrain.CheckRamps: asks the navigation for a path up every ramp around the player, so a change
// to the terrain's shape can be checked in a running game without walking up each one.

#include "TerrainSettings.h"
#include "TileData.h"
#include "TileGrid.h"
#include "TileReachability.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerrainWalkCheck, Log, All);


namespace TerrainWalkCheckPrivate
{
	void CheckRamps(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		const UTileWorldSubsystem* TileWorld = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		auto* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(InWorld);
		const APlayerController* Player = InWorld ? InWorld->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (!TileWorld || !TileWorld->HasTiles() || !NavSys || !Pawn)
		{
			UE_LOG(LogTerrainWalkCheck, Warning, TEXT("CheckRamps needs a game with tiles, navigation and a player pawn"));
			return;
		}

		const int32 Radius = InArgs.Num() > 0 ? FMath::Max(1, FCString::Atoi(*InArgs[0])) : 48;
		const FTileGrid& Grid = TileWorld->GetGrid();
		const FTileGridLayout& Layout = Grid.GetLayout();
		const FTileTerrainShape& Shape = GetDefault<UTerrainSettings>()->Shape;
		const bool bSmooth = UTerrainSettings::UseSmoothTerrain();
		const FIntPoint Centre = Layout.WorldToTile(Pawn->GetActorLocation());

		// A point on the navmesh at a tile's middle, on the ground as it is drawn.
		const auto GroundPoint = [&](const FIntPoint& InTile, FVector& OutPoint)
		{
			FVector Point = Layout.TileCenter(InTile, Grid.GetTile(InTile).Height);
			if (bSmooth) Point.Z = TileTerrain::GetSurfaceZ(Grid, Shape, FVector2D(Point));
			FNavLocation Projected;
			if (!NavSys->ProjectPointToNavigation(Point, Projected, FVector(0.45 * Layout.TileSize, 0.45 * Layout.TileSize, Layout.LevelHeight))) return false;
			OutPoint = Projected.Location;
			return true;
		};

		int32 NumRamps = 0, NumWalkable = 0, NumOffNavmesh = 0;
		for (int32 Y = Centre.Y - Radius; Y <= Centre.Y + Radius; ++Y)
		{
			for (int32 X = Centre.X - Radius; X <= Centre.X + Radius; ++X)
			{
				const FIntPoint Tile(X, Y);
				const FTileData* Ramp = Grid.FindTile(Tile);
				if (!Ramp || Ramp->IsWater() || TileData::GetSlopeShape(Ramp->Slope) != ETileSlopeShape::Edge) continue;

				// Only ramps joining flat ground below to flat ground above, like the Ramps pass makes.
				const FIntPoint Uphill = TileData::GetSlopeFacing(Ramp->Slope);
				const FTileData* Low = Grid.FindTile(Tile - Uphill);
				const FTileData* High = Grid.FindTile(Tile + Uphill);
				if (!Low || !High || Low->IsSlope() || High->IsSlope() || !TileReachability::IsWalkable(*Low) || !TileReachability::IsWalkable(*High)) continue;
				if (Low->Height != Ramp->Height || High->Height != Ramp->Height + 1) continue;
				++NumRamps;

				FVector Start, End;
				if (!GroundPoint(Tile - Uphill, Start) || !GroundPoint(Tile + Uphill, End))
				{
					++NumOffNavmesh;
					UE_LOG(LogTerrainWalkCheck, Display, TEXT("Ramp (%d, %d), %.0f from the player: an end is off the navmesh"), X, Y,
						FVector2D::Distance(FVector2D(Layout.TileCenter(Tile)), FVector2D(Pawn->GetActorLocation())));
					continue;
				}

				const UNavigationPath* Path = NavSys->FindPathToLocationSynchronously(InWorld, Start, End);
				// A walk up a ramp is short; a long detour means the ramp itself is not used.
				const bool bDirect = Path && Path->IsValid() && !Path->IsPartial() && Path->GetPathLength() < 4.0 * Layout.TileSize;
				if (bDirect) ++NumWalkable;
				else UE_LOG(LogTerrainWalkCheck, Display, TEXT("Ramp (%d, %d): no path up it (%s, %.0f long)"), X, Y,
					!Path || !Path->IsValid() ? TEXT("none") : Path->IsPartial() ? TEXT("partial") : TEXT("detour"), Path ? Path->GetPathLength() : 0.0);
			}
		}

		UE_LOG(LogTerrainWalkCheck, Display, TEXT("CheckRamps around (%d, %d), %d tiles out: %d of %d ramps walkable, %d with an end off the navmesh (%s terrain, ramp flare %.2f)"),
			Centre.X, Centre.Y, Radius, NumWalkable, NumRamps, NumOffNavmesh, bSmooth ? TEXT("smooth") : TEXT("tile"), Shape.RampFlare);

		// Ends off the navmesh are usually ground it does not cover yet: say where it is and whether it is still building.
		UE_LOG(LogTerrainWalkCheck, Display, TEXT("Navigation: %s, %d build tasks left, bounds %s, player at %s"),
			NavSys->IsNavigationBuildInProgress() ? TEXT("building") : TEXT("built"), NavSys->GetNumRemainingBuildTasks(),
			*NavSys->GetNavigableWorldBounds().ToString(), *Pawn->GetActorLocation().ToString());
	}

	FAutoConsoleCommandWithWorldAndArgs CheckRampsCommand(
		TEXT("CFG.Terrain.CheckRamps"),
		TEXT("Finds a navigation path up every ramp within N tiles of the player (default 48) and logs the ones that fail."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CheckRamps));
}
