#include "Bridge.h"

#include "BridgeSubsystem.h"
#include "CFGCollision.h"
#include "FarmModels.h"
#include "FarmStation.h"
#include "TerrainSettings.h"
#include "TileGrid.h"
#include "TileTerrain.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace BridgePrivate
{
	constexpr double DeckThickness = 12.0;
	// Just above the bank, so the ground does not show through. Less than a step.
	constexpr double DeckLift = 3.0;
	constexpr double RailHeight = 45.0;
	constexpr double RailThickness = 10.0;
	// The board models are made to lie this far apart.
	constexpr double PlankPitch = 25.0;
	// Boards on top of the plain deck, whose dark edge shows between them.
	constexpr double PlankLift = 2.0;
	const FLinearColor WoodColor(0.42f, 0.27f, 0.14f);
	const FLinearColor OldWoodColor(0.3f, 0.24f, 0.18f);
	const FLinearColor UnderPlanksColor(0.1f, 0.055f, 0.03f);

	// The ground in the middle of the two lanes of a bank.
	FVector GetBankMiddle(const FTileGrid& InGrid, const FIntPoint& InBank, const FIntPoint& InSide)
	{
		const auto& Layout = InGrid.GetLayout();
		const auto Level = InGrid.GetTile(InBank).Height;
		auto Middle = (Layout.TileCenter(InBank, Level) + Layout.TileCenter(InBank + InSide, Level)) * 0.5;
		if (UTerrainSettings::UseSmoothTerrain()) Middle.Z = TileTerrain::GetSurfaceZ(InGrid, GetDefault<UTerrainSettings>()->Shape, FVector2D(Middle));
		return Middle;
	}
}


ABridge::ABridge()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ABridge::AddPart(const TCHAR* InModel, const FVector& InLocation, const FVector& InScale, bool bInRepaired)
{
	auto* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(RootComponent);
	Part->SetStaticMesh(FarmModels::Find(InModel));
	Part->SetRelativeLocation(InLocation);
	Part->SetRelativeScale3D(InScale);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	Part->RegisterComponent();
	(bInRepaired ? WholeParts : BrokenParts).Add(Part);
}

UStaticMeshComponent* ABridge::AddPart(const FVector& InCentre, const FVector& InSize, const FLinearColor& InColor, bool bInRepaired)
{
	constexpr double CubeSize = 100.0;
	auto* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(RootComponent);
	Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Part->SetRelativeLocation(InCentre);
	Part->SetRelativeScale3D(InSize / CubeSize);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCanEverAffectNavigation(false);
	if (auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		auto* Material = UMaterialInstanceDynamic::Create(Parent, this);
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
		Part->SetMaterial(0, Material);
	}
	Part->RegisterComponent();
	(bInRepaired ? WholeParts : BrokenParts).Add(Part);
	return Part;
}

void ABridge::Build(const FBridgeSite& InSite, int32 InIndex, const FTileGrid& InGrid)
{
	using namespace BridgePrivate;

	Index = InIndex;
	const auto Near = GetBankMiddle(InGrid, InSite.First, InSite.GetSide());
	const auto Far = GetBankMiddle(InGrid, InSite.GetFarBank(), InSite.GetSide());
	const auto Span = Far - Near;
	// The actor's X runs along the deck, which also takes up what little the banks differ in height.
	SetActorLocationAndRotation((Near + Far) * 0.5, Span.Rotation());

	const auto TileSize = static_cast<double>(InGrid.GetLayout().TileSize);
	const auto Length = Span.Size();
	const auto Width = 2.0 * TileSize;
	const auto Middle = DeckLift - 0.5 * DeckThickness;
	const auto bModels = FarmModels::FindPath(TEXT("BridgePlank")) && FarmModels::FindPath(TEXT("BridgePlankOld"))
		&& FarmModels::FindPath(TEXT("BridgePost")) && FarmModels::FindPath(TEXT("BridgeRail"));
	AddPart(FVector(0.0, 0.0, Middle), FVector(Length, Width, DeckThickness), bModels ? UnderPlanksColor : WoodColor, true);
	if (bModels) AddModels(Length, TileSize);
	for (const double Side : { -1.0, 1.0 })
	{
		if (bModels) break;
		const auto Y = Side * 0.5 * (Width - RailThickness);
		AddPart(FVector(0.0, Y, DeckLift + RailHeight), FVector(Length - TileSize, RailThickness, RailThickness), WoodColor, true);
		// What is left of the old deck, and a post beside each end.
		const auto X = Side * 0.5 * (Length - TileSize);
		AddPart(FVector(X, 0.0, Middle), FVector(TileSize, Width, DeckThickness), OldWoodColor, false);
		for (const double Other : { -1.0, 1.0 })
		{
			const FVector Post(X, Other * 0.5 * (Width - RailThickness), DeckLift + 0.5 * RailHeight);
			AddPart(Post, FVector(RailThickness, RailThickness, RailHeight), WoodColor, true);
			AddPart(Post, FVector(RailThickness, RailThickness, RailHeight), OldWoodColor, false);
		}
	}

	for (const auto& Bank : { InSite.First, InSite.GetFarBank() })
	{
		auto Location = InGrid.GetLayout().TileCenter(Bank, InGrid.GetTile(Bank).Height);
		Location.Z = GetBankMiddle(InGrid, Bank, InSite.GetSide()).Z;
		const FTransform Transform(Location);
		auto* Sign = GetWorld()->SpawnActorDeferred<AFarmStation>(AFarmStation::StaticClass(), Transform);
		if (!Sign) continue;
		Sign->SetBridge(InIndex);
		Sign->FinishSpawning(Transform);
		Signs.Add(Sign);
	}

	if (auto* Bridges = GetWorld()->GetSubsystem<UBridgeSubsystem>()) Bridges->OnChanged.AddUObject(this, &ABridge::Update);
	Update();
}

