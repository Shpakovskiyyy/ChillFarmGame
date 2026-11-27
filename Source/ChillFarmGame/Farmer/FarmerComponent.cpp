#include "FarmerComponent.h"

#include "CropType.h"
#include "DayCycleSubsystem.h"
#include "FarmSaveGame.h"

#include "Engine/World.h"


UFarmerComponent::UFarmerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Energy = MaxEnergy;
	Money = StartingMoney;
}

void UFarmerComponent::BeginPlay()
{
	Super::BeginPlay();

	RefillEnergy();
	if (Inventory.IsEmpty()) GiveStartingKit();

	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr)
	{
		DayCycle->OnNight.AddUObject(this, &UFarmerComponent::HandleNight);
	}
}

void UFarmerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr)
	{
		DayCycle->OnNight.RemoveAll(this);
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
	Money = StartingMoney;
}

bool UFarmerComponent::TrySpend(int32 InAmount)
{
	if (InAmount < 0 || Money < InAmount) return false;
	Money -= InAmount;
	return true;
}

void UFarmerComponent::RunNight(UShippingSubsystem* InShipping)
{
	LastNightPayout = InShipping ? InShipping->SellAll() : FShippingPayout();
	AddMoney(LastNightPayout.Total);
	RefillEnergy();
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
	FarmSave::SaveItems(Inventory, OutSaved.Items);
	OutSaved.Energy = Energy;
	OutSaved.Money = Money;
	OutSaved.SelectedTool = Selected.Tool;
	OutSaved.SelectedSeed = Selected.Seed ? FSoftObjectPath(Selected.Seed.Get()) : FSoftObjectPath();
}

int32 UFarmerComponent::RestoreFrom(const FSavedFarmer& InSaved)
{
	const int32 Dropped = FarmSave::LoadItems(InSaved.Items, Inventory);

	Energy = FMath::Clamp(InSaved.Energy, 0.f, MaxEnergy);
	// Saves from before money existed keep the starting money.
	if (InSaved.Money >= 0) Money = InSaved.Money;

	Selected.Tool = InSaved.SelectedTool;
	Selected.Seed = InSaved.SelectedTool == EFarmTool::Seeds ? FarmSave::ResolveCrop(InSaved.SelectedSeed) : nullptr;
	ValidateSelection();
	return Dropped;
}

void UFarmerComponent::HandleNight(int32 InDay)
{
	RunNight(GetWorld() ? GetWorld()->GetSubsystem<UShippingSubsystem>() : nullptr);
}
