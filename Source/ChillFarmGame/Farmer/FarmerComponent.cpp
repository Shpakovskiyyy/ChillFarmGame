#include "FarmerComponent.h"

#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmSaveGame.h"

#include "Engine/World.h"


namespace FarmerComponentPrivate
{
	const UCropType* ResolveCrop(const FSoftObjectPath& InPath)
	{
		if (InPath.IsNull()) return nullptr;
		UObject* Object = InPath.ResolveObject();
		if (!Object) Object = InPath.TryLoad();
		return Cast<UCropType>(Object);
	}
}


UFarmerComponent::UFarmerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Energy = MaxEnergy;
}

void UFarmerComponent::BeginPlay()
{
	Super::BeginPlay();

	RefillEnergy();
	if (Inventory.IsEmpty()) GiveStartingKit();

	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr)
	{
		DayCycle->OnDayStarted.AddUObject(this, &UFarmerComponent::HandleDayStarted);
	}
}

void UFarmerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr)
	{
		DayCycle->OnDayStarted.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

int32 UFarmerComponent::AddItem(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	return Inventory.Add(InKind, InCrop, InCount);
}

bool UFarmerComponent::RemoveItem(EItemKind InKind, const UCropType* InCrop, int32 InCount)
{
	const bool bRemoved = Inventory.Remove(InKind, InCrop, InCount);
	if (bRemoved) ValidateSelection();
	return bRemoved;
}

void UFarmerComponent::GiveStartingKit()
{
	Inventory.Add(EItemKind::Seed, GetStartingSeedCrop(), StartingSeedCount);
}

const UCropType* UFarmerComponent::GetStartingSeedCrop() const
{
	// The placeholder crop (the class defaults of UCropType) keeps the loop playable before any crop
	// asset exists.
	return StartingSeedCrop ? StartingSeedCrop.Get() : GetDefault<UCropType>();
}

TArray<FFarmToolSlot> UFarmerComponent::GetToolSlots() const
{
	TArray<FFarmToolSlot> Slots;
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Hand));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::Hoe));
	Slots.Add(FFarmToolSlot::MakeTool(EFarmTool::WateringCan));
	for (const UCropType* Crop : Inventory.GetSeedCrops()) Slots.Add(FFarmToolSlot::MakeSeeds(Crop));
	return Slots;
}

void UFarmerComponent::SelectSlot(const FFarmToolSlot& InSlot)
{
	Selected = InSlot;
	ValidateSelection();
}

void UFarmerComponent::ValidateSelection()
{
	if (Selected.Tool == EFarmTool::Seeds && !Inventory.Has(EItemKind::Seed, Selected.Seed))
	{
		Selected = FFarmToolSlot::MakeTool(EFarmTool::Hand);
	}
}

float UFarmerComponent::GetEnergyCost(TileFarming::EFarmAction InAction) const
{
	switch (InAction)
	{
		case TileFarming::EFarmAction::Till:    return TillCost;
		case TileFarming::EFarmAction::Water:   return WaterCost;
		case TileFarming::EFarmAction::Plant:   return PlantCost;
		case TileFarming::EFarmAction::Harvest: return HarvestCost;
		default:                                return 0.f;
	}
}

bool UFarmerComponent::SpendEnergy(TileFarming::EFarmAction InAction)
{
	const float Cost = GetEnergyCost(InAction);
	if (Energy < Cost) return false;
	Energy -= Cost;
	return true;
}

void UFarmerComponent::CaptureTo(FSavedFarmer& OutSaved) const
{
	OutSaved.Items.Reset();
	for (const FItemStack& Stack : Inventory.GetStacks())
	{
		if (!Stack.Crop || Stack.Count < 1) continue;

		FSavedItemStack& Saved = OutSaved.Items.AddDefaulted_GetRef();
		Saved.Kind = Stack.Kind;
		Saved.Crop = FSoftObjectPath(Stack.Crop.Get());
		Saved.Count = Stack.Count;
	}
	OutSaved.Energy = Energy;
	OutSaved.SelectedTool = Selected.Tool;
	OutSaved.SelectedSeed = Selected.Seed ? FSoftObjectPath(Selected.Seed.Get()) : FSoftObjectPath();
}

int32 UFarmerComponent::RestoreFrom(const FSavedFarmer& InSaved)
{
	using namespace FarmerComponentPrivate;

	Inventory.Reset();
	int32 Dropped = 0;
	for (const FSavedItemStack& Saved : InSaved.Items)
	{
		const UCropType* Crop = ResolveCrop(Saved.Crop);
		if (!Crop)
		{
			++Dropped;
			continue;
		}
		Inventory.Add(Saved.Kind, Crop, Saved.Count);
	}

	Energy = FMath::Clamp(InSaved.Energy, 0.f, MaxEnergy);

	Selected.Tool = InSaved.SelectedTool;
	Selected.Seed = InSaved.SelectedTool == EFarmTool::Seeds ? ResolveCrop(InSaved.SelectedSeed) : nullptr;
	ValidateSelection();
	return Dropped;
}

void UFarmerComponent::HandleDayStarted(int32 InDay)
{
	// A night's sleep. When the bed exists it does this; until then every morning does.
	RefillEnergy();
}
