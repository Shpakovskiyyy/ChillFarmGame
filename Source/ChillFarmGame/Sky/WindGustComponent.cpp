#include "WindGustComponent.h"

#include "TileWorldSubsystem.h"
#include "WindGustShapes.h"
#include "WindSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"


DEFINE_LOG_CATEGORY_STATIC(LogCFGWindGusts, Log, All);

namespace WindGustComponentPrivate
{
	TAutoConsoleVariable<int32> CVarEnable(TEXT("CFG.WindGusts.Enable"), 1, TEXT("Draws the painted wind lines."));
	TAutoConsoleVariable<float> CVarForceWind(TEXT("CFG.WindGusts.ForceWind"), -1.f,
		TEXT("Wind speed the painted lines follow instead of the weather's (clear 0.8, storm 3). Negative: the real wind."));

	// The mesh is this much wider than the stroke, so the ragged edge has room.
	constexpr float EdgeMargin = 1.4f;

	// The breeze lines vanished over foliage at the drawn opacity.
	constexpr float BreezeExtraOpacity = 0.1f;

	// Where a gust may be centred, in half screen widths from the farmer: across, towards the camera
	// and away from it.
	constexpr double SpreadAcross = 0.8;
	constexpr double SpreadNear = 0.4;
	constexpr double SpreadFar = 0.6;
	constexpr int32 PlacementTries = 12;

	// Space kept between two gusts, in cm.
	constexpr double GustGap = 40.0;

	// The spread, size and screen position of a gust are those of one this high above the farmer's
	// feet; a higher one is moved towards the camera and shrunk, so it only gains height over the trees.
	constexpr double ViewHeight = 450.0;

	// A gust stays this far below the camera, and is not drawn with less than MinClearance above the
	// ground under it (high terraces seen from close up).
	constexpr double CameraClearance = 250.0;
	constexpr double MinClearance = 450.0;

	// The farmer's feet below the actor's centre, for worlds without tiles.
	constexpr double FarmerHalfHeight = 90.0;

	// One ribbon in the plane: InPoints are the centre line relative to the gust's centre.
	void BuildMesh(UProceduralMeshComponent& InMesh, const FWindGustLineShape& InShape, const TArray<FVector2D>& InPoints, float InWidthScale)
	{
		const int32 Count = InPoints.Num();
		const float HalfWidth = InShape.Width * WindGustShapes::UnitsToCm * InWidthScale * 0.5f * EdgeMargin;
		const FLinearColor Tint = FLinearColor::FromSRGBColor(InShape.Tint);

		TArray<double> Distances = { 0.0 };
		for (int32 Index = 1; Index < Count; ++Index) Distances.Add(Distances.Last() + FVector2D::Distance(InPoints[Index - 1], InPoints[Index]));

		TArray<FVector> Vertices;
		TArray<FVector> Normals;
		TArray<FVector2D> UV0;
		TArray<FVector2D> UV1;
		TArray<FLinearColor> Colors;
		TArray<int32> Triangles;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double Share = Distances[Index] / FMath::Max(Distances.Last(), 1.0);

			// Pointed at both ends of every painted stretch, nothing in the gaps between dashes.
			float Taper = 0.f;
			const int32 NumDashes = FMath::Max(InShape.Dashes.Num(), 1);
			for (int32 Dash = 0; Dash < NumDashes; ++Dash)
			{
				const FVector2D Stretch = InShape.Dashes.IsEmpty() ? FVector2D(0.0, 1.0) : InShape.Dashes[Dash];
				if (Share < Stretch.X || Share > Stretch.Y) continue;
				const double Along = FMath::Clamp((Share - Stretch.X) / (Stretch.Y - Stretch.X), 0.0, 1.0);
				Taper = 0.08f + 0.92f * FMath::Pow(FMath::Max(static_cast<float>(FMath::Sin(UE_DOUBLE_PI * Along)), 0.f), 0.64f);
				break;
			}

			const FVector2D Tangent = (InPoints[FMath::Min(Index + 1, Count - 1)] - InPoints[FMath::Max(Index - 1, 0)]).GetSafeNormal();
			const FVector2D Across(-Tangent.Y, Tangent.X);
			const FVector2D Offset = Across * (HalfWidth * Taper);
			FLinearColor Color = Tint;
			Color.A = FMath::Pow(Taper, 0.38f);

			for (const float Side : { 1.f, -1.f })
			{
				Vertices.Add(FVector(InPoints[Index] + Offset * Side, 0.0));
				Normals.Add(FVector::UpVector);
				UV0.Add(FVector2D(Distances[Index], Side * EdgeMargin));
				UV1.Add(FVector2D(Share, Taper));
				Colors.Add(Color);
			}
			if (Index + 1 < Count)
			{
				const int32 First = Index * 2;
				Triangles.Append({ First, First + 2, First + 1, First + 1, First + 2, First + 3 });
			}
		}
		InMesh.CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UV0, UV1, TArray<FVector2D>(), TArray<FVector2D>(),
			Colors, TArray<FProcMeshTangent>(), false, false);
	}
}


