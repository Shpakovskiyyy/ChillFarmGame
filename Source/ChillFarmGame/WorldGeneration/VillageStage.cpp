#include "VillageStage.h"

#include "BackNoteComponent.h"
#include "ChillFarmGameCharacter.h"
#include "ChillFarmGamePlayerController.h"
#include "DayCycleSubsystem.h"
#include "FarmCalendar.h"
#include "FarmerComponent.h"
#include "FarmStation.h"
#include "FishingAbility.h"
#include "TerrainSettings.h"
#include "TileTerrain.h"
#include "TileWorldSubsystem.h"
#include "Village.h"
#include "VillageLifeSubsystem.h"
#include "VillageStation.h"
#include "VillageWalk.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UnrealClient.h"


DEFINE_LOG_CATEGORY_STATIC(LogCFGHappening, Log, All);

namespace VillageStagePrivate
{
	constexpr float TickSeconds = 0.05f;
	constexpr float ChoiceSeconds = 1.f;
	// From the well. A bit more than the village itself.
	constexpr double VillageRadius = 6500.0;
	// Hoeing or turning round does not count as walking on.
	constexpr double SpotRadius = 80.0;
	// Of the usual walking speed.
	constexpr double RunShare = 1.15;
	// A way is looked up again when what it leads to has moved so far.
	constexpr double MovedDistance = 60.0;

	constexpr double BesideFarmer = 130.0;
	constexpr double BehindFarmer = 72.0;
	constexpr double RoundFarmer = 115.0;
	constexpr double BesideRole = 120.0;
	constexpr double BesideProp = 55.0;
	constexpr double PastDistance = 700.0;
	constexpr double AwayDistance = 900.0;
	constexpr double WellRadius = 200.0;
	// Those who are brought home wait for the farmer.
	constexpr double EscortDistance = 600.0;

	constexpr double KickSpeed = 420.0;
	constexpr double KickRoom = 150.0;
	constexpr float StumbleLength = 0.5f;
	constexpr double StumbleDegrees = 24.0;

	constexpr double BlowDistance = 420.0;
	constexpr double BlowHeight = 110.0;
	constexpr float BlowSeconds = 1.1f;

#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<bool> CVarShots(TEXT("CFG.Village.EventShots"), false, TEXT("Takes a screenshot at every step of a village event, with the words on it."));
#endif

	FVector2D Turn(const FVector2D& InDirection, double InDegrees)
	{
		return InDirection.GetRotated(InDegrees);
	}

	// One basic shape of a stand-in.
	struct FPropShape
	{
		const TCHAR* Mesh = TEXT("");
		FVector Place = FVector::ZeroVector;
		// In centimetres.
		FVector Size = FVector::OneVector;
		FLinearColor Color = FLinearColor::White;
	};

	TArray<FPropShape> GetShapes(EHappeningProp InKind)
	{
		const auto* Ball = TEXT("/Engine/BasicShapes/Sphere.Sphere");
		const auto* Disc = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
		const FLinearColor Straw(0.62f, 0.44f, 0.16f);
		const FLinearColor Leather(0.23f, 0.09f, 0.03f);
		switch (InKind)
		{
			case EHappeningProp::Hat:
				return { { Disc, FVector(0.0, 0.0, 3.0), FVector(52.0, 52.0, 3.0), Straw }, { Disc, FVector(0.0, 0.0, 11.0), FVector(28.0, 28.0, 16.0), Straw },
					{ Disc, FVector(0.0, 0.0, 6.5), FVector(29.0, 29.0, 4.0), FLinearColor(0.3f, 0.04f, 0.04f) } };
			case EHappeningProp::Purse:
				return { { Ball, FVector(0.0, 0.0, 11.0), FVector(28.0, 24.0, 22.0), Leather }, { Disc, FVector(0.0, 0.0, 23.0), FVector(9.0, 9.0, 7.0), Leather },
					{ Disc, FVector(0.0, 0.0, 21.0), FVector(11.0, 11.0, 2.0), Straw } };
			case EHappeningProp::Flower:
				return { { Disc, FVector(0.0, 0.0, 14.0), FVector(2.5, 2.5, 28.0), FLinearColor(0.1f, 0.3f, 0.06f) }, { Ball, FVector(0.0, 0.0, 29.0), FVector(17.0, 17.0, 6.0), FLinearColor(0.75f, 0.2f, 0.32f) },
					{ Ball, FVector(0.0, 0.0, 31.5), FVector(6.0, 6.0, 5.0), Straw } };
			default: return {};
		}
	}
}


