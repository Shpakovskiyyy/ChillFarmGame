#include "FishingAbility.h"

#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmerComponent.h"
#include "FarmerTags.h"
#include "Fishing.h"
#include "FishingFloat.h"
#include "FishSize.h"
#include "FishType.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "TimerManager.h"


namespace FishingAbilityPrivate
{
	constexpr float StepSeconds = 0.1f;

	// Moving further than this counts as walking off.
	constexpr double WalkedOffDistance = 60.0;

	// Where the line leaves the rod, above the farmer's middle.
	const FVector RodTip(0.0, 0.0, 70.0);

	int32 GetBiteChance(const UWorld& InWorld)
	{
		const auto* DayCycle = InWorld.GetSubsystem<UDayCycleSubsystem>();
		const auto* Weather = InWorld.GetSubsystem<UWeatherSubsystem>();
		const auto Season = FarmCalendar::GetSeason(DayCycle ? DayCycle->GetDay() : 1);
		const auto Hour = FarmCalendar::ToClockHour(DayCycle ? DayCycle->GetTimeOfDay01() : 0.f);
		return Fishing::GetBiteChancePercent(Season, Hour, Weather && Weather->HasSeed() && Weather->GetNow().bRaining);
	}
}


UFishingAbility::UFishingAbility()
{
	SetAssetTags(FGameplayTagContainer(FarmerTags::Ability_Farm_Fish));
}

UFishingAbility* UFishingAbility::Find(const UFarmerComponent& InFarmer)
{
	auto* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InFarmer.GetOwner());
	const auto* Spec = AbilitySystem ? AbilitySystem->FindAbilitySpecFromClass(StaticClass()) : nullptr;
	return Spec ? Cast<UFishingAbility>(Spec->GetPrimaryInstance()) : nullptr;
}

float UFishingAbility::GetEnergyCost(const UFarmerComponent& InFarmer) const
{
	return InFarmer.GetEnergyCost(TileFarming::EFarmAction::Fish);
}

EFishingStart UFishingAbility::StartCast(const FIntPoint& InTile, TConstArrayView<const UFishType*> InFish)
{
	const auto* Info = GetCurrentActorInfo();
	const auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
	const auto* Farmer = FindFarmer(Info);
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (IsActive() || !Avatar || !Farmer || !TileWorld) return EFishingStart::Failed;

	const auto* Water = TileWorld->GetGrid().FindTile(InTile);
	if (!Water || Water->Type != ETileType::Water) return EFishingStart::NotWater;

	const auto* Shore = TileWorld->FindTileAt(Avatar->GetActorLocation());
	if (!Shore) return EFishingStart::Failed;

	Fish.Reset();
	Weights.Reset();
	for (const auto* Each : InFish)
	{
		const int32 Weight = Each ? Each->GetBiteWeight(Shore->Biome) : 0;
		if (Weight <= 0) continue;
		Fish.Add(Each);
		Weights.Add(Weight);
	}
	if (Fish.IsEmpty()) return EFishingStart::NoFish;
	if (!Farmer->CanAfford(TileFarming::EFarmAction::Fish)) return EFishingStart::TooTired;

	Target = InTile;
	return Info->AbilitySystemComponent->TryActivateAbility(GetCurrentAbilitySpecHandle()) ? EFishingStart::Cast : EFishingStart::Failed;
}

void UFishingAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	const auto* Avatar = ActorInfo->AvatarActor.Get();
	if (!Avatar || Fish.IsEmpty() || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	auto* World = GetWorld();
	const auto* DayCycle = World->GetSubsystem<UDayCycleSubsystem>();
	CastFrom = Avatar->GetActorLocation();
	CastDay = DayCycle ? DayCycle->GetDay() : 0;
	Line.Start();

	const auto* TileWorld = World->GetSubsystem<UTileWorldSubsystem>();
	const auto* Water = TileWorld->GetGrid().FindTile(Target);
	Float = World->SpawnActor<AFishingFloat>();
	if (Float.IsValid() && Water) Float->Place(CastFrom + FishingAbilityPrivate::RodTip, AFishingFloat::GetWaterPlace(TileWorld->GetGrid(), Target));

	World->GetTimerManager().SetTimer(Timer, this, &UFishingAbility::HandleTimer, FishingAbilityPrivate::StepSeconds, true);
}

void UFishingAbility::HandleTimer()
{
	if (HasLeft())
	{
		Finish();
		Tell({ EFishingNews::PulledIn });
		return;
	}
	Step(FishingAbilityPrivate::StepSeconds, FMath::FRand());
}

bool UFishingAbility::HasLeft() const
{
	const auto* Info = GetCurrentActorInfo();
	const auto* Avatar = Info->AvatarActor.Get();
	const auto* Farmer = FindFarmer(Info);
	if (!Avatar || !Farmer || Farmer->GetSelectedSlot().Tool != EFarmTool::Rod) return true;

	const auto* DayCycle = GetWorld()->GetSubsystem<UDayCycleSubsystem>();
	if (DayCycle && DayCycle->GetDay() != CastDay) return true;
	return FVector::DistSquared2D(Avatar->GetActorLocation(), CastFrom) > FMath::Square(FishingAbilityPrivate::WalkedOffDistance);
}

void UFishingAbility::Step(float InSeconds, float InRoll01)
{
	if (!IsActive()) return;

	const auto Before = Line.Phase;
	const auto bBite = Line.Advance(InSeconds, FishingAbilityPrivate::GetBiteChance(*GetWorld()), InRoll01);
	if (Float.IsValid()) Float->SetBiting(Line.Phase == EFishingPhase::Bite);
	if (bBite) Tell({ EFishingNews::Bite });
	if (Before == EFishingPhase::Bite && Line.Phase == EFishingPhase::Waiting) Tell({ EFishingNews::GotAway });
}

bool UFishingAbility::Press(float InFishRoll01, float InSizeRoll01)
{
	if (!IsActive()) return false;

	const auto bCaught = Line.Press() == EFishingPress::Caught;
	auto* Farmer = FindFarmer(GetCurrentActorInfo());
	const int32 Index = bCaught ? FishPicker::Pick(Weights, InFishRoll01) : INDEX_NONE;
	const UFishType* Caught = Fish.IsValidIndex(Index) ? Fish[Index].Get() : nullptr;
	Finish();
	if (!Caught || !Farmer)
	{
		Tell({ EFishingNews::PulledIn });
		return true;
	}

	FFishingNews News;
	News.Kind = EFishingNews::Caught;
	News.Fish = Caught;
	News.Cm = FishPicker::GetSize(Caught->MinCm, Caught->MaxCm, InSizeRoll01);
	News.bTrophy = FishSize::IsTrophy(News.Cm, Caught->MaxCm);
	News.bBiggest = Farmer->AddCatch(*Caught, News.Cm);
	News.bLevelUp = Farmer->AddXp(XpPerFish);
	Tell(News);
	return true;
}

void UFishingAbility::Finish()
{
	EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), false, false);
}

void UFishingAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	Line = FFishingCast();
	if (const auto* World = GetWorld()) World->GetTimerManager().ClearTimer(Timer);
	if (Float.IsValid()) Float->Destroy();
	Float.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
