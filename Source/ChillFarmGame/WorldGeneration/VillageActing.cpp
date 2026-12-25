// What the stage tells villagers to do. The village itself moves them, as on any other walk (Village.cpp).

#include "Village.h"

#include "TileWorldSubsystem.h"
#include "VillageStage.h"

#include "Engine/World.h"


namespace VillageActingPrivate
{
	constexpr float NudgeSeconds = 0.45f;
	constexpr double NudgeDegrees = 16.0;
	// Those who hurry walk like this, those who run like that.
	constexpr float ActingSpeed = 210.f;
	constexpr float RunSpeed = 430.f;

	// Of a way that goes about straight there: round a house, but not to the next bridge and back.
	constexpr double DetourShare = 2.0;
	constexpr double DetourSpare = 6.0;
	constexpr int32 DetourMargin = 10;

	bool IsDetour(const FVillageRoute& InRoute, const FIntPoint& InFrom, const FIntPoint& InTo)
	{
		return InRoute.Tiles.Num() > FVector2D::Distance(FVector2D(InFrom), FVector2D(InTo)) * DetourShare + DetourSpare;
	}
}


void AVillage::OpenStage()
{
	// Not behind the main menu, where villagers keep out of the farmer's way.
	if (Stage || !bHome || IsKeptFree || States.IsEmpty()) return;
	Stage = NewObject<UVillageStage>(this, TEXT("Stage"));
	Stage->RegisterComponent();
}

bool AVillage::CanAct(int32 InVillager) const
{
	if (!States.IsValidIndex(InVillager) || !States[InVillager].bShown || FindTalk(InVillager)) return false;

	const auto& Layout = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetLayout();
	const auto Tile = Layout.WorldToTile(FVector(GetLocationOf(InVillager), 0.0));
	return !Plan.Buildings.ContainsByPredicate([&Tile](const FVillageBuilding& InBuilding) { return InBuilding.Contains(Tile); });
}

bool AVillage::IsNearOnFoot(int32 InVillager, const FIntPoint& InTile) const
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto From = Grid.GetLayout().WorldToTile(FVector(GetLocationOf(InVillager), 0.0));
	if (From == InTile) return true;
	const auto Route = VillageWalk::FindRoute(Grid, From, InTile, VillageActingPrivate::DetourMargin);
	return Route.bFound && !VillageActingPrivate::IsDetour(Route, From, InTile);
}

bool AVillage::Direct(int32 InVillager, const FVector2D& InTo, bool bInRun, const TOptional<FVector2D>& InVia, bool bInFar)
{
	const auto& Grid = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid();
	const auto& Layout = Grid.GetLayout();
	auto& State = States[InVillager];
	const auto From = Layout.WorldToTile(FVector(State.Walk.GetLocation(), 0.0));
	const auto To = Layout.WorldToTile(FVector(InTo, 0.0));
	if (!VillageWalk::IsFree(Grid, To)) return false;

	TArray<FVector2D> Points;
	if (InVia.IsSet())
	{
		if (!VillageWalk::IsFree(Grid, Layout.WorldToTile(FVector(InVia.GetValue(), 0.0)))) return false;
		Points.Add(InVia.GetValue());
	}
	else if (From != To)
	{
		const auto Route = VillageWalk::FindRoute(Grid, From, To, bInFar ? VillageWalk::SearchMargin : VillageActingPrivate::DetourMargin);
		if (!Route.bFound || (!bInFar && VillageActingPrivate::IsDetour(Route, From, To))) return false;
		// The last step goes to the very place, not to the middle of its tile.
		for (int32 Index = 0; Index < Route.Tiles.Num() - 1; ++Index) Points.Add(FVector2D(Layout.TileCenter(Route.Tiles[Index])));
	}
	Points.Add(InTo);

	State.bDirected = true;
	State.bRun = bInRun;
	State.Goal = { false, To };
	State.Post = State.Goal;
	State.Walk.Start(MoveTemp(Points));
	return true;
}

void AVillage::Hold(int32 InVillager)
{
	auto& State = States[InVillager];
	const auto& Layout = GetWorld()->GetSubsystem<UTileWorldSubsystem>()->GetGrid().GetLayout();
	State.bDirected = true;
	State.bRun = false;
	State.Goal = { false, Layout.WorldToTile(FVector(State.Walk.GetLocation(), 0.0)) };
	State.Post = State.Goal;
	State.Walk.Place(FVector2D(State.Walk.GetLocation()));
}

void AVillage::LookTo(int32 InVillager, const FVector2D& InPlace)
{
	States[InVillager].LookAt = InPlace;
}

void AVillage::Release(int32 InVillager)
{
	if (!States.IsValidIndex(InVillager) || !States[InVillager].bDirected) return;
	// At a post on the tile they are on, which the next look finds to be the wrong one.
	Hold(InVillager);
	States[InVillager].bDirected = false;
	States[InVillager].LookAt.Reset();
}

void AVillage::Nudge(int32 InVillager)
{
	States[InVillager].NudgeSeconds = VillageActingPrivate::NudgeSeconds;
}

double AVillage::GetLean(float InNudgeSeconds)
{
	return FMath::Sin(UE_DOUBLE_PI * InNudgeSeconds / VillageActingPrivate::NudgeSeconds) * VillageActingPrivate::NudgeDegrees;
}

float AVillage::GetPace(int32 InVillager) const
{
	const auto& State = States[InVillager];
	if (!State.bDirected) return VillageWalk::GetSpeed(InVillager);
	return State.bRun ? VillageActingPrivate::RunSpeed : VillageActingPrivate::ActingSpeed;
}

FIntPoint AVillage::GetHomeDoor(int32 InVillager) const
{
	// Everybody is at home then.
	constexpr float NightHour = 25.f;
	return GetPlannedPost(InVillager, NightHour, false).Tile;
}