UVillageStage::UVillageStage()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = VillageStagePrivate::TickSeconds;
}

void UVillageStage::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	auto* Life = GetLife();
	if (!Life || GetVillage().GetVillagerCount() == 0) return;

	const int32 Day = GetDay();
	// The note follows from what is saved, so it is there after a load and gone after the night.
	if (auto* Character = GetCharacter()) UBackNoteComponent::Show(*Character, Life->GetLife().Happenings.FindMark(EVillageMark::Note, Day) != nullptr);
	if (Prop.Kind != EHappeningProp::None && PropDay != Day) RemoveProp();

	WatchFarmer(DeltaTime);
	TurnBody(DeltaTime);
	MoveProp(DeltaTime);

	if (!Run.IsRunning())
	{
		if (const auto Taken = Life->ConsumeTakenOffer(); Taken.IsSet() && StandingOffers.IsValidIndex(Taken.GetValue()))
		{
			const auto Offer = StandingOffers[Taken.GetValue()];
			Begin(*Offer.Happening, Offer.Cast);
			return;
		}
		SecondsToChoice -= DeltaTime;
		if (SecondsToChoice > 0.f) return;
		SecondsToChoice = VillageStagePrivate::ChoiceSeconds;
		const auto View = MakeStartView();
		// An open wheel keeps the offers it was opened with.
		if (View.bBusy) return;
		UpdateStandingOffers();
		if (!View.Farmer.IsSet()) return;
		TArray<int32> Cast;
		const auto* Next = VillageHappenings::Choose(GetVillage().GetFolk(), Life->GetLife().Happenings, View, GetVillage().GetPlanSeed(), Cast);
		if (Next) Begin(*Next, MoveTemp(Cast));
		return;
	}

	if (const auto Taken = Life->ConsumeTakenOffer(); Taken.IsSet()) Run.Answer(Taken.GetValue(), GetVillage().GetFolk());
	const auto View = MakeView();
	Run.Advance(DeltaTime, View, GetVillage().GetFolk());
	const auto bNewStep = Run.GetStep() && Run.GetStep() != Step;
	for (const auto& Effect : Run.TakeEffects()) DoEffect(Effect);
	if (!Run.IsRunning())
	{
		Finish();
		return;
	}
	// What the step has just done counts: a hat that flies on is not where it lay.
	GiveOrders(bNewStep ? MakeView() : View);
	UpdateOffers();

#if !UE_BUILD_SHIPPING
	if (bNewStep && VillageStagePrivate::CVarShots.GetValueOnGameThread())
	{
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Event_%s_%s"), Run.GetHappening()->Id, Run.GetStep()->Id), true, true);
	}
#endif
	if (bNewStep) UE_LOG(LogCFGHappening, Log, TEXT("%s: %s"), Run.GetHappening()->Id, Run.GetStep()->Id);
}

void UVillageStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Without a record: the world is going.
	if (auto* Life = GetLife()) Life->SetOffers({});
	Run = FHappeningRun();
	Super::EndPlay(EndPlayReason);
}

AVillage& UVillageStage::GetVillage() const
{
	return *CastChecked<AVillage>(GetOwner());
}

AChillFarmGamePlayerController* UVillageStage::GetController() const
{
	return GetWorld() ? Cast<AChillFarmGamePlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr;
}

AChillFarmGameCharacter* UVillageStage::GetCharacter() const
{
	const auto* Controller = GetController();
	return Controller ? Cast<AChillFarmGameCharacter>(Controller->GetPawn()) : nullptr;
}

