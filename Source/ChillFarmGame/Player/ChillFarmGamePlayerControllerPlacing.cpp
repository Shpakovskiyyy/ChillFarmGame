// The controller's part for placed things and worn paths: picking a thing under the cursor, its tap and its wheel,
// placing what is in hand with its ghost, counting the farmer's steps, and the ground's effect on their speed.

#include "ChillFarmGamePlayerController.h"

#include "FarmerComponent.h"
#include "MineSubsystem.h"
#include "PathWearSubsystem.h"
#include "PlaceableSubsystem.h"
#include "PlaceableVisuals.h"
#include "PlacingGhost.h"
#include "RadialMenuWidget.h"
#include "TileWorldSubsystem.h"
#include "WeatherSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"

#define LOCTEXT_NAMESPACE "ChillFarmGamePlayerControllerPlacing"


bool AChillFarmGamePlayerController::FindThingUnderCursor(FIntPoint& OutTile) const
{
	const auto* Placeables = GetWorld() ? GetWorld()->GetSubsystem<UPlaceableSubsystem>() : nullptr;
	if (!Placeables) return false;

	// What is seen first, then the ground: a thin fence is easily missed.
	FHitResult Hit;
	if (TraceThing(Hit))
	{
		const auto* Visuals = Cast<APlaceableVisuals>(Hit.GetActor());
		if (Visuals && Visuals->FindTileOf(Hit.GetComponent(), OutTile)) return Placeables->HasThing(OutTile);
	}
	return FindTileUnderCursor(OutTile) && Placeables->HasThing(OutTile);
}

bool AChillFarmGamePlayerController::FindStandingTile(FIntPoint& OutTile) const
{
	const auto* TileWorld = GetWorld() ? GetWorld()->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	const APawn* ControlledPawn = GetPawn();
	return TileWorld && ControlledPawn && TileWorld->FindTileAt(ControlledPawn->GetActorLocation(), &OutTile);
}

bool AChillFarmGamePlayerController::TapThingUnderCursor()
{
	const auto* Placeables = GetWorld() ? GetWorld()->GetSubsystem<UPlaceableSubsystem>() : nullptr;
	FIntPoint Tile;
	if (!Placeables || !Farmer || !FindThingUnderCursor(Tile)) return false;

	const auto Options = PlacedThings::GetOptions(*Placeables->FindThing(Tile), *Farmer);
	const auto* Option = PlacedThings::FindTapOption(Options);
	// A fence has nothing for a tap: the tool goes to the ground behind it.
	if (!Option) return false;
	UseThing(Tile, *Option);
	return true;
}

bool AChillFarmGamePlayerController::UseThing(const FIntPoint& InTile, const FThingOption& InOption)
{
	auto* Placeables = GetWorld() ? GetWorld()->GetSubsystem<UPlaceableSubsystem>() : nullptr;
	if (!Placeables || !Farmer) return false;

	if (!IsInReach(InTile))
	{
		ShowMessage(LOCTEXT("ThingOutOfReach", "Too far away: walk closer"));
		return false;
	}
	if (!InOption.bEnabled)
	{
		ShowMessage(InOption.Description);
		return false;
	}

	FText Message;
	if (!PlacedThings::Do(InOption, InTile, *Placeables, *Farmer, Message)) return false;
	ShowMessage(Message);
	return true;
}

bool AChillFarmGamePlayerController::OpenThingWheel()
{
	const auto* Placeables = GetWorld() ? GetWorld()->GetSubsystem<UPlaceableSubsystem>() : nullptr;
	FIntPoint Tile;
	if (!Placeables || !FindThingUnderCursor(Tile)) return false;

	const auto& Thing = *Placeables->FindThing(Tile);
	const auto bInReach = IsInReach(Tile);
	ThingChoices = PlacedThings::GetOptions(Thing, *Farmer);
	TArray<FRadialMenuEntry> Entries;
	for (const auto& Option : ThingChoices)
	{
		auto& Entry = Entries.AddDefaulted_GetRef();
		Entry.Label = Option.Label;
		Entry.Detail = Option.Detail;
		Entry.bEnabled = bInReach && Option.bEnabled;
		Entry.Description = bInReach ? Option.Description : LOCTEXT("ThingOutOfReachShort", "Out of reach: walk closer");
	}

	const auto Info = PlacedThings::Describe(Thing);
	TileWheelTarget = Tile;
	TileWheel->SetEntries(Entries);
	TileWheel->SetInfo(Info.Title, Info.Lines);
	ShowTileWheel();
	return true;
}

