// Dev console commands for checking the controls in a running game without a hand on the mouse (D39):
//   CFG.Player.Report            where the farmer is, how it is moving, the camera and the see-through values
//   CFG.Player.ClickScreen X Y   a click at that share of the screen (0..1), through the mouse's own path
//   CFG.Player.GoToRamp [R]      puts the farmer 3 tiles below the nearest ramp up within R tiles
//   CFG.Player.ClickRampTop      clicks the flat ground 2 tiles above that ramp, so the farmer walks up it
//   CFG.Player.GoBehindTrees [R] puts the farmer on a free tile with trees between it and the camera
// The movement keys and the wheel are forced with Enhanced Input's own Input.+key / Input.-key (cheats).

#include "ChillFarmGameCharacter.h"
#include "ChillFarmGamePlayerController.h"
#include "OcclusionRules.h"
#include "ResourceSubsystem.h"
#include "SkyController.h"
#include "TerrainSettings.h"
#include "TileData.h"
#include "TileGrid.h"
#include "TileReachability.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"

#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGPlayerDebug, Log, All);

namespace PlayerControlsDebugPrivate
{
	TOptional<FIntPoint> RampTop;

	const TCHAR* ModeName(PlayerMoveRules::EMoveMode InMode)
	{
		switch (InMode)
		{
			case PlayerMoveRules::EMoveMode::Idle:         return TEXT("Idle");
			case PlayerMoveRules::EMoveMode::Path:         return TEXT("Path");
			case PlayerMoveRules::EMoveMode::FollowCursor: return TEXT("FollowCursor");
			case PlayerMoveRules::EMoveMode::Direct:       return TEXT("Direct");
		}
		return TEXT("?");
	}

	struct FContext
	{
		AChillFarmGamePlayerController* Controller = nullptr;
		AChillFarmGameCharacter* Character = nullptr;
		const UTileWorldSubsystem* Tiles = nullptr;
	};

	bool GetContext(UWorld* InWorld, FContext& OutContext)
	{
		OutContext.Controller = InWorld ? Cast<AChillFarmGamePlayerController>(InWorld->GetFirstPlayerController()) : nullptr;
		OutContext.Character = OutContext.Controller ? Cast<AChillFarmGameCharacter>(OutContext.Controller->GetPawn()) : nullptr;
		OutContext.Tiles = InWorld ? InWorld->GetSubsystem<UTileWorldSubsystem>() : nullptr;
		if (OutContext.Character && OutContext.Tiles && OutContext.Tiles->HasTiles()) return true;
		UE_LOG(LogCFGPlayerDebug, Warning, TEXT("Needs a game with tiles and the farmer"));
		return false;
	}

	// A tile's middle, on the ground as it is drawn.
	FVector GroundPoint(const FTileGrid& InGrid, const FIntPoint& InTile)
	{
		FVector Point = InGrid.GetLayout().TileCenter(InTile, InGrid.GetTile(InTile).Height);
		if (UTerrainSettings::UseSmoothTerrain()) Point.Z = TileTerrain::GetSurfaceZ(InGrid, GetDefault<UTerrainSettings>()->Shape, FVector2D(Point));
		return Point;
	}

	void Teleport(const FContext& InContext, const FIntPoint& InTile)
	{
		const FTileGrid& Grid = InContext.Tiles->GetGrid();
		const FVector Ground = GroundPoint(Grid, InTile);
		const float HalfHeight = InContext.Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		InContext.Character->TeleportTo(Ground + FVector(0.0, 0.0, HalfHeight + 5.0), InContext.Character->GetActorRotation());
	}