UVillageLifeSubsystem* UVillageStage::GetLife() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<UVillageLifeSubsystem>() : nullptr;
}

int32 UVillageStage::GetDay() const
{
	const auto* DayCycle = GetWorld()->GetSubsystem<UDayCycleSubsystem>();
	return DayCycle ? DayCycle->GetDay() : 1;
}

FHappeningView UVillageStage::MakeView() const
{
	const auto& Village = GetVillage();
	const auto& Layout = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetLayout();
	const auto* DayCycle = GetWorld()->GetSubsystem<UDayCycleSubsystem>();

	FHappeningView View;
	View.Day = GetDay();
	View.Hour = DayCycle ? FarmCalendar::ToClockHour(DayCycle->GetTimeOfDay01()) : View.Hour;
	View.Well = FVector2D(Layout.TileCenter(Village.GetPlan().Centre));
	if (Prop.Kind != EHappeningProp::None && Prop.FlySeconds <= 0.f) View.Prop = Prop.Place;

	const auto* Controller = GetController();
	const auto* Character = GetCharacter();
	if (Character && Controller->GetFarmer())
	{
		const FVector2D Place(Character->GetActorLocation());
		if (FVector2D::Distance(Place, View.Well) < VillageStagePrivate::VillageRadius) View.Farmer = Place;
		const auto* Rod = UFishingAbility::Find(*Controller->GetFarmer());
		View.bBusy = Controller->IsInMenu() || (Rod && Rod->IsActive());
		const auto UsualSpeed = Character->GetClass()->GetDefaultObject<AChillFarmGameCharacter>()->GetCharacterMovement()->MaxWalkSpeed;
		View.bRunning = Character->GetVelocity().Size2D() > UsualSpeed * VillageStagePrivate::RunShare;
	}
	View.StillSeconds = StillSeconds;
	View.QuietSeconds = QuietSeconds;

	const auto* Life = GetLife();
	for (int32 Villager = 0; Villager < Village.GetVillagerCount(); ++Villager)
	{
		auto& Person = View.Villagers.AddDefaulted_GetRef();
		Person.Place = Village.GetLocationOf(Villager);
		Person.bOutside = Village.IsOutside(Villager);
		Person.bFree = Village.CanAct(Villager);
		Person.Hearts = Life ? Life->GetLife().GetHearts(Villager) : 0;
		const int32 Role = Run.GetCast().Find(Villager);
		// Tasks of the step before say nothing about this one: an answer of the farmer has just begun it.
		Person.bThere = Step == Run.GetStep() && Tasks.IsValidIndex(Role) && Tasks[Role].bSent && !Village.IsUnderWay(Villager);
	}
	return View;
}

FHappeningView UVillageStage::MakeStartView() const
{
	auto View = MakeView();
	const auto* Controller = GetController();
	const auto* Person = GetVillage().GetPerson(0);
	if (Person && Controller) View.Sky = VillageStation::GetSky(Person->MakeContext(Controller->GetFarmer()));
	View.CanWalkUp = [this](int32 InVillager) { return CanWalkUp(InVillager); };
	return View;
}

bool UVillageStage::CanWalkUp(int32 InVillager) const
{
	const auto* Character = GetCharacter();
	if (!Character) return false;

	const auto& Layout = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetLayout();
	const auto From = Layout.WorldToTile(FVector(GetVillage().GetLocationOf(InVillager), 0.0));
	const auto To = Layout.WorldToTile(Character->GetActorLocation());
	auto& Way = Ways.FindOrAdd(InVillager);
	if (Way.From != From || Way.To != To) Way = { From, To, GetVillage().IsNearOnFoot(InVillager, To) };
	return Way.bNear;
}

void UVillageStage::WatchFarmer(float InSeconds)
{
	const auto* Character = GetCharacter();
	const FVector2D Place = Character ? FVector2D(Character->GetActorLocation()) : FVector2D::ZeroVector;
	StillSeconds += InSeconds;
	if (FVector2D::Distance(Place, Spot) > VillageStagePrivate::SpotRadius)
	{
		Spot = Place;
		StillSeconds = 0.f;
	}

	const auto bNear = Character && FVector2D::Distance(Place, FVector2D(GetVillage().GetActorLocation())) < VillageStagePrivate::VillageRadius;
	QuietSeconds = bNear && !Run.IsRunning() ? QuietSeconds + InSeconds : 0.f;
}

