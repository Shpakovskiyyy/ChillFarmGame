#include "VillageWalk.h"

#include "TileGrid.h"
#include "TileReachability.h"

#include "Algo/Reverse.h"

namespace VillageWalkPrivate
{
	// So many different speeds and delays, however many villagers there are.
	constexpr int32 Paces = 6;

	// Cardinal directions first, so that of two equal ways the straighter one wins.
	const FIntPoint StepOffsets[] = {
		FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1),
		FIntPoint(1, 1), FIntPoint(-1, 1), FIntPoint(-1, -1), FIntPoint(1, -1),
	};

	// What a step onto a tile costs. The road is the cheapest, which the estimate of the search relies on.
	struct FStepCost
	{
		int32 Straight;
		int32 Diagonal;
	};
	constexpr FStepCost RoadCost{ 10, 14 };
	constexpr FStepCost GroundCost{ 13, 18 };
	constexpr FStepCost FarmlandCost{ 40, 56 };

	const FStepCost& GetStepCost(ETileType InType)
	{
		switch (InType)
		{
			case ETileType::Road:     return RoadCost;
			case ETileType::Farmland: return FarmlandCost;
			default:                  return GroundCost;
		}
	}

	// The cost of the way if it were open road.
	int32 EstimateCost(const FIntPoint& InFrom, const FIntPoint& InTo)
	{
		const int32 X = FMath::Abs(InTo.X - InFrom.X);
		const int32 Y = FMath::Abs(InTo.Y - InFrom.Y);
		return FMath::Min(X, Y) * RoadCost.Diagonal + FMath::Abs(X - Y) * RoadCost.Straight;
	}

	// The step onto InTo is allowed even when something stands there.
	bool CanWalkStep(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InOffset, const FIntPoint& InTo)
	{
		const auto Target = InTile + InOffset;
		if (Target != InTo && !VillageWalk::IsFree(InGrid, Target)) return false;

		const auto CanStep = [&InGrid](const FIntPoint& InStart, const FIntPoint& InStep)
		{
			return TileReachability::CanStep(InGrid.GetTile(InStart), InGrid.GetTile(InStart + InStep), InStep);
		};
		if (InOffset.X == 0 || InOffset.Y == 0) return CanStep(InTile, InOffset);

		// Diagonally only where both ways around the corner are open too.
		const FIntPoint AlongX(InOffset.X, 0);
		const FIntPoint AlongY(0, InOffset.Y);
		return VillageWalk::IsFree(InGrid, InTile + AlongX) && VillageWalk::IsFree(InGrid, InTile + AlongY)
			&& CanStep(InTile, AlongX) && CanStep(InTile + AlongX, AlongY)
			&& CanStep(InTile, AlongY) && CanStep(InTile + AlongY, AlongX);
	}

	struct FOpenTile
	{
		int32 Estimate = 0;
		int32 Index = 0;

		// The index settles ties, so the same map always gives the same way.
		bool operator<(const FOpenTile& Other) const
		{
			return Estimate != Other.Estimate ? Estimate < Other.Estimate : Index < Other.Index;
		}
	};
}

bool VillageWalk::IsFree(const FTileGrid& InGrid, const FIntPoint& InTile)
{
	const auto* Tile = InGrid.FindTile(InTile);
	return Tile && TileReachability::IsWalkable(*Tile) && !Tile->HasFlag(ETileFlags::Occupied);
}

