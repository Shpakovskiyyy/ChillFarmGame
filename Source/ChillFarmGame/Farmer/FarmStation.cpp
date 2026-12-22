#include "FarmStation.h"

#include "AnimalSubsystem.h"
#include "AnimalWalk.h"
#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "Experience.h"
#include "HenhouseStation.h"
#include "ItemRules.h"
#include "ItemType.h"
#include "ShippingSubsystem.h"
#include "ToolUpgrade.h"
#include "WeatherSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "FarmStation"


namespace FarmStationPrivate
{
	FText Money(int32 InAmount)
	{
		return FText::Format(LOCTEXT("Money", "{0}g"), FText::AsNumber(InAmount));
	}

	TArray<FStationOption> ShippingBinOptions(const FStationContext& InContext)
	{
		TArray<FStationOption> Options;
		const auto* Farmer = InContext.Farmer;
		if (!Farmer) return Options;

		// "Ship all" first, so a tap empties the pockets into the bin.
		auto& All = Options.AddDefaulted_GetRef();
		All.Verb = EStationVerb::ShipAll;
		All.Label = LOCTEXT("ShipAll", "Ship all");
		for (const auto& Stack : Farmer->GetInventory().GetStacks())
		{
			const auto Key = Stack.GetKey();
			if (!ItemRules::CanShip(Key)) continue;

			// One choice per item, however many stacks of it there are. ShipAll's own entry has none.
			if (Options.ContainsByPredicate([&Key](const FStationOption& InOption) { return InOption.Crop == Key.Crop && InOption.Item == Key.Item; })) continue;

			const int32 Count = Farmer->GetInventory().Count(Key);
			const int32 Value = UShippingSubsystem::GetSellPrice(Key) * Count;
			if (ItemRules::ShipsWithAll(Key))
			{
				Options[0].Count += Count;
				Options[0].Money += Value;
			}

			auto& One = Options.AddDefaulted_GetRef();
			One.Verb = EStationVerb::Ship;
			One.Crop = Key.Crop;
			One.Item = Key.Item;
			One.Kind = Key.Kind;
			One.Count = Count;
			One.Money = Value;
			One.Label = ItemRules::GetName(Key);
			One.Detail = FText::Format(LOCTEXT("ShipDetail", "x{0}, {1}"), FText::AsNumber(Count), Money(Value));
			One.Description = FText::Format(LOCTEXT("ShipDesc", "Ship every {0}: paid overnight"), One.Label);
		}
		// The reference may have moved while stacks were added.
		auto& First = Options[0];
		First.bEnabled = First.Count > 0;
		First.Detail = First.bEnabled ? Money(First.Money) : FText::GetEmpty();
		First.Description = First.bEnabled ? LOCTEXT("ShipAllDesc", "Ship all your produce: paid overnight") : LOCTEXT("NothingToShip", "Nothing to ship: harvest something first");
		return Options;
	}

	TArray<FStationOption> SeedStallOptions(TConstArrayView<const UCropType*> InSeeds, const FStationContext& InContext)
	{
		TArray<FStationOption> Options;
		const auto* Farmer = InContext.Farmer;
		if (!Farmer) return Options;

		for (const auto* Crop : InSeeds)
		{
			if (!Crop) continue;
			for (const int32 Count : { 1, 5 })
			{
				auto& Option = Options.AddDefaulted_GetRef();
				Option.Verb = EStationVerb::Buy;
				Option.Crop = Crop;
				Option.Count = Count;
				Option.Money = FMath::Max(0, Crop->SeedPrice) * Count;
				Option.bEnabled = Farmer->GetMoney() >= Option.Money;
				Option.Label = FText::Format(LOCTEXT("BuyLabel", "{0} x{1}"), Crop->DisplayName, FText::AsNumber(Count));
				Option.Detail = Money(Option.Money);
				Option.Description = Option.bEnabled
					? FText::Format(LOCTEXT("BuyDesc", "Ripe in {0} watered days, sells for {1} each"), FText::AsNumber(Crop->GetDaysToRipe()), Money(Crop->SellPrice))
					: LOCTEXT("TooPoor", "Not enough money");
			}
		}
		return Options;
	}

	TArray<FStationOption> BedOptions(const FStationContext& InContext)
	{
		FStationOption Sleep;
		Sleep.Verb = EStationVerb::Sleep;
		Sleep.bEnabled = InContext.DayCycle != nullptr;
		Sleep.Label = LOCTEXT("Sleep", "Sleep");
		Sleep.Detail = InContext.DayCycle ? FText::Format(LOCTEXT("SleepDetail", "End day {0}"), FText::AsNumber(InContext.DayCycle->GetDay())) : FText::GetEmpty();
		Sleep.Description = LOCTEXT("SleepDesc", "Sells the bin, gives energy back and saves. After midnight it gives less");
		return { Sleep };
	}