EHappeningBlock UVillageStage::WhyNot(const FHappening& InHappening, bool bInAnyway, TArray<int32>& OutCast) const
{
	const auto* Life = GetLife();
	if (!Life) return EHappeningBlock::FarmerAway;
	return VillageHappenings::WhyNot(InHappening, GetVillage().GetFolk(), Life->GetLife().Happenings, MakeStartView(), GetVillage().GetPlanSeed(), bInAnyway, OutCast);
}

void UVillageStage::Begin(const FHappening& InHappening, TArray<int32> InCast)
{
	StopScene();
	const auto& Happenings = GetLife()->GetLife().Happenings;
	const int32 Seed = static_cast<int32>(HashCombine(HashCombine(GetTypeHash(GetVillage().GetPlanSeed()), GetTypeHash(GetDay())), GetTypeHash(Happenings.Records.Num())));
	FString Names;
	for (const int32 Villager : InCast) Names += FString::Printf(TEXT(" %d"), Villager);
	UE_LOG(LogCFGHappening, Log, TEXT("%s begins with%s"), InHappening.Id, *Names);

	Tasks.Reset();
	Tasks.SetNum(InCast.Num());
	Step = nullptr;
	// One thing on the ground at a time.
	RemoveProp();
	GetLife()->ConsumeTakenOffer();
	const int32 Theme = VillageHappenings::PickTheme(InHappening, Happenings, GetVillage().GetPlanSeed());
	Run.Start(InHappening, MoveTemp(InCast), Theme, Seed, VillageHappenings::GetSaid(Happenings));
}

void UVillageStage::StopScene()
{
	if (!Run.IsRunning()) return;
	Run.Stop();
	Finish();
}

void UVillageStage::Finish()
{
	auto Record = Run.MakeRecord(GetDay());
	UE_LOG(LogCFGHappening, Log, TEXT("%s is over: %s"), Run.GetHappening()->Id, *Record.Ending.ToString());
	for (const int32 Villager : Run.GetCast()) GetVillage().Release(Villager);
	if (!Run.GetHappening()->bPropStays) RemoveProp();
	auto* Life = GetLife();
	Life->SetOffers({});
	Life->Change().Happenings.Record(MoveTemp(Record));
	Step = nullptr;
	Tasks.Reset();
	QuietSeconds = 0.f;
}

void UVillageStage::UpdateOffers()
{
	TArray<FVillageOffer> Offers;
	const auto& Folk = GetVillage().GetFolk();
	for (const auto& Offer : Run.GetStep()->Offers)
	{
		const auto Cast = Run.GetCast();
		const int32 Villager = Cast.IsValidIndex(Offer.Role) ? Cast[Offer.Role] : INDEX_NONE;
		Offers.Add({ Villager, VillageHappenings::Format(Offer.Label, Folk, Cast, Villager), VillageHappenings::Format(Offer.Description, Folk, Cast, Villager) });
	}
	GetLife()->SetOffers(MoveTemp(Offers));
}

void UVillageStage::UpdateStandingOffers()
{
	StandingOffers.Reset();
	TArray<FVillageOffer> Offers;
	const auto& Folk = GetVillage().GetFolk();
	const auto* Controller = GetController();
	const int32 Money = Controller && Controller->GetFarmer() ? Controller->GetFarmer()->GetMoney() : 0;
	for (const auto& Happening : VillageHappenings::GetBook())
	{
		if (Happening.Offer.IsEmpty()) continue;
		TArray<int32> Cast;
		if (WhyNot(Happening, true, Cast) != EHappeningBlock::None) continue;
		Offers.Add({ Cast[0], VillageHappenings::Format(Happening.Offer, Folk, Cast, Cast[0]), VillageHappenings::Format(Happening.OfferDescription, Folk, Cast, Cast[0]),
			Money >= Happening.OfferCoins });
		StandingOffers.Add({ &Happening, MoveTemp(Cast) });
	}
	GetLife()->SetOffers(MoveTemp(Offers));
}