FVillageRoute VillageWalk::FindRoute(const FTileGrid& InGrid, const FIntPoint& InFrom, const FIntPoint& InTo, int32 InMargin)
{
	using namespace VillageWalkPrivate;
	FVillageRoute Route;
	const auto* From = InGrid.FindTile(InFrom);
	const auto* To = InGrid.FindTile(InTo);
	if (!From || !To || !TileReachability::IsWalkable(*From) || !TileReachability::IsWalkable(*To)) return Route;

	// A* over the part of the map around the two tiles. Maps are too big for an array of all tiles.
	const FIntPoint Margin(InMargin, InMargin);
	const auto Min = (InFrom.ComponentMin(InTo) - Margin).ComponentMax(FIntPoint::ZeroValue);
	const auto Size = (InFrom.ComponentMax(InTo) + Margin + FIntPoint(1, 1)).ComponentMin(InGrid.GetSize()) - Min;
	const auto ToIndex = [&Min, &Size](const FIntPoint& InTile) { return (InTile.Y - Min.Y) * Size.X + InTile.X - Min.X; };
	const auto ToTile = [&Min, &Size](int32 InIndex) { return Min + FIntPoint(InIndex % Size.X, InIndex / Size.X); };

	const int32 FirstIndex = ToIndex(InFrom);
	const int32 LastIndex = ToIndex(InTo);
	TArray<int32> Costs;
	TArray<int32> CameFrom;
	TBitArray<> Done(false, Size.X * Size.Y);
	Costs.Init(MAX_int32, Size.X * Size.Y);
	CameFrom.Init(INDEX_NONE, Size.X * Size.Y);
	Costs[FirstIndex] = 0;

	TArray<FOpenTile> Open;
	Open.HeapPush({ EstimateCost(InFrom, InTo), FirstIndex }, TLess<FOpenTile>());
	while (!Open.IsEmpty() && !Done[LastIndex])
	{
		FOpenTile Current;
		Open.HeapPop(Current, TLess<FOpenTile>(), EAllowShrinking::No);
		if (Done[Current.Index]) continue;

		Done[Current.Index] = true;
		const auto Tile = ToTile(Current.Index);
		for (const auto& Offset : StepOffsets)
		{
			const auto Target = Tile + Offset;
			if (Target.X < Min.X || Target.Y < Min.Y || Target.X >= Min.X + Size.X || Target.Y >= Min.Y + Size.Y) continue;

			const int32 TargetIndex = ToIndex(Target);
			if (Done[TargetIndex] || !CanWalkStep(InGrid, Tile, Offset, InTo)) continue;

			const auto& StepCost = GetStepCost(InGrid.GetTile(Target).Type);
			const int32 Cost = Costs[Current.Index] + (Offset.X != 0 && Offset.Y != 0 ? StepCost.Diagonal : StepCost.Straight);
			if (Cost >= Costs[TargetIndex]) continue;

			Costs[TargetIndex] = Cost;
			CameFrom[TargetIndex] = Current.Index;
			Open.HeapPush({ Cost + EstimateCost(Target, InTo), TargetIndex }, TLess<FOpenTile>());
		}
	}

	Route.bFound = Done[LastIndex];
	if (!Route.bFound) return Route;

	for (int32 Index = LastIndex; Index != FirstIndex; Index = CameFrom[Index]) Route.Tiles.Add(ToTile(Index));
	Algo::Reverse(Route.Tiles);
	return Route;
}

float VillageWalk::GetLeadHours(const FIntPoint& InFrom, const FIntPoint& InTo, float InTileSize, float InSpeed,
	float InDelaySeconds, float InSecondsPerHour)
{
	if (InSpeed <= 0.f || InSecondsPerHour <= 0.f) return 0.f;

	// Buildings in the way and a stop on it make the walk longer than the straight line.
	constexpr float Detour = 1.4f;
	const auto Distance = static_cast<float>(FVector2D(InTo - InFrom).Size()) * InTileSize * Detour;
	return FMath::Min((InDelaySeconds + Distance / InSpeed) / InSecondsPerHour, MaxLeadHours);
}

bool VillageWalk::IsClockJump(int32 InLastDay, float InLastHour, int32 InDay, float InHour, float InElapsedHours)
{
	// The checks are not exactly in step with the clock.
	constexpr float SlackHours = 0.1f;
	return InDay != InLastDay || InHour < InLastHour || InHour - InLastHour > InElapsedHours + SlackHours;
}

float VillageWalk::GetSpeed(int32 InVillager)
{
	using namespace VillageWalkPrivate;
	constexpr float SlowestSpeed = 170.f;
	constexpr float SpeedStep = 10.f;
	return SlowestSpeed + SpeedStep * (InVillager % Paces);
}

float VillageWalk::GetDelaySeconds(int32 InVillager)
{
	using namespace VillageWalkPrivate;
	// The fastest leaves first, so nobody walks through the one ahead of them.
	constexpr float DelayStep = 1.2f;
	return DelayStep * (Paces - 1 - InVillager % Paces);
}

void FVillagerWalk::Place(const FVector2D& InLocation)
{
	*this = FVillagerWalk();
	Location = InLocation;
}

void FVillagerWalk::Start(TArray<FVector2D> InPoints, float InDelaySeconds)
{
	Points = MoveTemp(InPoints);
	Next = 0;
	Delay = InDelaySeconds;
}

void FVillagerWalk::Advance(float InSeconds, float InSpeed, const TOptional<FVector2D>& InFarmer)
{
	bMeeting = false;
	if (!IsWalking()) return;

	const float Waiting = FMath::Min(Delay, InSeconds);
	Delay -= Waiting;
	if (Delay > 0.f) return;

	const float Seconds = InSeconds - Waiting;
	const auto FarmerDistance = InFarmer.IsSet() ? FVector2D::Distance(Location, InFarmer.GetValue()) : MAX_dbl;
	if (FarmerDistance > VillageWalk::PartDistance) Waited = 0.f;
	if (FarmerDistance <= VillageWalk::MeetDistance && Waited < VillageWalk::PatienceSeconds)
	{
		Waited += Seconds;
		bMeeting = true;
		return;
	}

	double Left = static_cast<double>(InSpeed) * Seconds;
	while (IsWalking() && Left > 0.0)
	{
		const auto Way = Points[Next] - Location;
		const auto Distance = Way.Size();
		if (Distance > UE_KINDA_SMALL_NUMBER) Heading = Way / Distance;
		if (Distance > Left)
		{
			Location += Heading * Left;
			return;
		}
		Location = Points[Next];
		Left -= Distance;
		++Next;
	}
}
