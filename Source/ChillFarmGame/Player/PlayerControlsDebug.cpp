// Dev console commands for checking the controls in a running game without a hand on the mouse (D39):
//   CFG.Player.Report            where the farmer is, how it is moving, the camera and the see-through values
//   CFG.Player.ClickScreen X Y   a click at that share of the screen (0..1), through the mouse's own path
//   CFG.Player.GoToRamp [R]      puts the farmer 3 tiles below the nearest ramp up within R tiles
//   CFG.Player.ClickRampTop      clicks the flat ground 2 tiles above that ramp, so the farmer walks up it
//   CFG.Player.GoBehindTrees [R] puts the farmer on a free tile with trees between it and the camera
//   CFG.Player.GoToWater [R]     puts the farmer on the nearest shore with open water up the screen
//   CFG.Player.ShowTree Name [Scale]  stands SM_<Name> between the farmer and the camera, on open ground
//   CFG.Player.Zoom N            adds N wheel notches
//   CFG.Player.Look Yaw Pitch    turns the shoulder view by degrees
//   CFG.Player.LookAt Sun|Moon   turns the shoulder view to it, as far up as the view goes
//   CFG.Player.GoToCliff         backs the shoulder camera into a bank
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

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogCFGPlayerDebug, Log, All);

namespace PlayerControlsDebugPrivate
{
	const TCHAR* const SkyCollectionPath = TEXT("/Game/ChillFarmGame/Rendering/MPC_Sky.MPC_Sky");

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
		auto Point = InGrid.GetLayout().TileCenter(InTile, InGrid.GetTile(InTile).Height);
		if (UTerrainSettings::UseSmoothTerrain()) Point.Z = TileTerrain::GetSurfaceZ(InGrid, GetDefault<UTerrainSettings>()->Shape, FVector2D(Point));
		return Point;
	}

	void Teleport(const FContext& InContext, const FIntPoint& InTile)
	{
		const auto& Grid = InContext.Tiles->GetGrid();
		const auto Ground = GroundPoint(Grid, InTile);
		const auto HalfHeight = InContext.Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		constexpr double DebugTeleportClearanceCm = 5.0;
		InContext.Character->TeleportTo(Ground + FVector(0.0, 0.0, HalfHeight + DebugTeleportClearanceCm),
			InContext.Character->GetActorRotation());
	}

	void Report(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context)) return;

		const auto Location = Context.Character->GetActorLocation();
		FIntPoint Tile;
		const auto* Data = Context.Tiles->FindTileAt(Location - FVector(0.0, 0.0, Context.Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 1.0), &Tile);
		const auto* Arm = Context.Character->FindComponentByClass<USpringArmComponent>();
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Farmer at %s, tile (%d, %d) level %d, moving %s at %.0f cm/s; camera %.0f cm away, pitch %.1f, yaw %.1f"),
			*Location.ToCompactString(), Tile.X, Tile.Y, Data ? Data->Height : -1, ModeName(Context.Controller->GetMoveMode()), Context.Character->GetVelocity().Size2D(),
			Arm ? Arm->TargetArmLength : 0.f, Arm ? -Arm->GetComponentRotation().Pitch : 0.0, Context.Character->GetCameraYaw());

		const auto* Camera = Context.Character->GetCameraComponent();
		const auto Eye = Camera->GetComponentLocation();
		UE_LOG(LogCFGPlayerDebug, Display,
			TEXT("Eye %s, %.0f cm from farmer, FOV %.1f, shoulder %.3f, free look %d, pulled in %d, cursor %d"),
			*Eye.ToCompactString(), FVector::Distance(Location, Eye), Camera->FieldOfView,
			Context.Character->GetShoulderWeight(), Context.Character->UsesShoulderInput(),
			Arm && Arm->IsCollisionFixApplied(), Context.Controller->ShouldShowMouseCursor());
		const auto& Grid = Context.Tiles->GetGrid();
		if (UTerrainSettings::UseSmoothTerrain() && Grid.Contains(Grid.GetLayout().WorldToTile(Eye)))
		{
			const auto GroundZ = TileTerrain::GetSurfaceZ(Grid, GetDefault<UTerrainSettings>()->Shape, FVector2D(Eye));
			UE_LOG(LogCFGPlayerDebug, Display, TEXT("Eye %.1f cm above terrain"), Eye.Z - GroundZ);
		}

		const auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, WorldParameters::CollectionPath);
		const auto* Instance = Collection ? InWorld->GetParameterCollectionInstance(Collection) : nullptr;
		if (!Instance) return;
		for (const auto Name
			: { OcclusionRules::CameraParameter, OcclusionRules::PawnParameter,
				OcclusionRules::CursorParameter, OcclusionRules::ShapeParameter,
				OcclusionRules::TreeOpeningParameter, OcclusionRules::LeafShapeParameter })
		{
			FLinearColor Value;
			Instance->GetVectorParameterValue(Name, Value);
			UE_LOG(LogCFGPlayerDebug, Display, TEXT("  %s = (%.1f, %.1f, %.1f, %.3f)"), *Name.ToString(), Value.R, Value.G, Value.B, Value.A);
		}
	}

	void Zoom(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context) || InArgs.IsEmpty()) return;
		Context.Character->AddCameraZoom(FCString::Atof(*InArgs[0]));
	}

	void Look(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context) || InArgs.Num() < 2) return;
		Context.Character->LookOverShoulder(FCString::Atof(*InArgs[0]), FCString::Atof(*InArgs[1]));
	}

	void LookAt(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context) || InArgs.IsEmpty()) return;
		const auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, SkyCollectionPath);
		const auto* Instance = Collection ? InWorld->GetParameterCollectionInstance(Collection) : nullptr;
		if (!Instance) return;

		FLinearColor Direction;
		Instance->GetVectorParameterValue(InArgs[0] == TEXT("Moon") ? SkyParameters::MoonDirection : SkyParameters::SunDirection, Direction);
		const auto Target = FVector(Direction.R, Direction.G, Direction.B).Rotation();
		// Down to the pitch limit first, then up from it.
		constexpr float PastPitchLimit = -180.f;
		const auto Lowest = CameraRigRules::ClampLookPitch(PastPitchLimit);
		Context.Character->LookOverShoulder(0.f, PastPitchLimit);
		Context.Character->LookOverShoulder(
			FRotator::NormalizeAxis(Target.Yaw - Context.Character->GetCameraYaw()), Target.Pitch - Lowest);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("%s is at yaw %.0f, %.0f degrees up"), *InArgs[0], Target.Yaw, Target.Pitch);
	}

	void GoToCliff(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context) || !Context.Character->UsesShoulderInput()) return;
		const auto& Grid = Context.Tiles->GetGrid();
		const auto Centre = Grid.GetLayout().WorldToTile(Context.Character->GetActorLocation());
		const auto* Resources = InWorld->GetSubsystem<UResourceSubsystem>();
		// Two flat tiles below a sharp step. Look slightly up so the socket would be below the bank.
		constexpr int32 CliffSearchRadiusTiles = 64;
		constexpr int32 CliffTopOffsetTiles = 2;
		constexpr float CliffLookPitchDegrees = 14.f;
		for (int32 Radius = 0; Radius <= CliffSearchRadiusTiles; ++Radius)
		{
			for (int32 Y = -Radius; Y <= Radius; ++Y)
			{
				for (int32 X = -Radius; X <= Radius; ++X)
				{
					if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Radius) continue;
					const auto Tile = Centre + FIntPoint(X, Y);
					const auto* Low = Grid.FindTile(Tile);
					if (!Low || Low->IsSlope() || !TileReachability::IsWalkable(*Low)) continue;
					if (Resources && Resources->HasResource(Tile)) continue;
					for (const auto& Step : FTileGrid::GetCardinalOffsets())
					{
						const auto* Foot = Grid.FindTile(Tile + Step);
						const auto* High = Grid.FindTile(Tile + Step * CliffTopOffsetTiles);
						if (!Foot || !High || Foot->Height != Low->Height || High->Height <= Low->Height) continue;
						if (Foot->IsSlope() || High->IsSlope() || Foot->IsWater() || High->IsWater()) continue;
						Teleport(Context, Tile);
						const auto Yaw = FVector(-Step.X, -Step.Y, 0.0).Rotation().Yaw;
						const auto Pitch = Context.Character->GetCameraComponent()->GetComponentRotation().Pitch;
						Context.Character->LookOverShoulder(Yaw - Context.Character->GetCameraYaw(),
							CliffLookPitchDegrees - Pitch);
						UE_LOG(LogCFGPlayerDebug, Display, TEXT("Cliff behind (%d, %d), levels %d to %d"),
							Tile.X, Tile.Y, Low->Height, High->Height);
						return;
					}
				}
			}
		}
		UE_LOG(LogCFGPlayerDebug, Warning, TEXT("No cliff nearby"));
	}

	void ClickScreen(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context) || InArgs.Num() < 2) return;
		constexpr double FallbackClickScreenWidthPx = 1280.0;
		constexpr double FallbackClickScreenHeightPx = 720.0;
		FVector2D Size(FallbackClickScreenWidthPx, FallbackClickScreenHeightPx);
		if (const auto* Player = Context.Controller->GetLocalPlayer(); Player && Player->ViewportClient)
		{
			Player->ViewportClient->GetViewportSize(Size);
		}
		const FVector2D Pixel(FCString::Atod(*InArgs[0]) * Size.X, FCString::Atod(*InArgs[1]) * Size.Y);
		const auto bHit = Context.Controller->ClickAtScreen(Pixel);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Click at %s: %s"), *Pixel.ToString(), bHit ? TEXT("walking") : TEXT("no ground there"));
	}

	void GoToRamp(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context)) return;

		constexpr int32 DefaultRampSearchRadiusTiles = 64;
		const int32 Radius = InArgs.Num() > 0
			? FMath::Max(1, FCString::Atoi(*InArgs[0])) : DefaultRampSearchRadiusTiles;
		const auto& Grid = Context.Tiles->GetGrid();
		const auto Centre = Grid.GetLayout().WorldToTile(Context.Character->GetActorLocation());
		const auto* Resources = InWorld->GetSubsystem<UResourceSubsystem>();

		// Ramps that join flat ground below to flat ground a level up, with room to walk on both ends.
		constexpr int32 RampApproachTiles = 3;
		constexpr int32 RampExitTiles = 2;
		TOptional<FIntPoint> Best;
		auto BestUphill = FIntPoint::ZeroValue;
		int64 BestDistance = MAX_int64;
		const auto IsFlatGround = [&Grid, Resources](const FIntPoint& InTile, int32 InLevel)
		{
			const auto* Data = Grid.FindTile(InTile);
			// Resources do not cut the navmesh (D33): a tree on the way would stop the walk, not the check.
			return Data && !Data->IsSlope() && TileReachability::IsWalkable(*Data) && Data->Height == InLevel && !(Resources && Resources->HasResource(InTile));
		};
		for (int32 Y = Centre.Y - Radius; Y <= Centre.Y + Radius; ++Y)
		{
			for (int32 X = Centre.X - Radius; X <= Centre.X + Radius; ++X)
			{
				const FIntPoint Tile(X, Y);
				const auto* Ramp = Grid.FindTile(Tile);
				if (!Ramp || Ramp->IsWater() || TileData::GetSlopeShape(Ramp->Slope) != ETileSlopeShape::Edge) continue;
				if (Resources && Resources->HasResource(Tile)) continue;
				const auto Uphill = TileData::GetSlopeFacing(Ramp->Slope);
				auto bRoom = true;
				for (int32 Step = 1; Step <= RampApproachTiles && bRoom; ++Step)
				{
					bRoom = IsFlatGround(Tile - Uphill * Step, Ramp->Height);
				}
				for (int32 Step = 1; Step <= RampExitTiles && bRoom; ++Step)
				{
					bRoom = IsFlatGround(Tile + Uphill * Step, Ramp->Height + 1);
				}
				if (!bRoom) continue;
				const int64 Distance = (Tile - Centre).SizeSquared();
				if (!(Distance < BestDistance)) continue;

				BestDistance = Distance;
				Best = Tile;
				BestUphill = Uphill;
			}
		}
		if (!Best)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("No ramp with flat ground on both ends within %d tiles"), Radius);
			return;
		}

		const auto Start = *Best - BestUphill * RampApproachTiles;
		RampTop = *Best + BestUphill * RampExitTiles;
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
		const auto Target = GroundPoint(Context.Tiles->GetGrid(), *RampTop);
		FVector2D Pixel;
		int32 Width = 0, Height = 0;
		Context.Controller->GetViewportSize(Width, Height);
		if (!Context.Controller->ProjectWorldLocationToScreen(Target, Pixel) || Pixel.X < 0.0 || Pixel.Y < 0.0 || Pixel.X >= Width || Pixel.Y >= Height)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("The ramp's top is off screen"));
			return;
		}
		const auto bHit = Context.Controller->ClickAtScreen(Pixel);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Clicked the ramp's top (%d, %d) at pixel %s: %s"), RampTop->X, RampTop->Y, *Pixel.ToString(), bHit ? TEXT("walking") : TEXT("no ground there"));
	}

	void GoToWater(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		if (!GetContext(InWorld, Context)) return;

		constexpr int32 DefaultWaterSearchRadiusTiles = 128;
		constexpr int32 OpenWaterTiles = 5;
		const int32 Radius = InArgs.Num() > 0
			? FMath::Max(1, FCString::Atoi(*InArgs[0])) : DefaultWaterSearchRadiusTiles;
		const auto& Grid = Context.Tiles->GetGrid();
		const auto& Layout = Grid.GetLayout();
		const auto Centre = Layout.WorldToTile(Context.Character->GetActorLocation());
		const auto Ahead = FRotator(0.f, Context.Character->GetCameraYaw(), 0.f).Vector();

		TOptional<FIntPoint> Best;
		int64 BestDistance = MAX_int64;
		for (int32 Y = Centre.Y - Radius; Y <= Centre.Y + Radius; ++Y)
		{
			for (int32 X = Centre.X - Radius; X <= Centre.X + Radius; ++X)
			{
				const FIntPoint Tile(X, Y);
				const int64 Distance = (Tile - Centre).SizeSquared();
				if (Distance >= BestDistance) continue;
				const auto* Data = Grid.FindTile(Tile);
				if (!Data || Data->IsSlope() || !TileReachability::IsWalkable(*Data)) continue;
				auto bOpenWater = true;
				for (int32 Step = 1; Step <= OpenWaterTiles && bOpenWater; ++Step)
				{
					const auto* Water = Grid.FindTile(Layout.WorldToTile(Layout.TileCenter(Tile) + Ahead * (Step * Layout.TileSize)));
					bOpenWater = Water && Water->IsWater();
				}
				if (!bOpenWater) continue;

				BestDistance = Distance;
				Best = Tile;
			}
		}
		if (!Best)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("No shore with open water ahead within %d tiles"), Radius);
			return;
		}
		Teleport(Context, *Best);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Farmer put on the shore (%d, %d)"), Best->X, Best->Y);
	}

	void GoBehindTrees(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		const auto* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
		if (!GetContext(InWorld, Context) || !Resources) return;

		constexpr int32 DefaultTreeSearchRadiusTiles = 48;
		const int32 Radius = InArgs.Num() > 0
			? FMath::Max(1, FCString::Atoi(*InArgs[0])) : DefaultTreeSearchRadiusTiles;
		const auto& Grid = Context.Tiles->GetGrid();
		const auto Centre = Grid.GetLayout().WorldToTile(Context.Character->GetActorLocation());

		constexpr int32 TreeCoverCheckDistanceTiles = 3;
		// The camera sits back along its yaw: tiles between it and the farmer are the ones a step back.
		const auto Back = -FRotator(0.f, Context.Character->GetCameraYaw(), 0.f).Vector();
		// Trees only: bushes and rocks are too low to hide the farmer from this high up.
		const auto IsTree = [&](const FIntPoint& InTile)
		{
			const auto* Resource = Resources->FindResource(InTile);
			const auto Name = Resource && Resource->Type ? Resource->Type->GetName() : FString();
			return Name.Contains(TEXT("Oak")) || Name.Contains(TEXT("Pine")) || Name.Contains(TEXT("Tree"));
		};
		const auto& Layout = Grid.GetLayout();

		TOptional<FIntPoint> Best;
		int64 BestDistance = MAX_int64;
		for (int32 Y = Centre.Y - Radius; Y <= Centre.Y + Radius; ++Y)
		{
			for (int32 X = Centre.X - Radius; X <= Centre.X + Radius; ++X)
			{
				const FIntPoint Tile(X, Y);
				const auto* Data = Grid.FindTile(Tile);
				if (!Data || Data->IsSlope() || !TileReachability::IsWalkable(*Data) || Resources->HasResource(Tile)) continue;
				// A canopy hides the farmer's middle when it stands 1 to 3 m towards the camera.
				auto bHidden = false;
				for (int32 Step = 1; Step <= TreeCoverCheckDistanceTiles && !bHidden; ++Step)
				{
					const auto Toward = Layout.TileCenter(Tile) + Back * (Step * Layout.TileSize);
					bHidden = IsTree(Layout.WorldToTile(Toward));
				}
				if (!bHidden) continue;
				const int64 Distance = (Tile - Centre).SizeSquared();
				if (!(Distance < BestDistance)) continue;

				BestDistance = Distance;
				Best = Tile;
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

	TWeakObjectPtr<AStaticMeshActor> ShownTree;

	// For test pictures of a tree that may not grow in the world yet.
	void ShowTree(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		FContext Context;
		const auto* Resources = InWorld ? InWorld->GetSubsystem<UResourceSubsystem>() : nullptr;
		if (InArgs.IsEmpty() || !GetContext(InWorld, Context) || !Resources) return;

		const auto Path = FString::Printf(TEXT("/Game/ChillFarmGame/World/Trees/SM_%s.SM_%s"), *InArgs[0], *InArgs[0]);
		auto* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!Mesh)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("No tree %s"), *Path);
			return;
		}

		constexpr float DefaultShownTreeScale = 0.75f; // About what the resource assets use.
		constexpr int32 TreeDistanceTiles = 2;
		constexpr int32 ClearRadiusTiles = 3;
		constexpr int32 SearchRadiusTiles = 64;
		const auto Scale = InArgs.Num() > 1 ? FCString::Atof(*InArgs[1]) : DefaultShownTreeScale;
		const auto& Grid = Context.Tiles->GetGrid();
		const auto& Layout = Grid.GetLayout();
		const auto Centre = Layout.WorldToTile(Context.Character->GetActorLocation());
		const auto Back = -FRotator(0.f, Context.Character->GetCameraYaw(), 0.f).Vector();
		const auto TreeTile = [&](const FIntPoint& InTile)
		{
			return Layout.WorldToTile(Layout.TileCenter(InTile) + Back * (TreeDistanceTiles * Layout.TileSize));
		};
		// Level and empty around the tree, so nothing else hides the farmer.
		const auto IsOpen = [&](const FIntPoint& InTree)
		{
			const auto* Middle = Grid.FindTile(InTree);
			if (!Middle) return false;
			for (int32 Y = -ClearRadiusTiles; Y <= ClearRadiusTiles; ++Y)
			{
				for (int32 X = -ClearRadiusTiles; X <= ClearRadiusTiles; ++X)
				{
					const auto Tile = InTree + FIntPoint(X, Y);
					const auto* Data = Grid.FindTile(Tile);
					if (!Data || Data->Height != Middle->Height || Data->IsSlope()) return false;
					if (!TileReachability::IsWalkable(*Data) || Resources->HasResource(Tile)) return false;
				}
			}
			return true;
		};

		TOptional<FIntPoint> Best;
		int64 BestDistance = MAX_int64;
		for (int32 Y = Centre.Y - SearchRadiusTiles; Y <= Centre.Y + SearchRadiusTiles; ++Y)
		{
			for (int32 X = Centre.X - SearchRadiusTiles; X <= Centre.X + SearchRadiusTiles; ++X)
			{
				const FIntPoint Tile(X, Y);
				const int64 Distance = (Tile - Centre).SizeSquared();
				if (Distance >= BestDistance || !IsOpen(TreeTile(Tile))) continue;
				BestDistance = Distance;
				Best = Tile;
			}
		}
		if (!Best)
		{
			UE_LOG(LogCFGPlayerDebug, Warning, TEXT("No open ground for a tree within %d tiles"), SearchRadiusTiles);
			return;
		}

		if (auto* Old = ShownTree.Get()) Old->Destroy();
		auto* Tree = InWorld->SpawnActor<AStaticMeshActor>(GroundPoint(Grid, TreeTile(*Best)), FRotator::ZeroRotator);
		if (!Tree) return;
		auto* Component = Tree->GetStaticMeshComponent();
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetStaticMesh(Mesh);
		Tree->SetActorScale3D(FVector(Scale));
		ShownTree = Tree;
		Teleport(Context, *Best);
		UE_LOG(LogCFGPlayerDebug, Display, TEXT("Farmer put behind %s on (%d, %d)"), *Mesh->GetName(), Best->X, Best->Y);
	}

	FAutoConsoleCommandWithWorldAndArgs ZoomCommand(TEXT("CFG.Player.Zoom"),
		TEXT("Adds N wheel notches (positive zooms in)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Zoom));
	FAutoConsoleCommandWithWorldAndArgs LookCommand(TEXT("CFG.Player.Look"),
		TEXT("Turns the shoulder view by yaw and pitch deltas in degrees."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Look));
	FAutoConsoleCommandWithWorldAndArgs LookAtCommand(TEXT("CFG.Player.LookAt"),
		TEXT("CFG.Player.LookAt Sun|Moon: turns the shoulder view to it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LookAt));
	FAutoConsoleCommandWithWorldAndArgs CliffCommand(TEXT("CFG.Player.GoToCliff"),
		TEXT("Puts the farmer below a bank and backs the shoulder camera into it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToCliff));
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
	FAutoConsoleCommandWithWorldAndArgs GoToWaterCommand(TEXT("CFG.Player.GoToWater"),
		TEXT("Puts the farmer on the nearest shore with open water ahead of the camera, within N tiles (default 128)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&GoToWater));
	FAutoConsoleCommandWithWorldAndArgs ShowTreeCommand(TEXT("CFG.Player.ShowTree"),
		TEXT("CFG.Player.ShowTree Name [Scale]: stands World/Trees/SM_<Name> between the farmer and the camera, on the nearest open ground."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ShowTree));
}

#endif