void UVillageStage::DoEffect(const FHappeningEffect& InEffect)
{
	const auto Cast = Run.GetCast();
	const int32 Villager = Cast.IsValidIndex(InEffect.Role) ? Cast[InEffect.Role] : INDEX_NONE;
	if (Villager == INDEX_NONE) return;

	auto& Life = GetLife()->Change();
	const auto* Controller = GetController();
	switch (InEffect.Kind)
	{
		case EHappeningEffect::SetMark:    Life.Happenings.SetMark(InEffect.Mark, Villager, GetDay()); break;
		case EHappeningEffect::ClearMark:  Life.Happenings.ClearMark(InEffect.Mark); break;
		case EHappeningEffect::Amend:      Life.Happenings.Amend(FName(InEffect.Happening), FName(InEffect.Ending)); break;
		case EHappeningEffect::KickFarmer: KickFarmer(Villager); break;
		case EHappeningEffect::Nudge:      GetVillage().Nudge(Villager); break;
		case EHappeningEffect::DropProp:   DropProp(InEffect.Prop, GetVillage().GetLocationOf(Villager)); break;
		case EHappeningEffect::BlowProp:   BlowProp(Villager); break;
		case EHappeningEffect::TakeProp:   RemoveProp(); break;
		case EHappeningEffect::Hearts:     Life.AddFriendPoints(Villager, InEffect.Amount); break;
		case EHappeningEffect::Coins:      MoveCoins(InEffect.Amount); break;
		case EHappeningEffect::Tell:       if (Controller) Controller->ShowMessage(VillageHappenings::Format(InEffect.Text, GetVillage().GetFolk(), Cast, Villager)); break;
	}
}

void UVillageStage::MoveCoins(int32 InAmount) const
{
	const auto* Controller = GetController();
	auto* Farmer = Controller ? Controller->GetFarmer() : nullptr;
	if (!Farmer) return;
	if (InAmount < 0) Farmer->TrySpend(-InAmount);
	else Farmer->AddMoney(InAmount);
}


/* Where everybody goes */

void UVillageStage::GiveOrders(const FHappeningView& InView)
{
	auto& Village = GetVillage();
	if (Step != Run.GetStep())
	{
		Step = Run.GetStep();
		// Whoever has no act in this step goes on with the last one.
		for (const auto& Act : Step->Acts) if (Tasks.IsValidIndex(Act.Role)) Tasks[Act.Role] = FActorTask();
	}

	for (const int32 Villager : Run.GetCast())
	{
		const auto& Act = *Run.FindAct(Villager);
		auto& Task = Tasks[Run.GetCast().Find(Villager)];
		if (Act.Move == EHappeningMove::OwnWay)
		{
			if (!Task.bSent) Village.Release(Villager);
			Task.bSent = true;
			continue;
		}

		const auto& Place = InView.Villagers[Villager].Place;
		const auto FarmerDistance = InView.Farmer.IsSet() ? FVector2D::Distance(InView.Farmer.GetValue(), Place) : MAX_dbl;
		const auto bWaits = Act.Move == EHappeningMove::HomeWithFarmer && FarmerDistance > VillageStagePrivate::EscortDistance;
		if (Act.Move == EHappeningMove::Stay || bWaits)
		{
			if (!Task.bSent || Village.IsUnderWay(Villager)) Village.Hold(Villager);
			// Not there yet, only waiting.
			Task.bSent = !bWaits;
			Task.Anchor.Reset();
		}
		else if (const auto Anchor = GetAnchor(Act, InView); Anchor.IsSet())
		{
			const auto bMoved = !Task.Anchor.IsSet() || FVector2D::Distance(Task.Anchor.GetValue(), Anchor.GetValue()) > VillageStagePrivate::MovedDistance;
			if (bMoved)
			{
				Task.Anchor = Anchor;
				Task.bSent = Send(Villager, Act, Anchor.GetValue(), InView);
				if (!Task.bSent) Village.Hold(Villager);
			}
		}

		auto Look = InView.Farmer;
		if (Act.Look == EHappeningLook::Well || (Act.Look == EHappeningLook::Auto && Act.Move == EHappeningMove::ToWell)) Look = InView.Well;
		if (Act.Look == EHappeningLook::Prop || (Act.Look == EHappeningLook::Auto && Act.Move == EHappeningMove::ToProp)) Look = Prop.Place;
		if (Act.Look == EHappeningLook::Auto && Run.GetCast().IsValidIndex(Act.Target)) Look = InView.Villagers[Run.GetCast()[Act.Target]].Place;
		if (Look.IsSet()) Village.LookTo(Villager, Look.GetValue());
	}
}