void AChillFarmGamePlayerController::PlaceFromHand(const UPlaceableType& InType, const FIntPoint& InTile)
{
	auto* Placeables = GetWorld() ? GetWorld()->GetSubsystem<UPlaceableSubsystem>() : nullptr;
	FIntPoint Standing;
	if (!Placeables || !Farmer || !FindStandingTile(Standing)) return;
	if (PlacedThings::Place(InType, InTile, Standing, *Placeables, *Farmer)) return;

	if (Placeables->HasWhatItNeeds(InTile, InType)) ShowMessage(LOCTEXT("DoesNotFit", "It cannot stand there"));
	else if (InType.Kind == EPlaceableKind::SapTap) ShowMessage(LOCTEXT("NeedsTree", "It needs a grown tree right beside it"));
	else ShowMessage(LOCTEXT("NeedsWater", "It needs water right beside it"));
}

void AChillFarmGamePlayerController::UpdatePlacingGhost()
{
	if (!IsLocalController() || !Farmer) return;

	const auto* Placeables = GetWorld() ? GetWorld()->GetSubsystem<UPlaceableSubsystem>() : nullptr;
	const auto Slot = Farmer->GetSelectedSlot();
	FIntPoint Target, Standing;
	const auto bShow = Placeables && Slot.Tool == EFarmTool::Placeable && Slot.Item && !IsWheelOpen() && CanAimAtWorld()
		&& FindTileUnderCursor(Target) && FindStandingTile(Standing);
	if (!bShow)
	{
		if (PlacingGhost) PlacingGhost->Hide();
		return;
	}

	if (!PlacingGhost)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.ObjectFlags |= RF_Transient;
		PlacingGhost = GetWorld()->SpawnActor<APlacingGhost>(Params);
	}
	if (PlacingGhost) PlacingGhost->Show(*Placeables, *Slot.Item, Target, IsInReach(Target) && Placeables->CanPlace(Target, *Slot.Item, Standing));
}

void AChillFarmGamePlayerController::UpdatePathSteps()
{
	auto* PathWear = GetWorld() ? GetWorld()->GetSubsystem<UPathWearSubsystem>() : nullptr;
	if (!PathWear || !Farmer) return;

	if (const auto* Mine = GetWorld()->GetSubsystem<UMineSubsystem>(); Mine && Mine->IsInside())
	{
		LastSteppedTile.Reset();
		Farmer->SetOnPath(false);
		Farmer->SetInSnow(0.f, false);
		return;
	}

	FIntPoint Standing;
	if (!FindStandingTile(Standing))
	{
		LastSteppedTile.Reset();
		return;
	}

	// In the air nothing is stepped on; the landing tile counts.
	const auto* Movement = GetPawn()->GetMovementComponent();
	if (Movement && Movement->IsFalling()) return;

	// The tile the farmer starts on was not walked onto.
	if (LastSteppedTile.IsSet() && LastSteppedTile.GetValue() != Standing) PathWear->Step(Standing);
	LastSteppedTile = Standing;
	Farmer->SetOnPath(PathWear->GetWear().IsTrodden(Standing));

	const auto* Weather = GetWorld()->GetSubsystem<UWeatherSubsystem>();
	const auto* Tile = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().FindTile(Standing);
	const auto Cover = Weather && Weather->HasSeed() ? Weather->GetSnowCover() : 0.f;
	Farmer->SetInSnow(Cover, Tile && Tile->Type == ETileType::Road);
}

#undef LOCTEXT_NAMESPACE