void ABridge::AddModels(double InLength, double InTileSize)
{
	using namespace BridgePrivate;

	const auto Planks = FMath::Max(1, FMath::RoundToInt32(InLength / PlankPitch));
	const auto Pitch = InLength / Planks;
	const FVector PlankScale(Pitch / PlankPitch, 1.0, 1.0);
	for (int32 Plank = 0; Plank < Planks; ++Plank)
	{
		AddPart(TEXT("BridgePlank"), FVector((Plank + 0.5) * Pitch - 0.5 * InLength, 0.0, DeckLift + PlankLift), PlankScale, true);
	}

	// The posts stand inside the ends, where the rails begin.
	const auto PostX = 0.5 * (InLength - InTileSize);
	const auto SideY = InTileSize - RailThickness;
	for (const double Side : { -1.0, 1.0 })
	{
		AddPart(TEXT("BridgeRail"), FVector(0.0, Side * SideY, DeckLift + RailHeight), FVector((InLength - InTileSize) / 100.0, 1.0, 1.0), true);
		for (const double Other : { -1.0, 1.0 })
		{
			const FVector Post(Side * PostX, Other * SideY, DeckLift);
			AddPart(TEXT("BridgePost"), Post, FVector::OneVector, true);
			AddPart(TEXT("BridgePost"), Post, FVector::OneVector, false);
		}
		// What is left of the old deck: a tile at each end with one board gone.
		constexpr int32 OldPlanks = 4;
		constexpr int32 MissingPlank = 2;
		for (int32 Plank = 0; Plank < OldPlanks; ++Plank)
		{
			if (Plank == MissingPlank) continue;
			const auto X = Side * (0.5 * InLength - (Plank + 0.5) * InTileSize / OldPlanks);
			AddPart(TEXT("BridgePlankOld"), FVector(X, 0.0, DeckLift + PlankLift), FVector::OneVector, false);
		}
	}
}

void ABridge::Update()
{
	const auto* Bridges = GetWorld() ? GetWorld()->GetSubsystem<UBridgeSubsystem>() : nullptr;
	const auto bRepaired = Bridges && Bridges->IsRepaired(Index);
	for (auto& Part : WholeParts) Part->SetVisibility(bRepaired);
	for (auto& Part : BrokenParts) Part->SetVisibility(!bRepaired);
	for (auto& Sign : Signs)
	{
		if (!Sign) continue;
		Sign->SetActorHiddenInGame(bRepaired);
		Sign->SetActorEnableCollision(!bRepaired);
	}

	if (WholeParts.IsEmpty()) return;
	auto* Deck = WholeParts[0].Get();
	if (bRepaired)
	{
		// Ground to walk on and to click, like the terrain.
		Deck->SetCollisionProfileName(TEXT("BlockAll"));
		Deck->SetCollisionResponseToChannel(CFGCollision::Ground, ECR_Block);
	}
	else
	{
		Deck->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Deck->SetCanEverAffectNavigation(bRepaired);
}

void ABridge::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Bridges = GetWorld() ? GetWorld()->GetSubsystem<UBridgeSubsystem>() : nullptr) Bridges->OnChanged.RemoveAll(this);
	for (auto& Sign : Signs) if (Sign) Sign->Destroy();
	Signs.Reset();
	Super::EndPlay(EndPlayReason);
}