TOptional<FVector2D> UVillageStage::GetAnchor(const FHappeningAct& InAct, const FHappeningView& InView) const
{
	const auto Cast = Run.GetCast();
	const auto& Task = Tasks[InAct.Role];
	switch (InAct.Move)
	{
		case EHappeningMove::ToFarmer: return InView.Farmer;
		case EHappeningMove::BehindFarmer:
		{
			const auto* Character = GetCharacter();
			if (!Character || !InView.Farmer.IsSet()) return {};
			return InView.Farmer.GetValue() - FVector2D(Character->GetActorForwardVector()).GetSafeNormal() * VillageStagePrivate::BehindFarmer;
		}
		// Chosen once: the farmer may walk on.
		case EHappeningMove::PastFarmer:
		case EHappeningMove::AwayFromFarmer: return Task.Anchor.IsSet() ? Task.Anchor : InView.Farmer;
		case EHappeningMove::ToRole: return Cast.IsValidIndex(InAct.Target) ? InView.Villagers[Cast[InAct.Target]].Place : TOptional<FVector2D>();
		case EHappeningMove::ToWell: return InView.Well;
		case EHappeningMove::ToProp: return InView.Prop;
		case EHappeningMove::ToHome:
		case EHappeningMove::HomeWithFarmer:
		{
			const auto& Layout = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetLayout();
			return FVector2D(Layout.TileCenter(GetVillage().GetHomeDoor(Cast[InAct.Role])));
		}
		default: return {};
	}
}

bool UVillageStage::Send(int32 InVillager, const FHappeningAct& InAct, const FVector2D& InAnchor, const FHappeningView& InView) const
{
	using namespace VillageStagePrivate;
	auto& Village = GetVillage();
	const auto From = InView.Villagers[InVillager].Place;
	auto Back = (From - InAnchor).GetSafeNormal();
	if (Back.IsNearlyZero()) Back = FVector2D(1.0, 0.0);

	// How far from the anchor they stop, on the side they come from.
	double Distance = 0.0;
	switch (InAct.Move)
	{
		case EHappeningMove::ToFarmer: Distance = BesideFarmer; break;
		case EHappeningMove::ToRole:   Distance = BesideRole; break;
		case EHappeningMove::ToProp:   Distance = BesideProp; break;
		case EHappeningMove::ToWell:   Distance = WellRadius; break;
		case EHappeningMove::AwayFromFarmer: Distance = AwayDistance; break;
		case EHappeningMove::PastFarmer:
			Distance = PastDistance;
			Back = -Back;
			break;
		case EHappeningMove::BehindFarmer:
		{
			// Round the farmer, not through them.
			const auto Farmer = InView.Farmer.GetValue();
			const auto Behind = (InAnchor - Farmer).GetSafeNormal();
			const auto ToVillager = From - Farmer;
			TOptional<FVector2D> Via;
			if (FVector2D::DotProduct(ToVillager.GetSafeNormal(), Behind) < 0.2)
			{
				const FVector2D Side(-Behind.Y, Behind.X);
				Via = Farmer + Side * (FVector2D::DotProduct(ToVillager, Side) < 0.0 ? -RoundFarmer : RoundFarmer);
			}
			if (ToVillager.Size() < BesideFarmer * 2.0) return Village.Direct(InVillager, InAnchor, InAct.bRun, Via) || Village.Direct(InVillager, InAnchor, InAct.bRun);
			return Village.Direct(InVillager, InAnchor, InAct.bRun);
		}
		// Home, however far it is.
		default: return Village.Direct(InVillager, InAnchor, InAct.bRun, {}, true);
	}

	// Another side when something stands there. At the well everybody has a place of their own.
	const auto IsTaken = [&InView, InVillager, &InAct](const FVector2D& InPlace)
	{
		constexpr double Elbow = 70.0;
		if (InAct.Move != EHappeningMove::ToWell) return false;
		for (int32 Other = 0; Other < InView.Villagers.Num(); ++Other)
		{
			if (Other != InVillager && FVector2D::Distance(InView.Villagers[Other].Place, InPlace) < Elbow) return true;
		}
		return InView.Farmer.IsSet() && FVector2D::Distance(InView.Farmer.GetValue(), InPlace) < Elbow;
	};
	for (const double Share : { 1.0, 0.7, 1.35 })
	{
		for (const double Degrees : { 0.0, 30.0, -30.0, 60.0, -60.0, 100.0, -100.0, 140.0, -140.0, 180.0 })
		{
			const auto To = InAnchor + Turn(Back, Degrees) * Distance * Share;
			if (!IsTaken(To) && Village.Direct(InVillager, To, InAct.bRun)) return true;
		}
	}
	return false;
}