	FStationOption UpgradeOption(const UFarmerComponent& InFarmer, EFarmTool InTool)
	{
		FStationOption Option;
		Option.Verb = EStationVerb::Upgrade;
		Option.Tool = InTool;
		Option.Money = InFarmer.GetUpgradeCost(InTool);
		Option.Label = InTool == EFarmTool::Hoe ? LOCTEXT("UpgradeHoe", "Better hoe") : LOCTEXT("UpgradeCan", "Better can");
		Option.bEnabled = Option.Money > 0 && InFarmer.GetMoney() >= Option.Money;
		if (Option.Money <= 0)
		{
			Option.Description = LOCTEXT("BestTool", "Already the best there is");
			return Option;
		}

		Option.Detail = Money(Option.Money);
		const auto Tiles = FText::AsNumber(ToolUpgrade::GetTileCount(InFarmer.GetToolLevel(InTool) + 1));
		Option.Description = !Option.bEnabled ? LOCTEXT("TooPoorToUpgrade", "Not enough money")
			: InTool == EFarmTool::Hoe ? FText::Format(LOCTEXT("UpgradeHoeDesc", "Tills {0} tiles at once"), Tiles)
			: FText::Format(LOCTEXT("UpgradeCanDesc", "Waters {0} tiles at once"), Tiles);
		return Option;
	}

	TArray<FStationOption> WorkbenchOptions(const FStationContext& InContext)
	{
		const auto* Farmer = InContext.Farmer;
		if (!Farmer) return {};

		// The repair first: a tap never buys an upgrade.
		FStationOption Repair;
		Repair.Verb = EStationVerb::Repair;
		Repair.Money = Farmer->GetHoeWear().RepairCost();
		Repair.Label = LOCTEXT("Repair", "Repair hoe");
		Repair.bEnabled = Repair.Money > 0 && Farmer->GetMoney() >= Repair.Money;
		Repair.Detail = Repair.Money > 0 ? Money(Repair.Money) : FText::GetEmpty();
		Repair.Description = Repair.Money <= 0 ? LOCTEXT("NothingToRepair", "The hoe is as good as new")
			: Repair.bEnabled ? LOCTEXT("RepairDesc", "Makes the hoe as good as new")
			: LOCTEXT("TooPoorToRepair", "Not enough money to repair the hoe");
		return { Repair, UpgradeOption(*Farmer, EFarmTool::Hoe), UpgradeOption(*Farmer, EFarmTool::WateringCan) };
	}
}


namespace FarmStations
{
	FText GetName(EFarmStationKind InKind)
	{
		switch (InKind)
		{
			case EFarmStationKind::ShippingBin: return LOCTEXT("ShippingBin", "Shipping bin");
			case EFarmStationKind::SeedStall:   return LOCTEXT("SeedStall", "Seed stall");
			case EFarmStationKind::Bed:         return LOCTEXT("Bed", "Bed");
			case EFarmStationKind::Workbench:   return LOCTEXT("Workbench", "Workbench");
			case EFarmStationKind::Henhouse:    return LOCTEXT("Henhouse", "Henhouse");
		}
		return FText::GetEmpty();
	}

	TArray<FStationOption> GetOptions(EFarmStationKind InKind, TConstArrayView<const UCropType*> InStallSeeds, const FStationContext& InContext)
	{
		using namespace FarmStationPrivate;
		switch (InKind)
		{
			case EFarmStationKind::ShippingBin: return ShippingBinOptions(InContext);
			case EFarmStationKind::SeedStall:   return SeedStallOptions(InStallSeeds, InContext);
			case EFarmStationKind::Bed:         return BedOptions(InContext);
			case EFarmStationKind::Workbench:   return WorkbenchOptions(InContext);
			case EFarmStationKind::Henhouse:    return HenhouseStation::GetOptions(InContext);
		}
		return {};
	}