	void Report(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context)) return;

		const FVector Location = Context.Character->GetActorLocation();
		FIntPoint Tile;
		const FTileData* Data = Context.Tiles->FindTileAt(Location - FVector(0.0, 0.0, Context.Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 1.0), &Tile);
		const USpringArmComponent* Arm = Context.Character->FindComponentByClass<USpringArmComponent>();
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Farmer at %s, tile (%d, %d) level %d, moving %s at %.0f cm/s; camera %.0f cm away, pitch %.1f, yaw %.1f"),
			*Location.ToCompactString(), Tile.X, Tile.Y, Data ? Data->Height : -1, ModeName(Context.Controller->GetMoveMode()), Context.Character->GetVelocity().Size2D(),
			Arm ? Arm->TargetArmLength : 0.f, Arm ? -Arm->GetComponentRotation().Pitch : 0.0, Context.Character->GetCameraYaw());

		const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, WorldParameters::CollectionPath);
		const UMaterialParameterCollectionInstance* Instance = Collection ? InWorld->GetParameterCollectionInstance(Collection) : nullptr;
		if (!Instance) return;
		for (const FName Name : { OcclusionRules::CameraParameter, OcclusionRules::PawnParameter, OcclusionRules::CursorParameter, OcclusionRules::ShapeParameter })
		{
			FLinearColor Value;
			Instance->GetVectorParameterValue(Name, Value);
			UE_LOG(LogCFGPlayerDebug, Display, TEXT("  %s = (%.1f, %.1f, %.1f, %.3f)"), *Name.ToString(), Value.R, Value.G, Value.B, Value.A);
		}
	}

	void ClickScreen(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context) || InArgs.Num() < 2) return;
		FVector2D Size(1280.0, 720.0);
		if (const ULocalPlayer* Player = Context.Controller->GetLocalPlayer(); Player && Player->ViewportClient) Player->ViewportClient->GetViewportSize(Size);
		const FVector2D Pixel(FCString::Atod(*InArgs[0]) * Size.X, FCString::Atod(*InArgs[1]) * Size.Y);
		const bool bHit = Context.Controller->ClickAtScreen(Pixel);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Click at %s: %s"), *Pixel.ToString(), bHit ? TEXT("walking") : TEXT("no ground there"));
	}

	void GoToRamp(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context)) return;

		const int32 Radius = InArgs.Num() > 0 ? FMath::Max(1, FCString::Atoi(*InArgs[0])) : 64;
		const FTileGrid& Grid = Context.Tiles->GetGrid();
		const FIntPoint Centre = Grid.GetLayout().WorldToTile(Context.Character->GetActorLocation());
		const UResourceSubsystem* Resources = InWorld->GetSubsystem<UResourceSubsystem>();

		// Ramps that join flat ground below to flat ground a level up, with room to walk on both ends.
		TOptional<FIntPoint> Best;
		FIntPoint BestUphill = FIntPoint::ZeroValue;
		int64 BestDistance = MAX_int64;
		const auto IsFlatGround = [&Grid, Resources](const FIntPoint& InTile, int32 InLevel)
		{
			const FTileData* Data = Grid.FindTile(InTile);
			// Resources do not cut the navmesh (D33): a tree on the way would stop the walk, not the check.
			return Data && !Data->IsSlope() && TileReachability::IsWalkable(*Data) && Data->Height == InLevel && !(Resources && Resources->HasResource(InTile));
		};
		for (int32 Y = Centre.Y - Radius; Y <= Centre.Y + Radius; ++Y)
		{
			for (int32 X = Centre.X - Radius; X <= Centre.X + Radius; ++X)
			{
				const FIntPoint Tile(X, Y);
				const FTileData* Ramp = Grid.FindTile(Tile);
				if (!Ramp || Ramp->IsWater() || TileData::GetSlopeShape(Ramp->Slope) != ETileSlopeShape::Edge) continue;
				if (Resources && Resources->HasResource(Tile)) continue;
				const FIntPoint Uphill = TileData::GetSlopeFacing(Ramp->Slope);
				bool bRoom = true;
				for (int32 Step = 1; Step <= 3 && bRoom; ++Step) bRoom = IsFlatGround(Tile - Uphill * Step, Ramp->Height);
				for (int32 Step = 1; Step <= 2 && bRoom; ++Step) bRoom = IsFlatGround(Tile + Uphill * Step, Ramp->Height + 1);
				if (!bRoom) continue;
				const int64 Distance = (Tile - Centre).SizeSquared();
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					Best = Tile;
					BestUphill = Uphill;
				}
			}
		}
		if (!Best)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("No ramp with flat ground on both ends within %d tiles"), Radius);
			return;
		}

		const FIntPoint Start = *Best - BestUphill * 3;
		RampTop = *Best + BestUphill * 2;
		Teleport(Context, Start);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Ramp (%d, %d) up towards (%d, %d): farmer put on (%d, %d) level %d, top (%d, %d) level %d"),
			Best->X, Best->Y, BestUphill.X, BestUphill.Y, Start.X, Start.Y, Grid.GetTile(Start).Height, RampTop->X, RampTop->Y, Grid.GetTile(*RampTop).Height);
	}

	void ClickRampTop(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context)) return;
		if (!RampTop)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("Run CFG.Player.GoToRamp first"));
			return;
		}
		const FVector Target = GroundPoint(Context.Tiles->GetGrid(), *RampTop);
		FVector2D Pixel;
		int32 Width = 0, Height = 0;
		Context.Controller->GetViewportSize(Width, Height);
		if (!Context.Controller->ProjectWorldLocationToScreen(Target, Pixel) || Pixel.X < 0.0 || Pixel.Y < 0.0 || Pixel.X >= Width || Pixel.Y >= Height)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("The ramp's top is off screen"));
			return;
		}
		const bool bHit = Context.Controller->ClickAtScreen(Pixel);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Clicked the ramp's top (%d, %d) at pixel %s: %s"), RampTop->X, RampTop->Y, *Pixel.ToString(), bHit ? TEXT("walking") : TEXT("no ground there"));
	}

	void GoBehindTrees(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		const UResourceSubsystem* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
		if (!GetContext(InWorld, Context) || !Resources) return;

		const int32 Radius = InArgs.Num() > 0 ? FMath::Max(1, FCString::Atoi(*InArgs[0])) : 48;
		const FTileGrid& Grid = Context.Tiles->GetGrid();
		const FIntPoint Centre = Grid.GetLayout().WorldToTile(Context.Character->GetActorLocation());

		// The camera sits back along its yaw: tiles between it and the farmer are the ones a step back.
		const FVector Back = -FRotator(0.f, Context.Character->GetCameraYaw(), 0.f).Vector();
		// Trees only: bushes and rocks are too low to hide the farmer from this high up.
		const auto IsTree = [&](const FIntPoint& InTile)
		{
			const FTileResource* Resource = Resources->FindResource(InTile);
			const FString Name = Resource && Resource->Type ? Resource->Type->GetName() : FString();
			return Name.Contains(TEXT("Oak")) || Name.Contains(TEXT("Pine")) || Name.Contains(TEXT("Tree"));
		};
		const FTileGridLayout& Layout = Grid.GetLayout();

		TOptional<FIntPoint> Best;
		int64 BestDistance = MAX_int64;
		for (int32 Y = Centre.Y - Radius; Y <= Centre.Y + Radius; ++Y)
		{
			for (int32 X = Centre.X - Radius; X <= Centre.X + Radius; ++X)
			{
				const FIntPoint Tile(X, Y);
				const FTileData* Data = Grid.FindTile(Tile);
				if (!Data || Data->IsSlope() || !TileReachability::IsWalkable(*Data) || Resources->HasResource(Tile)) continue;
				// A canopy hides the farmer's middle when it stands 1 to 3 m towards the camera.
				bool bHidden = false;
				for (int32 Step = 1; Step <= 3 && !bHidden; ++Step)
				{
					const FVector Toward = Layout.TileCenter(Tile) + Back * (Step * Layout.TileSize);
					bHidden = IsTree(Layout.WorldToTile(Toward));
				}
				if (!bHidden) continue;
				const int64 Distance = (Tile - Centre).SizeSquared();
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					Best = Tile;
				}
			}
		}
		if (!Best)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("No free tile with a tree in front of it within %d tiles"), Radius);
			return;
		}
		Teleport(Context, *Best);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Farmer put behind a tree on (%d, %d)"), Best->X, Best->Y);
	}

	FAutoConsoleCommandWithWorldAndArgs ReportCommand(TEXT("CFG.Player.Report"),
		TEXT("Logs where the farmer is, how it is moving, the camera and the see-through collection values."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Report));
	FAutoConsoleCommandWithWorldAndArgs ClickScreenCommand(TEXT("CFG.Player.ClickScreen"),
		TEXT("CFG.Player.ClickScreen X Y: a move click at that share (0..1) of the screen."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ClickScreen));
	FAutoConsoleCommandWithWorldAndArgs GoToRampCommand(TEXT("CFG.Player.GoToRamp"),
		TEXT("Puts the farmer 3 tiles below the nearest ramp within N tiles (default 64); CFG.Player.ClickRampTop then walks up it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToRamp));
	FAutoConsoleCommandWithWorldAndArgs ClickRampTopCommand(TEXT("CFG.Player.ClickRampTop"),
		TEXT("A move click on the flat ground above the ramp CFG.Player.GoToRamp found."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ClickRampTop));
	FAutoConsoleCommandWithWorldAndArgs GoBehindTreesCommand(TEXT("CFG.Player.GoBehindTrees"),
		TEXT("Puts the farmer on the nearest free tile with trees between it and the camera, within N tiles (default 48)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoBehindTrees));
}

#endif