/* The farmer's body */

void UVillageStage::KickFarmer(int32 InVillager)
{
	using namespace VillageStagePrivate;
	auto* Character = GetCharacter();
	if (!Character) return;

	const FVector2D Place(Character->GetActorLocation());
	auto Direction = (Place - GetVillage().GetLocationOf(InVillager)).GetSafeNormal();
	if (Direction.IsNearlyZero()) Direction = FVector2D(Character->GetActorForwardVector());

	// Never into the water, over an edge or against a wall. The body still stumbles.
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto& Layout = Grid.GetLayout();
	const auto Here = Layout.WorldToTile(FVector(Place, 0.0));
	const auto There = Layout.WorldToTile(FVector(Place + Direction * KickRoom, 0.0));
	const auto* HereTile = Grid.FindTile(Here);
	const auto* ThereTile = Grid.FindTile(There);
	const auto bRoom = HereTile && ThereTile && VillageWalk::IsFree(Grid, There) && HereTile->Height == ThereTile->Height;
	if (bRoom) Character->GetCharacterMovement()->AddImpulse(FVector(Direction * KickSpeed, 0.0), true);

	if (!BodyRotation.IsSet()) BodyRotation = Character->GetMesh()->GetRelativeRotation();
	StumbleSeconds = StumbleLength;
}

void UVillageStage::TurnBody(float InSeconds)
{
	auto* Character = GetCharacter();
	if (!BodyRotation.IsSet() || !Character) return;

	StumbleSeconds = FMath::Max(0.f, StumbleSeconds - InSeconds);
	// Forward and back up again, whichever way the mesh itself looks.
	const auto Lean = FMath::Sin(UE_DOUBLE_PI * StumbleSeconds / VillageStagePrivate::StumbleLength) * VillageStagePrivate::StumbleDegrees;
	const FQuat Tilt(FVector::RightVector, FMath::DegreesToRadians(Lean));
	Character->GetMesh()->SetRelativeRotation(Tilt * BodyRotation->Quaternion());
	if (StumbleSeconds > 0.f) return;

	Character->GetMesh()->SetRelativeRotation(BodyRotation.GetValue());
	BodyRotation.Reset();
}


/* The small thing on the ground */

