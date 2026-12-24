#include "FarmerAbility.h"

#include "ChillFarmGameCharacter.h"
#include "Experience.h"
#include "FarmerComponent.h"
#include "FarmerTags.h"
#include "TileWorldSubsystem.h"
#include "WindSubsystem.h"

#include "AbilitySystemComponent.h"
#include "Engine/World.h"


namespace FarmerAbilityPrivate
{
	TSubclassOf<UFarmActionAbility> GetAbilityClass(TileFarming::EFarmAction InAction)
	{
		switch (InAction)
		{
			case TileFarming::EFarmAction::Till:    return UFarmActionAbility_Till::StaticClass();
			case TileFarming::EFarmAction::Water:   return UFarmActionAbility_Water::StaticClass();
			case TileFarming::EFarmAction::Plant:   return UFarmActionAbility_Plant::StaticClass();
			case TileFarming::EFarmAction::Harvest: return UFarmActionAbility_Harvest::StaticClass();
			case TileFarming::EFarmAction::Refill:  return UFarmActionAbility_Refill::StaticClass();
			case TileFarming::EFarmAction::ClearWeeds: return UFarmActionAbility_ClearWeeds::StaticClass();
			case TileFarming::EFarmAction::Chop:    return UFarmActionAbility_Chop::StaticClass();
			case TileFarming::EFarmAction::Mine:    return UFarmActionAbility_Mine::StaticClass();
			case TileFarming::EFarmAction::Fertilize: return UFarmActionAbility_Fertilize::StaticClass();
			case TileFarming::EFarmAction::DigUp:   return UFarmActionAbility_DigUp::StaticClass();
			case TileFarming::EFarmAction::Pick:    return UFarmActionAbility_Pick::StaticClass();
			case TileFarming::EFarmAction::ClearPests: return UFarmActionAbility_ClearPests::StaticClass();
			default:                                return nullptr;
		}
	}
}


UFarmerAbility::UFarmerAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	// One local player: nothing to predict.
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
}

bool UFarmerAbility::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	const auto* Farmer = FindFarmer(ActorInfo);
	return Farmer && Farmer->GetEnergy() >= GetEnergyCost(*Farmer);
}

void UFarmerAbility::ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	if (auto* Farmer = FindFarmer(ActorInfo)) Farmer->ChangeEnergy(-GetEnergyCost(*Farmer));
}

UFarmerComponent* UFarmerAbility::FindFarmer(const FGameplayAbilityActorInfo* InActorInfo)
{
	const auto* Owner = InActorInfo ? InActorInfo->OwnerActor.Get() : nullptr;
	return Owner ? Owner->FindComponentByClass<UFarmerComponent>() : nullptr;
}


void UFarmActionAbility::GiveAll(UAbilitySystemComponent& InAbilitySystem)
{
	using TileFarming::EFarmAction;
	for (const auto Each : { EFarmAction::Till, EFarmAction::Water, EFarmAction::Plant, EFarmAction::Harvest, EFarmAction::Refill, EFarmAction::ClearWeeds,
		EFarmAction::Chop, EFarmAction::Mine, EFarmAction::Fertilize, EFarmAction::DigUp, EFarmAction::Pick, EFarmAction::ClearPests })
	{
		const auto Class = FarmerAbilityPrivate::GetAbilityClass(Each);
		if (!InAbilitySystem.FindAbilitySpecFromClass(Class)) InAbilitySystem.GiveAbility(FGameplayAbilitySpec(Class));
	}
}

FFarmActionResult UFarmActionAbility::Run(UAbilitySystemComponent& InAbilitySystem, TileFarming::EFarmAction InAction, const FIntPoint& InTile, const FFarmToolSlot& InSlot,
	const FIntPoint& InFacing)
{
	const auto Class = FarmerAbilityPrivate::GetAbilityClass(InAction);
	const auto* Spec = Class ? InAbilitySystem.FindAbilitySpecFromClass(Class) : nullptr;
	if (!Spec) return FFarmActionResult();

	// The handle takes ownership.
	auto* Target = new FFarmActionTargetData();
	Target->Tile = InTile;
	Target->Slot = InSlot;
	Target->Facing = InFacing;

	FGameplayEventData Event;
	Event.TargetData = FGameplayAbilityTargetDataHandle(Target);

	const auto Handle = Spec->Handle;
	const auto& Tags = Class.GetDefaultObject()->GetAssetTags();
	if (!InAbilitySystem.TriggerAbilityFromGameplayEvent(Handle, InAbilitySystem.AbilityActorInfo.Get(), Tags.First(), &Event, InAbilitySystem)) return FFarmActionResult();

	// Triggering only says that the ability started. It is over by now and kept what it did.
	Spec = InAbilitySystem.FindAbilitySpecFromHandle(Handle);
	const auto* Ability = Spec ? Cast<UFarmActionAbility>(Spec->GetPrimaryInstance()) : nullptr;
	return Ability ? Ability->LastResult : FFarmActionResult();
}

void UFarmActionAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	LastResult = FFarmActionResult();

	auto* Farmer = FindFarmer(ActorInfo);
	const auto* Data = TriggerEventData ? TriggerEventData->TargetData.Get(0) : nullptr;
	if (!Farmer || !Data || Data->GetScriptStruct() != FFarmActionTargetData::StaticStruct())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	// The work first: energy, wear and water are only taken for work that was done. They cannot run out in
	// between, the cost was checked just before the ability started.
	const auto& Target = static_cast<const FFarmActionTargetData&>(*Data);
	const auto Result = FarmActions::Execute(*Farmer, Action, Target.Tile, Target.Slot, Target.Facing);
	if (!Result.bDone)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	LastResult = Result;
	CommitAbility(Handle, ActorInfo, ActivationInfo);
	LastResult.bLevelUp = Farmer->AddXp(GetXp(Result));

	if (auto* Character = Cast<AChillFarmGameCharacter>(ActorInfo->AvatarActor.Get())) Character->PlayFarmAction(Action);

	// The swing stirs the plants around the tile for a moment.
	const auto* World = Farmer->GetWorld();
	const auto* TileWorld = World->GetSubsystem<UTileWorldSubsystem>();
	const auto* Tile = TileWorld->GetGrid().FindTile(Target.Tile);
	auto* Wind = World->GetSubsystem<UWindSubsystem>();
	if (Wind && Tile) Wind->AddToolPuff(TileWorld->GetLayout().TileCenter(Target.Tile, Tile->Height));

	EndAbility(Handle, ActorInfo, ActivationInfo, false, false);
}

bool UFarmActionAbility::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	const auto* Farmer = FindFarmer(ActorInfo);
	return Farmer && Farmer->GetActionBlock(Action) == EFarmActionBlock::None;
}

void UFarmActionAbility::ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	Super::ApplyCost(Handle, ActorInfo, ActivationInfo);
	if (auto* Farmer = FindFarmer(ActorInfo)) Farmer->UseTool(Action, LastResult.Tiles);
}

int32 UFarmActionAbility::GetXp(const FFarmActionResult& InResult) const
{
	switch (Action)
	{
		case TileFarming::EFarmAction::Harvest: return Experience::XpPerHarvest;
		case TileFarming::EFarmAction::Refill:
		case TileFarming::EFarmAction::DigUp:   return 0;
		default:                                return Experience::XpPerTile * InResult.Tiles;
	}
}

float UFarmActionAbility::GetEnergyCost(const UFarmerComponent& InFarmer) const
{
	return InFarmer.GetEnergyCost(Action);
}

void UFarmActionAbility::SetAction(TileFarming::EFarmAction InAction, const FGameplayTag& InTag)
{
	Action = InAction;
	SetAssetTags(FGameplayTagContainer(InTag));
}


UFarmActionAbility_Till::UFarmActionAbility_Till()
{
	SetAction(TileFarming::EFarmAction::Till, FarmerTags::Ability_Farm_Till);
}

UFarmActionAbility_Water::UFarmActionAbility_Water()
{
	SetAction(TileFarming::EFarmAction::Water, FarmerTags::Ability_Farm_Water);
}

UFarmActionAbility_Plant::UFarmActionAbility_Plant()
{
	SetAction(TileFarming::EFarmAction::Plant, FarmerTags::Ability_Farm_Plant);
}

UFarmActionAbility_Harvest::UFarmActionAbility_Harvest()
{
	SetAction(TileFarming::EFarmAction::Harvest, FarmerTags::Ability_Farm_Harvest);
}

UFarmActionAbility_Refill::UFarmActionAbility_Refill()
{
	SetAction(TileFarming::EFarmAction::Refill, FarmerTags::Ability_Farm_Refill);
}

UFarmActionAbility_ClearWeeds::UFarmActionAbility_ClearWeeds()
{
	SetAction(TileFarming::EFarmAction::ClearWeeds, FarmerTags::Ability_Farm_ClearWeeds);
}

UFarmActionAbility_Chop::UFarmActionAbility_Chop()
{
	SetAction(TileFarming::EFarmAction::Chop, FarmerTags::Ability_Farm_Chop);
}

UFarmActionAbility_Fertilize::UFarmActionAbility_Fertilize()
{
	SetAction(TileFarming::EFarmAction::Fertilize, FarmerTags::Ability_Farm_Fertilize);
}

UFarmActionAbility_DigUp::UFarmActionAbility_DigUp()
{
	SetAction(TileFarming::EFarmAction::DigUp, FarmerTags::Ability_Farm_DigUp);
}

UFarmActionAbility_Pick::UFarmActionAbility_Pick()
{
	SetAction(TileFarming::EFarmAction::Pick, FarmerTags::Ability_Farm_Pick);
}

UFarmActionAbility_ClearPests::UFarmActionAbility_ClearPests()
{
	SetAction(TileFarming::EFarmAction::ClearPests, FarmerTags::Ability_Farm_ClearPests);
}

UFarmActionAbility_Mine::UFarmActionAbility_Mine()
{
	SetAction(TileFarming::EFarmAction::Mine, FarmerTags::Ability_Farm_Mine);
}