	FTileDescription Describe(EFarmStationKind InKind, const FStationContext& InContext)
	{
		using namespace FarmStationPrivate;

		FTileDescription Description;
		Description.Title = GetName(InKind);
		const auto* Farmer = InContext.Farmer;
		switch (InKind)
		{
			case EFarmStationKind::ShippingBin:
			{
				const int32 Value = InContext.Shipping ? InContext.Shipping->GetBinValue() : 0;
				Description.Lines.Add(Value > 0
					? FText::Format(LOCTEXT("BinValue", "In the bin: {0}, paid out overnight"), Money(Value))
					: LOCTEXT("BinEmpty", "The bin is empty"));
				break;
			}
			case EFarmStationKind::SeedStall:
				break;
			case EFarmStationKind::Workbench:
				if (Farmer)
				{
					Description.Lines.Add(FText::Format(LOCTEXT("HoeWear", "Hoe {0} / {1}"),
						FText::AsNumber(Farmer->GetHoeWear().Durability), FText::AsNumber(Farmer->GetHoeWear().Max)));
				}
				break;
			case EFarmStationKind::Henhouse:
				HenhouseStation::Describe(InContext, Description);
				break;
			case EFarmStationKind::Bed:
				if (InContext.DayCycle) Description.Lines.Add(FText::Format(LOCTEXT("BedDay", "Day {0}"), FText::AsNumber(InContext.DayCycle->GetDay())));
				if (Farmer)
				{
					Description.Lines.Add(FText::Format(LOCTEXT("BedEnergy", "Energy {0} / {1}"),
						FText::AsNumber(FMath::FloorToInt32(Farmer->GetEnergy())), FText::AsNumber(FMath::FloorToInt32(Farmer->GetMaxEnergy()))));
				}
				if (Farmer)
				{
					const int32 XpLeft = Experience::XpToNext(Farmer->GetXp());
					const auto Level = FText::AsNumber(Farmer->GetLevel());
					Description.Lines.Add(XpLeft > 0
						? FText::Format(LOCTEXT("BedLevel", "Level {0}, {1} experience to the next"), Level, FText::AsNumber(XpLeft))
						: FText::Format(LOCTEXT("BedMaxLevel", "Level {0}"), Level));
				}
				// The forecast lives on the bed: it is what the farmer weighs before ending the day.
				if (InContext.Weather && InContext.Weather->HasSeed())
				{
					Description.Lines.Add(FText::Format(LOCTEXT("BedForecast", "Tomorrow: {0}"), WeatherRules::DescribeDay(InContext.Weather->GetTomorrow())));
				}
				break;
		}
		if (Farmer && InKind != EFarmStationKind::Bed) Description.Lines.Add(FText::Format(LOCTEXT("Wallet", "Money: {0}"), Money(Farmer->GetMoney())));
		return Description;
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		auto* Farmer = InContext.Farmer;
		if (!Farmer || !InOption.bEnabled) return false;

		switch (InOption.Verb)
		{
			case EStationVerb::ShipAll:
			{
				if (!InContext.Shipping) return false;
				auto bShipped = false;
				// A copy: shipping removes the stacks being walked.
				const auto Stacks = Farmer->GetInventory().GetStacks();
				for (const auto& Stack : Stacks)
				{
					if (!ItemRules::ShipsWithAll(Stack.GetKey())) continue;
					if (Farmer->RemoveItem(Stack.GetKey(), Stack.Count)) bShipped |= InContext.Shipping->Ship(Stack.GetKey(), Stack.Count);
				}
				return bShipped;
			}
			case EStationVerb::Ship:
			{
				const FItemKey Key = { InOption.Kind, InOption.Crop, InOption.Item };
				if (!InContext.Shipping || !ItemRules::CanShip(Key) || !Farmer->RemoveItem(Key, InOption.Count)) return false;
				return InContext.Shipping->Ship(Key, InOption.Count);
			}
			case EStationVerb::Buy:
			{
				if (!InOption.Crop || InOption.Count < 1 || !Farmer->TrySpend(InOption.Money)) return false;
				Farmer->AddItem(EItemKind::Seed, InOption.Crop, InOption.Count);
				return true;
			}
			case EStationVerb::Sleep:
			{
				if (!InContext.DayCycle) return false;
				InContext.DayCycle->StartNextDay();
				return true;
			}
			case EStationVerb::Repair:  return Farmer->RepairHoe();
			case EStationVerb::Upgrade: return Farmer->UpgradeTool(InOption.Tool);
			default:                    return HenhouseStation::Do(InOption, InContext);
		}
	}
}


AFarmStation::AFarmStation()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Top = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Top"));
	RootComponent = Root;
	Body->SetupAttachment(Root);
	Top->SetupAttachment(Root);

	// Small and fixed: the player walks around them, navigation is left alone.
	for (UStaticMeshComponent* Mesh : { Body.Get(), Top.Get() })
	{
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
}

void AFarmStation::SetKind(EFarmStationKind InKind)
{
	Kind = InKind;
	BuildLook();
}

void AFarmStation::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildLook();
}

void AFarmStation::BeginPlay()
{
	Super::BeginPlay();

	if (auto* Animals = GetWorld()->GetSubsystem<UAnimalSubsystem>(); Animals && Kind == EFarmStationKind::Henhouse)
	{
		// Building it, or loading a farm that has one, turns the sign into the house.
		Animals->OnChanged.AddUObject(this, &AFarmStation::UpdateHenhouse);
	}
	if (Kind != EFarmStationKind::SeedStall) return;

	TArray<FSoftObjectPath> Paths;
	for (const auto* Crop : GetStallSeeds()) Crop->GetAssetPaths(Paths);
	if (!Paths.IsEmpty()) SeedArtHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
}