void UVillageStage::DropProp(EHappeningProp InKind, const FVector2D& InPlace)
{
	RemoveProp();
	Prop.Kind = InKind;
	Prop.Place = InPlace;
	PropDay = GetDay();
	// The engine's shapes are this big.
	constexpr double ShapeSize = 100.0;
	auto* ShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const FVector Ground(InPlace, GetGroundZ(InPlace));
	for (const auto& Shape : VillageStagePrivate::GetShapes(InKind))
	{
		auto* Part = NewObject<UStaticMeshComponent>(GetOwner());
		Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Shape.Mesh));
		Part->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Part->SetCanEverAffectNavigation(false);
		Part->SetupAttachment(GetOwner()->GetRootComponent());
		Part->SetUsingAbsoluteLocation(true);
		Part->SetUsingAbsoluteRotation(true);
		Part->SetUsingAbsoluteScale(true);
		Part->SetWorldTransform(FTransform(FQuat::Identity, Ground + Shape.Place, Shape.Size / ShapeSize));
		if (ShapeMaterial)
		{
			auto* Material = UMaterialInstanceDynamic::Create(ShapeMaterial, this);
			Material->SetVectorParameterValue(TEXT("Color"), Shape.Color);
			Part->SetMaterial(0, Material);
		}
		Part->RegisterComponent();
		PropParts.Add(Part);
	}
}

void UVillageStage::BlowProp(int32 InVillager)
{
	if (Prop.Kind == EHappeningProp::None) return;
	auto Direction = (Prop.Place - GetVillage().GetLocationOf(InVillager)).GetSafeNormal();
	if (Direction.IsNearlyZero()) Direction = FVector2D(1.0, 0.0);
	Prop.From = Prop.Place;
	Prop.Place = FindFree(Prop.Place + Direction * VillageStagePrivate::BlowDistance);
	Prop.FlySeconds = VillageStagePrivate::BlowSeconds;
}

void UVillageStage::MoveProp(float InSeconds)
{
	if (Prop.Kind == EHappeningProp::None || Prop.FlySeconds <= 0.f) return;

	Prop.FlySeconds = FMath::Max(0.f, Prop.FlySeconds - InSeconds);
	const double Done = 1.0 - Prop.FlySeconds / VillageStagePrivate::BlowSeconds;
	const auto Place = FMath::Lerp(Prop.From, Prop.Place, Done);
	const auto Height = FMath::Sin(UE_DOUBLE_PI * Done) * VillageStagePrivate::BlowHeight;
	const FVector Ground(Place, FMath::Lerp(GetGroundZ(Prop.From), GetGroundZ(Prop.Place), Done) + Height);
	const auto Shapes = VillageStagePrivate::GetShapes(Prop.Kind);
	for (int32 Index = 0; Index < PropParts.Num() && Index < Shapes.Num(); ++Index) PropParts[Index]->SetWorldLocation(Ground + Shapes[Index].Place);
}

void UVillageStage::RemoveProp()
{
	for (const auto& Part : PropParts) if (Part) Part->DestroyComponent();
	PropParts.Reset();
	Prop = FProp();
}

TOptional<FVector2D> UVillageStage::GetPropPlace() const
{
	if (Prop.Kind == EHappeningProp::None) return {};
	return Prop.Place;
}

double UVillageStage::GetGroundZ(const FVector2D& InPlace) const
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	if (UTerrainSettings::UseSmoothTerrain()) return TileTerrain::GetSurfaceZ(Grid, GetDefault<UTerrainSettings>()->Shape, InPlace);
	const auto* Tile = Grid.FindTile(Grid.GetLayout().WorldToTile(FVector(InPlace, 0.0)));
	return Grid.GetLayout().LevelToZ(Tile ? Tile->Height : 0);
}

FVector2D UVillageStage::FindFree(const FVector2D& InPlace) const
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto& Layout = Grid.GetLayout();
	const auto Centre = Layout.WorldToTile(FVector(InPlace, 0.0));
	constexpr int32 MaxRing = 4;
	for (int32 Ring = 0; Ring <= MaxRing; ++Ring)
	{
		for (int32 Y = -Ring; Y <= Ring; ++Y)
		{
			for (int32 X = -Ring; X <= Ring; ++X)
			{
				const auto Tile = Centre + FIntPoint(X, Y);
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) == Ring && VillageWalk::IsFree(Grid, Tile)) return FVector2D(Layout.TileCenter(Tile));
			}
		}
	}
	return Prop.From;
}