UWindGustComponent::UWindGustComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the camera has moved this frame, so spots are judged from where the frame is drawn.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	Material = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Rendering/M_WindGust.M_WindGust")));
}

void UWindGustComponent::BeginPlay()
{
	Super::BeginPlay();
	Stream.GenerateNewSeed();
	LoadedMaterial = Material.LoadSynchronous();
	if (!LoadedMaterial) UE_LOG(LogCFGWindGusts, Warning, TEXT("No wind gust material (run -run=WindGustSetup): no wind lines."));
}

void UWindGustComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	using namespace WindGustComponentPrivate;

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const auto* World = GetWorld();
	if (!World || !World->IsGameWorld() || !LoadedMaterial) return;

	const auto* Wind = World->GetSubsystem<UWindSubsystem>();
	if (!Wind || CVarEnable.GetValueOnGameThread() == 0)
	{
		Clear();
		return;
	}

	Tuning.GustSpeedPerWind = Wind->GetTuning().GustSpeedPerWind;
	const float Forced = CVarForceWind.GetValueOnGameThread();
	const float Speed = Forced >= 0.f ? Forced : Wind->GetState().Speed;

	AdvanceLive(Speed, DeltaTime);

	if (Speed < Tuning.DeadWind)
	{
		SpawnSeconds = 0.f;
		return;
	}
	SpawnSeconds -= DeltaTime;
	if (SpawnSeconds > 0.f) return;

	FView View;
	if (!GetView(View)) return;
	TrySpawn(Speed, Wind->GetState().GetDirection(), View);
	SpawnSeconds = WindGustRules::RollSpawnGap(WindGustRules::GetWindValues(Speed, Tuning), Stream, Tuning);
}

bool UWindGustComponent::GetView(FView& OutView) const
{
	const auto* Player = GetWorld()->GetFirstPlayerController();
	const auto* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (!Camera || !Pawn) return false;

	const FRotationMatrix Rotation(Camera->GetCameraRotation());
	OutView.Camera = Camera->GetCameraLocation();
	OutView.Farmer = Pawn->GetActorLocation();
	OutView.Right = FVector2D(Rotation.GetUnitAxis(EAxis::Y)).GetSafeNormal();
	OutView.Forward = FVector2D(OutView.Right.Y, -OutView.Right.X);
	OutView.HalfWidth = FVector::Distance(OutView.Camera, OutView.Farmer) * FMath::Tan(FMath::DegreesToRadians(Camera->GetFOVAngle() * 0.5f));
	return true;
}

void UWindGustComponent::AdvanceLive(float InWind, float InDeltaSeconds)
{
	for (int32 Index = Live.Num() - 1; Index >= 0; --Index)
	{
		auto& Gust = Live[Index];
		WindGustRules::AdvanceGust(Gust.State, InWind, InDeltaSeconds, Tuning);
		if (WindGustRules::IsGustFinished(Gust.State, Tuning))
		{
			Remove(Index);
			continue;
		}
		for (int32 Ribbon = 0; Ribbon < Gust.Meshes.Num(); ++Ribbon)
		{
			auto* Mesh = Meshes[Gust.Meshes[Ribbon]].Get();
			Mesh->SetCustomPrimitiveDataFloat(0, Gust.State.Ribbons[Ribbon].Head);
			Mesh->SetCustomPrimitiveDataFloat(1, WindGustRules::GetRibbonFade(Gust.State, Ribbon, Tuning));
		}
	}
}