bool AFarmStation::IsHenhouseBuilt() const
{
	const auto* Animals = GetWorld() ? GetWorld()->GetSubsystem<UAnimalSubsystem>() : nullptr;
	return Animals && Animals->GetYard().bBuilt;
}

void AFarmStation::UpdateHenhouse()
{
	if (bShowsHenhouse != IsHenhouseBuilt()) BuildLook();
}

TArray<const UCropType*> AFarmStation::GetStallSeeds() const
{
	TArray<const UCropType*> Seeds;
	for (const UCropType* Crop : StallSeeds) if (Crop) Seeds.Add(Crop);
	if (Seeds.IsEmpty()) Seeds.Add(GetDefault<UCropType>());
	return Seeds;
}

FStationContext AFarmStation::MakeContext(UFarmerComponent* InFarmer) const
{
	FStationContext Context;
	Context.Farmer = InFarmer;
	Context.Shipping = GetWorld() ? GetWorld()->GetSubsystem<UShippingSubsystem>() : nullptr;
	Context.DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	Context.Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	Context.Animals = GetWorld() ? GetWorld()->GetSubsystem<UAnimalSubsystem>() : nullptr;
	return Context;
}

void AFarmStation::BuildLook()
{
	// Placeholder shapes: the actor stands on the top of its tile, one tile (100 units) wide.
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	auto* ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto Shape = [this, ShapeMaterial](UStaticMeshComponent* InMesh, UStaticMesh* InShape, const FVector& InLocation, const FVector& InScale, const FLinearColor& InColor)
	{
		InMesh->SetStaticMesh(InShape);
		InMesh->SetRelativeLocation(InLocation);
		InMesh->SetRelativeScale3D(InScale);
		if (!ShapeMaterial) return;
		auto* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
		Material->SetVectorParameterValue(TEXT("Color"), InColor);
		InMesh->SetMaterial(0, Material);
	};

	// Both shapes hang off the root, so locations are in actor space (Z up from the tile's top). The
	// engine cube and cone are 100 units with their pivot in the middle.
	switch (Kind)
	{
		case EFarmStationKind::ShippingBin:
			Shape(Body, Cube, FVector(0.0, 0.0, 30.0), FVector(0.7, 0.7, 0.6), FLinearColor(0.45f, 0.28f, 0.12f));
			Shape(Top, Cube, FVector(0.0, 0.0, 64.0), FVector(0.76, 0.76, 0.1), FLinearColor(0.28f, 0.17f, 0.07f));
			break;
		case EFarmStationKind::SeedStall:
			Shape(Body, Cube, FVector(0.0, 0.0, 25.0), FVector(0.8, 0.6, 0.5), FLinearColor(0.62f, 0.42f, 0.2f));
			Shape(Top, Cone, FVector(0.0, 0.0, 100.0), FVector(1.0, 0.95, 0.5), FLinearColor(0.8f, 0.3f, 0.22f));
			break;
		case EFarmStationKind::Bed:
			Shape(Body, Cube, FVector(0.0, 0.0, 12.5), FVector(0.9, 0.6, 0.25), FLinearColor(0.25f, 0.42f, 0.72f));
			Shape(Top, Cube, FVector(29.0, 0.0, 28.0), FVector(0.22, 0.45, 0.1), FLinearColor(0.95f, 0.93f, 0.88f));
			break;
		case EFarmStationKind::Workbench:
			Shape(Body, Cube, FVector(0.0, 0.0, 27.5), FVector(0.8, 0.5, 0.55), FLinearColor(0.5f, 0.36f, 0.2f));
			Shape(Top, Cube, FVector(0.0, 0.0, 60.0), FVector(0.95, 0.65, 0.1), FLinearColor(0.35f, 0.37f, 0.4f));
			break;
		case EFarmStationKind::Henhouse:
			bShowsHenhouse = IsHenhouseBuilt();
			if (bShowsHenhouse)
			{
				// The actor stands on the middle of the front row; the house covers the whole lot.
				constexpr auto Back = -50.0 * (HenhouseLot::Depth - 1);
				Shape(Body, Cube, FVector(0.0, Back, 60.0), FVector(2.6, 1.5, 1.2), FLinearColor(0.6f, 0.2f, 0.14f));
				Shape(Top, Cone, FVector(0.0, Back, 165.0), FVector(3.0, 2.0, 0.9), FLinearColor(0.3f, 0.19f, 0.1f));
				break;
			}
			Shape(Body, Cube, FVector(0.0, 0.0, 35.0), FVector(0.1, 0.1, 0.7), FLinearColor(0.45f, 0.28f, 0.12f));
			Shape(Top, Cube, FVector(0.0, 0.0, 85.0), FVector(0.9, 0.1, 0.5), FLinearColor(0.75f, 0.58f, 0.34f));
			break;
	}
}

#undef LOCTEXT_NAMESPACE