double UWindGustComponent::GetGroundHeight(const FVector2D& InLocation, const FView& InView) const
{
	const auto* Tiles = GetWorld()->GetSubsystem<UTileWorldSubsystem>();
	if (Tiles && Tiles->HasTiles())
	{
		if (const auto* Tile = Tiles->FindTileAt(FVector(InLocation, 0.0)))
		{
			const auto& Layout = Tiles->GetLayout();
			return Layout.Origin.Z + Tile->Height * Layout.LevelHeight;
		}
	}
	return InView.Farmer.Z - WindGustComponentPrivate::FarmerHalfHeight;
}

void UWindGustComponent::TrySpawn(float InWind, const FVector2D& InDirection, const FView& InView)
{
	using namespace WindGustComponentPrivate;

	const auto Weights = WindGustRules::GetTierWeights(InWind, Tuning);
	const float Roll = Stream.GetFraction() * (Weights.Breeze + Weights.Windy + Weights.Storm);
	const auto Tier = Roll < Weights.Breeze ? EWindGustTier::Breeze
		: Roll < Weights.Breeze + Weights.Windy ? EWindGustTier::Windy : EWindGustTier::Storm;

	const auto& Designs = WindGustShapes::GetPool(Tier);
	TArray<FWindGustShape> Pool;
	for (int32 Index = 0; Index < Designs.Num(); ++Index) Pool.Add({ Index, Designs[Index].bRare });
	// Picked from a copy: a gust that finds no room must not use up its shape, or the one before it
	// could appear twice in a row.
	auto Bag = Bags[static_cast<int32>(Tier)];
	const int32 Picked = WindGustRules::PickShape(Bag, Pool, Stream, Tuning);
	if (!Designs.IsValidIndex(Picked)) return;
	const auto& Design = Designs[Picked];

	int32 AliveRibbons = 0;
	for (const auto& Gust : Live) AliveRibbons += Gust.Meshes.Num();
	if (!WindGustRules::CanSpawnGust(AliveRibbons, Design.Lines.Num(), Tuning)) return;

	const auto Variation = WindGustRules::RollVariation(Stream, Tuning);
	const auto Values = WindGustRules::GetWindValues(InWind, Tuning);

	// The lines in the gust's own plane, turned to the wind and centred.
	const FVector2D Downwind = InDirection.GetSafeNormal();
	const FVector2D Crosswind(-Downwind.Y, Downwind.X);
	TArray<TArray<FVector2D>> Lines;
	TArray<float> Lengths;
	FBox2D Bounds(ForceInit);
	for (const auto& Shape : Design.Lines)
	{
		auto Line = WindGustShapes::BuildLine(Shape, Variation, Variation.Size * Values.LengthScale);
		for (FVector2D& Point : Line.Points)
		{
			Point = Downwind * Point.X + Crosswind * Point.Y;
			Bounds += Point;
		}
		Lengths.Add(Line.Length);
		Lines.Add(MoveTemp(Line.Points));
	}
	for (auto& Line : Lines)
	{
		for (FVector2D& Point : Line) Point -= Bounds.GetCenter();
	}

	const double Feet = InView.Farmer.Z - FarmerHalfHeight;
	const double ViewDepth = InView.Camera.Z - (Feet + ViewHeight);
	if (ViewDepth <= 0.0) return;

	for (int32 Try = 0; Try < PlacementTries; ++Try)
	{
		const FVector2D Spot = FVector2D(InView.Farmer)
			+ InView.Right * (Stream.FRandRange(-SpreadAcross, SpreadAcross) * InView.HalfWidth)
			+ InView.Forward * (Stream.FRandRange(-SpreadNear, SpreadFar) * InView.HalfWidth);

		const FBox2D Area(Spot - Bounds.GetExtent() - FVector2D(GustGap), Spot + Bounds.GetExtent() + FVector2D(GustGap));
		if (Live.ContainsByPredicate([&Area](const FLiveGust& InGust) { return InGust.Area.Intersect(Area); })) continue;

		// Slides the gust along the camera's view to the height Z.
		double Z = 0.0;
		double Scale = 1.0;
		FVector2D Center;
		TArray<FVector> Points;
		const auto Place = [&](double InZ)
		{
			Z = FMath::Min(InZ, InView.Camera.Z - CameraClearance);
			Scale = (InView.Camera.Z - Z) / ViewDepth;
			Center = FVector2D(InView.Camera) + (Spot - FVector2D(InView.Camera)) * Scale;
			Points.Reset();
			for (const auto& Line : Lines)
			{
				for (const FVector2D& Point : Line) Points.Add(FVector(Center + Point * Scale, Z));
			}
		};

		// Over the highest ground under any part of it, and never lower than over the farmer's ground.
		Place(Feet + Height);
		double Ground = Feet;
		for (const FVector& Point : Points) Ground = FMath::Max(Ground, GetGroundHeight(FVector2D(Point), InView));
		Place(Ground + Height);
		if (Z - Ground < MinClearance) continue;
		if (!WindGustRules::AreSpotsAllowed(Points, InView.Camera, InView.Farmer, Tuning)) continue;

		Bags[static_cast<int32>(Tier)] = Bag;
		auto& Gust = Live.AddDefaulted_GetRef();
		Gust.State = WindGustRules::MakeGust(InWind, Lengths, Tuning);
		Gust.Area = Area;
		const float ExtraOpacity = Tier == EWindGustTier::Breeze ? BreezeExtraOpacity : 0.f;
		for (int32 Ribbon = 0; Ribbon < Lines.Num(); ++Ribbon)
		{
			const auto& Shape = Design.Lines[Ribbon];
			const int32 MeshIndex = TakeMesh();
			auto* Mesh = Meshes[MeshIndex].Get();
			BuildMesh(*Mesh, Shape, Lines[Ribbon], Values.WidthScale);
			Mesh->SetWorldLocation(FVector(Center, Z));
			Mesh->SetWorldScale3D(FVector(Scale));
			Mesh->SetCustomPrimitiveDataFloat(0, 0.f);
			Mesh->SetCustomPrimitiveDataFloat(1, 0.f);
			Mesh->SetCustomPrimitiveDataFloat(2, FMath::Min((Shape.Opacity + ExtraOpacity) * Values.OpacityScale, 1.f));
			Mesh->SetCustomPrimitiveDataFloat(3, WindGustShapes::GetRoughness(Tier));
			Mesh->SetCustomPrimitiveDataFloat(4, Shape.Split);
			Mesh->SetCustomPrimitiveDataFloat(5, Lengths[Ribbon]);
			Mesh->SetCustomPrimitiveDataFloat(6, Stream.FRandRange(0.f, UE_TWO_PI));
			Mesh->SetVisibility(true);
			Gust.Meshes.Add(MeshIndex);
		}
		return;
	}
}

int32 UWindGustComponent::TakeMesh()
{
	if (!FreeMeshes.IsEmpty()) return FreeMeshes.Pop();

	auto* Mesh = NewObject<UProceduralMeshComponent>(GetOwner(), NAME_None, RF_Transient);
	Mesh->SetupAttachment(GetOwner()->GetRootComponent());
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->RegisterComponent();
	Mesh->SetMaterial(0, LoadedMaterial);
	return Meshes.Add(Mesh);
}

void UWindGustComponent::Remove(int32 InIndex)
{
	for (const int32 MeshIndex : Live[InIndex].Meshes)
	{
		Meshes[MeshIndex]->SetVisibility(false);
		FreeMeshes.Add(MeshIndex);
	}
	Live.RemoveAt(InIndex);
}

void UWindGustComponent::Clear()
{
	for (int32 Index = Live.Num() - 1; Index >= 0; --Index) Remove(Index);
}
