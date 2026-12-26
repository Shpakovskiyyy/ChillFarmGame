#include "FaunaGroupSim.h"

#include "TileGrid.h"


namespace FaunaSimPrivate
{
	// How far a member may stand from the middle of its tile, as a share of it.
	constexpr float TileJitter = 0.3f;
	// A hopper bolting throws itself from side to side by this much of a tile.
	constexpr float ZigZag = 0.34f;

	constexpr float SmallestSize = 0.88f;
	constexpr float LargestSize = 1.12f;
	constexpr float SlowestTempo = 0.7f;
	constexpr float FastestTempo = 1.45f;

	// Chances per second that a member notices a farmer inside NoticeDistance.
	constexpr float NoticeRate = 2.f;
	constexpr float RestingNoticeRate = 0.6f;

	// The longest a walk search goes, in tiles.
	constexpr int32 MaxWalkRadius = 24;
	// A wandering member takes a few steps at a time.
	constexpr int32 StrollTiles = 3;
	// In a storm they stay this close to the tile they took cover at: all the way round one tree.
	constexpr int32 CoverSpreadTiles = 2;

	constexpr int32 PerchTries = 24;
	constexpr int32 NearestPerchTiles = 12;
	constexpr int32 FarthestPerchTiles = 24;
	constexpr float PerchSwingDegrees = 75.f;
	constexpr float LowestFlight = 260.f;
	constexpr float HighestFlight = 520.f;
	constexpr float ClimbSpeed = 340.f;
	constexpr float SinkSpeed = 460.f;
	constexpr float DescendDistance = 550.f;
	constexpr float WingSpeedOnWater = 650.f;

	float YawTowards(const FVector2D& InWay)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(InWay.Y, InWay.X)));
	}

	int32 Chebyshev(const FIntPoint& InA, const FIntPoint& InB)
	{
		return FMath::Max(FMath::Abs(InA.X - InB.X), FMath::Abs(InA.Y - InB.Y));
	}
}


const FFaunaSpecies& FFaunaGroupSim::GetKind() const
{
	return FaunaSpecies::GetAll()[Species];
}

float FFaunaGroupSim::GetScareDistance(const FFaunaSpecies& InSpecies, EFarmerPace InPace)
{
	switch (InPace)
	{
	case EFarmerPace::Running: return InSpecies.RunScare;
	case EFarmerPace::Walking: return InSpecies.WalkScare;
	default: return InSpecies.WalkScare * StillShare;
	}
}

void FFaunaGroupSim::Start(const FFaunaGround& InGround, int32 InSpecies, int32 InCount, const FIntPoint& InSpot, uint32 InSeed, EFaunaActivity InActivity)
{
	using namespace FaunaSimPrivate;

	Species = InSpecies;
	Spot = InSpot;
	Activity = InActivity;
	Random.Initialize(static_cast<int32>(InSeed));
	Members.Reset();
	const auto& Kind = GetKind();

	FFaunaField Field;
	Field.Build(InGround, InSpot, Kind.SpreadTiles + 1, FaunaPlaces::GetFooting(Kind));
	TArray<FIntPoint> Places;
	for (const auto& Tile : Field.GetReached()) if (IsGoodStop(InGround, Tile)) Places.Add(Tile);
	if (Places.IsEmpty()) Places.Add(InSpot);

	for (int32 Index = 0; Index < InCount; ++Index)
	{
		auto& Member = Members.AddDefaulted_GetRef();
		const int32 Pick = Random.RandRange(0, Places.Num() - 1);
		Member.Position = PointOn(InGround, Places[Pick]);
		// Each on a tile of its own while there are enough.
		if (Places.Num() > 1) Places.RemoveAtSwap(Pick);
		Member.Yaw = Random.FRandRange(0.f, 360.f);
		Member.Size = Random.FRandRange(SmallestSize, LargestSize);
		Member.bYoung = Index >= 2 && Random.FRand() < Kind.YoungShare;
		if (Member.bYoung) Member.Size *= YoungSize;
		Member.Tempo = Random.FRandRange(SlowestTempo, FastestTempo);
		Member.State = Activity == EFaunaActivity::Resting ? EFaunaState::Rest
			: Random.FRand() < 0.5f ? EFaunaState::Feed : EFaunaState::Look;
		// Out of step from the first moment.
		Member.Timer = Random.FRandRange(0.5f, 7.f);
	}
}

void FFaunaGroupSim::Advance(const FFaunaGround& InGround, float InSeconds, const TOptional<FFaunaThreat>& InThreat)
{
	bSearched = false;
	Farmer = InThreat ? TOptional<FVector2D>(InThreat->Position) : TOptional<FVector2D>();
	if (InThreat) Notice(InGround, *InThreat);
	for (auto& Member : Members) AdvanceMember(InGround, Member, InSeconds, InThreat);

	if (!InThreat) return;
	const auto& Kind = GetKind();
	for (auto& Member : Members)
	{
		if (Member.State != EFaunaState::Alert) continue;
		if (FVector2D::Distance(Member.Position, InThreat->Position) > Kind.NoticeDistance) continue;
		Member.Yaw = FaunaSimPrivate::YawTowards(InThreat->Position - Member.Position);
	}
}

void FFaunaGroupSim::Notice(const FFaunaGround& InGround, const FFaunaThreat& InThreat)
{
	using namespace FaunaSimPrivate;

	const auto& Kind = GetKind();
	const double Scare = GetScareDistance(Kind, InThreat.Pace);
	int32 Spotter = INDEX_NONE;
	double Nearest = Scare;
	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		const auto& Member = Members[Index];
		if (Member.IsGettingAway() || Member.State == EFaunaState::Under || Member.Startle >= 0.f || Member.bCornered) continue;
		const auto Distance = FVector2D::Distance(Member.Position, InThreat.Position);
		if (Distance >= Nearest) continue;
		Nearest = Distance;
		Spotter = Index;
	}
	if (Spotter != INDEX_NONE) Alarm(InThreat.Position, Spotter);
}

void FFaunaGroupSim::Alarm(const FVector2D& InFrom, int32 InSpotter)
{
	// A fresh fright. One that follows while some are still on the run keeps the way they chose.
	if (!IsAlarmed())
	{
		++Scares;
		Refuge.Reset();
		Perch.Reset();
	}
	// Wherever they end up, it is no longer the cover they had.
	bSheltering = false;
	Fear = InFrom;

	const auto First = Members[InSpotter].Position;
	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		auto& Member = Members[Index];
		if (Member.IsGettingAway() || Member.State == EFaunaState::Under) continue;
		float Delay = Index == InSpotter ? Random.FRandRange(0.f, 0.08f)
			: static_cast<float>(FVector2D::Distance(Member.Position, First)) / AlarmSpeed + Random.FRandRange(0.08f, 0.5f);
		// One lying down has to get up.
		if (Member.State == EFaunaState::Rest) Delay += Random.FRandRange(0.15f, 0.5f);
		if (Member.Startle < 0.f || Delay < Member.Startle) Member.Startle = Delay;
	}
}

void FFaunaGroupSim::Scare(const FVector2D& InFrom)
{
	int32 Spotter = INDEX_NONE;
	double Nearest = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		if (Members[Index].State == EFaunaState::Under) continue;
		const auto Distance = FVector2D::Distance(Members[Index].Position, InFrom);
		if (Distance >= Nearest) continue;
		Nearest = Distance;
		Spotter = Index;
	}
	if (Spotter != INDEX_NONE) Alarm(InFrom, Spotter);
}

void FFaunaGroupSim::AdvanceMember(const FFaunaGround& InGround, FFaunaMember& InOutMember, float InSeconds, const TOptional<FFaunaThreat>& InThreat)
{
	using namespace FaunaSimPrivate;

	const auto& Kind = GetKind();
	InOutMember.AlertCooldown -= InSeconds;

	if (InOutMember.Startle >= 0.f)
	{
		InOutMember.Startle = FMath::Max(0.f, InOutMember.Startle - InSeconds);
		// One way out is searched for in a step: the search is the costly part, and the next step is soon.
		if (InOutMember.Startle <= 0.f && !bSearched)
		{
			bSearched = true;
			InOutMember.Startle = -1.f;
			InOutMember.Stir = -1.f;
			BeginEscape(InGround, InOutMember);
			return;
		}
	}

	const auto Distance = InThreat ? FVector2D::Distance(InOutMember.Position, InThreat->Position) : TNumericLimits<double>::Max();
	if (!InOutMember.IsGettingAway() && InOutMember.State != EFaunaState::Under)
	{
		if (InOutMember.Stir >= 0.f)
		{
			InOutMember.Stir -= InSeconds;
			if (InOutMember.Stir <= 0.f)
			{
				InOutMember.Stir = -1.f;
				if (bLeaving)
				{
					if (Kind.Kind == EFaunaKind::Flyer || Kind.Kind == EFaunaKind::Swimmer) BeginFlight(InGround, InOutMember);
					else if (Kind.Kind == EFaunaKind::Diver) BeginDive(InGround, InOutMember);
					else if (InOutMember.State != EFaunaState::Walk) WalkOff(InGround, InOutMember);
					return;
				}
				if (bSheltering) WalkToCover(InGround, InOutMember);
				else WalkNear(InGround, InOutMember, Spot, Kind.SpreadTiles);
			}
		}

		// Noticing the farmer, each at its own moment.
		if (Distance < Kind.NoticeDistance && InOutMember.State != EFaunaState::Alert && InOutMember.Startle < 0.f
			&& InOutMember.AlertCooldown <= 0.f)
		{
			const float Rate = InOutMember.State == EFaunaState::Rest ? RestingNoticeRate : NoticeRate;
			if (Random.FRand() < Rate * InSeconds)
			{
				InOutMember.State = EFaunaState::Alert;
				InOutMember.Timer = Random.FRandRange(1.5f, 4.f);
				InOutMember.AlertCooldown = Random.FRandRange(5.f, 12.f);
				InOutMember.Path.Reset();
				InOutMember.PathNext = 0;
				return;
			}
		}
	}

	switch (InOutMember.State)
	{
	case EFaunaState::Flee:
		if (!Walk(InGround, InOutMember, Kind.FleeSpeed * FMath::Sqrt(InOutMember.Size), InSeconds)) return;
		if (InThreat && Distance < GetScareDistance(Kind, InThreat->Pace))
		{
			// Still too near: somewhere else.
			Fear = InThreat->Position;
			Refuge.Reset();
			BeginEscape(InGround, InOutMember);
			return;
		}
		Spot = TileOf(InGround, InOutMember.Position);
		InOutMember.State = EFaunaState::Look;
		InOutMember.Timer = Random.FRandRange(1.f, 3.5f);
		return;

	case EFaunaState::Fly:
		Fly(InOutMember, InSeconds);
		return;

	case EFaunaState::Dive:
		if (!Walk(InGround, InOutMember, Kind.FleeSpeed, InSeconds)) return;
		InOutMember.State = EFaunaState::Under;
		InOutMember.Timer = Random.FRandRange(8.f, 18.f);
		return;

	case EFaunaState::Under:
		// Up again once it is quiet.
		if (Distance < Kind.NoticeDistance) InOutMember.Timer = FMath::Max(InOutMember.Timer, Random.FRandRange(2.f, 5.f));
		InOutMember.Timer -= InSeconds;
		if (InOutMember.Timer > 0.f || bLeaving) return;
		if (InOutMember.Landing) InOutMember.Position = *InOutMember.Landing;
		InOutMember.State = EFaunaState::Look;
		InOutMember.Timer = Random.FRandRange(1.f, 3.f);
		return;

	case EFaunaState::Walk:
		if (!Walk(InGround, InOutMember, Kind.WalkSpeed * InOutMember.Tempo, InSeconds)) return;
		if (bLeaving)
		{
			WalkOff(InGround, InOutMember);
			return;
		}
		InOutMember.State = EFaunaState::Idle;
		InOutMember.Timer = Random.FRandRange(0.3f, 1.8f);
		return;

	default:
		InOutMember.Timer -= InSeconds;
		if (InOutMember.Timer <= 0.f) Choose(InGround, InOutMember);
		return;
	}
}

void FFaunaGroupSim::WalkOff(const FFaunaGround& InGround, FFaunaMember& InOutMember)
{
	Refuge.Reset();
	if (BeginRun(InGround, InOutMember))
	{
		InOutMember.State = EFaunaState::Walk;
		return;
	}
	// Nowhere further: try again in a while.
	InOutMember.State = EFaunaState::Idle;
	InOutMember.Timer = 2.f;
}

void FFaunaGroupSim::Choose(const FFaunaGround& InGround, FFaunaMember& InOutMember)
{
	const auto& Kind = GetKind();
	InOutMember.bCornered = false;
	if (bLeaving)
	{
		InOutMember.State = EFaunaState::Idle;
		InOutMember.Stir = Random.FRandRange(0.2f, 1.f);
		InOutMember.Timer = InOutMember.Stir + 1.f;
		return;
	}

	const float Roll = Random.FRand();
	const auto Do = [&](EFaunaState InState, float InMinSeconds, float InMaxSeconds, float InTurn)
	{
		InOutMember.State = InState;
		InOutMember.Timer = Random.FRandRange(InMinSeconds, InMaxSeconds) * InOutMember.Tempo;
		InOutMember.Yaw += Random.FRandRange(-InTurn, InTurn);
	};
	const auto Stroll = [&](int32 InSpread)
	{
		if (!WalkNear(InGround, InOutMember, Spot, InSpread)) Do(EFaunaState::Idle, 1.f, 3.f, 60.f);
	};

	if (bSheltering && WalkToCover(InGround, InOutMember)) return;
	if (bSheltering || Activity == EFaunaActivity::Resting)
	{
		if (Roll < 0.72f) Do(EFaunaState::Rest, 8.f, 25.f, 0.f);
		else if (bSheltering || Roll < 0.9f) Do(EFaunaState::Look, 1.5f, 4.f, 80.f);
		else Stroll(Kind.SpreadTiles);
		return;
	}
	if (Kind.Kind == EFaunaKind::Diver)
	{
		// Frogs mostly sit.
		if (Roll < 0.65f) Do(EFaunaState::Idle, 3.f, 11.f, 25.f);
		else if (Roll < 0.82f) Do(EFaunaState::Look, 1.f, 3.f, 90.f);
		else Stroll(Kind.SpreadTiles);
		return;
	}
	if (Roll < 0.4f) Do(EFaunaState::Feed, 2.f, 7.f, 35.f);
	else if (Roll < 0.55f) Do(EFaunaState::Look, 0.8f, 3.f, 100.f);
	else if (Roll < 0.93f) Stroll(Kind.SpreadTiles);
	else Do(EFaunaState::Idle, 0.4f, 2.f, 50.f);
}

bool FFaunaGroupSim::WalkNear(const FFaunaGround& InGround, FFaunaMember& InOutMember, const FIntPoint& InNear, int32 InSpread)
{
	using namespace FaunaSimPrivate;

	const auto& Kind = GetKind();
	const auto From = TileOf(InGround, InOutMember.Position);
	const int32 Away = Chebyshev(From, InNear);
	FFaunaField Field;
	Field.Build(InGround, From, FMath::Clamp(Away + StrollTiles, InSpread + StrollTiles, MaxWalkRadius), FaunaPlaces::GetFooting(Kind),
		[&](const FIntPoint& InTile) { return bSheltering && IsByFarmer(InGround, InOutMember, InTile); });

	TArray<FIntPoint> Choices;
	auto Closest = From;
	for (const auto& Tile : Field.GetReached())
	{
		if (Tile == From || !IsGoodStop(InGround, Tile)) continue;
		if (Chebyshev(Tile, InNear) < Chebyshev(Closest, InNear)) Closest = Tile;
		if (Chebyshev(Tile, InNear) > InSpread) continue;
		// Already with the others: a few steps only.
		if (Away <= InSpread && Chebyshev(Tile, From) > StrollTiles) continue;
		Choices.Add(Tile);
	}
	const auto To = Choices.IsEmpty() ? Closest : Choices[Random.RandRange(0, Choices.Num() - 1)];
	if (To == From) return false;

	SetPath(InGround, InOutMember, Field.PathTo(To));
	InOutMember.State = EFaunaState::Walk;
	return true;
}

bool FFaunaGroupSim::WalkToCover(const FFaunaGround& InGround, FFaunaMember& InOutMember)
{
	using namespace FaunaSimPrivate;

	const auto& Kind = GetKind();
	const auto IsTaken = [&](const FIntPoint& InTile)
	{
		return Members.ContainsByPredicate([&](const FFaunaMember& InOther)
		{
			return &InOther != &InOutMember && TileOf(InGround, InOther.IsOnTheWay() ? InOther.Path.Last() : InOther.Position) == InTile;
		});
	};
	// Cover of its own first, then any tile of its own near the others, and of those the nearest to Spot.
	const auto Rate = [&](const FIntPoint& InTile)
	{
		const int32 Away = Chebyshev(InTile, Spot);
		if (Away > CoverSpreadTiles || IsTaken(InTile)) return MAX_int32;
		return Away + (FaunaPlaces::IsCover(InGround, Kind, InTile) ? 0 : CoverSpreadTiles + 1);
	};

	const auto From = TileOf(InGround, InOutMember.Position);
	const int32 Away = Chebyshev(From, Spot);
	// In cover near the others: it stays, also when a nearer place comes free.
	if (Rate(From) <= CoverSpreadTiles) return false;

	FFaunaField Field;
	Field.Build(InGround, From, FMath::Min(Away + StrollTiles, MaxWalkRadius), FaunaPlaces::GetFooting(Kind),
		[&](const FIntPoint& InTile) { return IsByFarmer(InGround, InOutMember, InTile); });
	auto To = From;
	auto Best = Rate(From);
	for (const auto& Tile : Field.GetReached())
	{
		if (!IsGoodStop(InGround, Tile)) continue;
		const auto Rating = Rate(Tile);
		if (Rating >= Best) continue;
		Best = Rating;
		To = Tile;
	}
	// Too far, or too many of them: as near as the way and the room allow.
	if (Best == MAX_int32) return Away > CoverSpreadTiles && WalkNear(InGround, InOutMember, Spot, CoverSpreadTiles);
	if (To == From) return false;

	SetPath(InGround, InOutMember, Field.PathTo(To));
	InOutMember.State = EFaunaState::Walk;
	return true;
}

void FFaunaGroupSim::BeginEscape(const FFaunaGround& InGround, FFaunaMember& InOutMember)
{
	const auto& Kind = GetKind();
	const auto Freeze = [&]
	{
		InOutMember.State = EFaunaState::Alert;
		InOutMember.Timer = Random.FRandRange(1.f, 3.f);
		InOutMember.AlertCooldown = InOutMember.Timer;
		InOutMember.bCornered = true;
	};

	switch (Kind.Kind)
	{
	case EFaunaKind::Flyer:
		BeginFlight(InGround, InOutMember);
		return;
	case EFaunaKind::Swimmer:
		// Paddles off, unless it is pressed.
		if (FVector2D::Distance(InOutMember.Position, Fear) < Kind.RunScare * 0.5f || !BeginRun(InGround, InOutMember))
		{
			BeginFlight(InGround, InOutMember);
		}
		return;
	case EFaunaKind::Diver:
		BeginDive(InGround, InOutMember);
		return;
	default:
		// Cornered, it freezes.
		if (!BeginRun(InGround, InOutMember)) Freeze();
		return;
	}
}

bool FFaunaGroupSim::BeginRun(const FFaunaGround& InGround, FFaunaMember& InOutMember)
{
	const auto& Kind = GetKind();
	const auto& Layout = InGround.Grid.GetLayout();
	const auto CentreOf = [&Layout](const FIntPoint& InTile) { return FVector2D(Layout.TileCenter(InTile)); };
	const auto From = TileOf(InGround, InOutMember.Position);
	const auto Here = FVector2D::Distance(InOutMember.Position, Fear);

	FFaunaField Field;
	Field.Build(InGround, From, Kind.FleeTiles, FaunaPlaces::GetFooting(Kind),
		[&](const FIntPoint& InTile) { return FVector2D::Distance(CentreOf(InTile), Fear) < Here * 0.75; });

	auto Best = From;
	auto BestScore = -TNumericLimits<double>::Max();
	for (const auto& Tile : Field.GetReached())
	{
		const auto Gained = FVector2D::Distance(CentreOf(Tile), Fear) - Here;
		if (Gained < Layout.TileSize) continue;
		auto Score = Gained - FaunaSimPrivate::Chebyshev(Tile, From) * Layout.TileSize * 0.25
			+ Random.FRandRange(0.f, 2.f) * Layout.TileSize;
		// Keep with the ones that have already chosen.
		if (Refuge) Score -= FVector2D::Distance(CentreOf(Tile), CentreOf(*Refuge)) * 0.8;
		if (Score <= BestScore) continue;
		BestScore = Score;
		Best = Tile;
	}
	if (Best == From) return false;

	if (!Refuge) Refuge = Best;
	SetPath(InGround, InOutMember, Field.PathTo(Best));
	InOutMember.State = EFaunaState::Flee;
	return true;
}

void FFaunaGroupSim::BeginDive(const FFaunaGround& InGround, FFaunaMember& InOutMember)
{
	const auto From = TileOf(InGround, InOutMember.Position);
	const auto& Layout = InGround.Grid.GetLayout();
	auto Into = From;
	auto Farthest = -1.0;
	for (int32 Y = -1; Y <= 1; ++Y)
	{
		for (int32 X = -1; X <= 1; ++X)
		{
			const auto Tile = From + FIntPoint(X, Y);
			if (!FaunaGround::CanStand(InGround, Tile, EFaunaFooting::Water)) continue;
			const auto Distance = FVector2D::Distance(FVector2D(Layout.TileCenter(Tile)), Fear);
			if (Distance <= Farthest) continue;
			Farthest = Distance;
			Into = Tile;
		}
	}

	InOutMember.Landing = InOutMember.Position;
	InOutMember.Path.Reset();
	InOutMember.PathNext = 0;
	if (Into != From) InOutMember.Path.Add(PointOn(InGround, Into));
	InOutMember.State = EFaunaState::Dive;
}

void FFaunaGroupSim::BeginFlight(const FFaunaGround& InGround, FFaunaMember& InOutMember)
{
	using namespace FaunaSimPrivate;

	const auto& Layout = InGround.Grid.GetLayout();
	auto Away = InOutMember.Position - Fear;
	if (!Away.Normalize()) Away = FVector2D(1.0, 0.0);

	// One place to come down for them all.
	if (!bLeaving && !Perch)
	{
		for (int32 Try = 0; Try < PerchTries && !Perch; ++Try)
		{
			const auto Way = Away.GetRotated(Random.FRandRange(-PerchSwingDegrees, PerchSwingDegrees));
			const float Tiles = Random.FRandRange(NearestPerchTiles, FarthestPerchTiles);
			const auto Tile = TileOf(InGround, InOutMember.Position + Way * Tiles * Layout.TileSize);
			if (!IsGoodStop(InGround, Tile)) continue;
			if (FVector2D::Distance(FVector2D(Layout.TileCenter(Tile)), Fear) < GetKind().RunScare + Layout.TileSize * 2.f) continue;
			Perch = Tile;
		}
	}

	InOutMember.Landing.Reset();
	if (!bLeaving && Perch)
	{
		const int32 Spread = GetKind().SpreadTiles;
		auto Tile = *Perch + FIntPoint(Random.RandRange(-Spread, Spread), Random.RandRange(-Spread, Spread));
		if (!IsGoodStop(InGround, Tile)) Tile = *Perch;
		InOutMember.Landing = PointOn(InGround, Tile);
	}
	const auto Way = InOutMember.Landing ? *InOutMember.Landing - InOutMember.Position : Away.GetRotated(Random.FRandRange(-20.f, 20.f));
	InOutMember.Yaw = YawTowards(Way);
	InOutMember.Path.Reset();
	InOutMember.PathNext = 0;
	// The timer holds how high this one flies.
	InOutMember.Timer = Random.FRandRange(LowestFlight, HighestFlight);
	InOutMember.State = EFaunaState::Fly;
}

void FFaunaGroupSim::Fly(FFaunaMember& InOutMember, float InSeconds)
{
	using namespace FaunaSimPrivate;

	const float Speed = GetKind().Kind == EFaunaKind::Swimmer ? WingSpeedOnWater : GetKind().FleeSpeed;
	const float Cruise = InOutMember.Timer;
	if (!InOutMember.Landing)
	{
		const auto Way = FVector2D(1.0, 0.0).GetRotated(InOutMember.Yaw);
		InOutMember.Position += Way * Speed * InSeconds;
		InOutMember.Stride += Speed * InSeconds;
		InOutMember.Altitude = FMath::Min(Cruise, InOutMember.Altitude + ClimbSpeed * InSeconds);
		return;
	}

	const auto Way = *InOutMember.Landing - InOutMember.Position;
	const auto Distance = Way.Size();
	const auto Step = FMath::Min<double>(Distance, Speed * InSeconds);
	if (Distance > UE_KINDA_SMALL_NUMBER)
	{
		InOutMember.Position += Way / Distance * Step;
		InOutMember.Yaw = YawTowards(Way);
	}
	InOutMember.Stride += Step;

	const float Wanted = Cruise * FMath::Min(1.f, static_cast<float>(Distance) / DescendDistance);
	const float Rate = Wanted > InOutMember.Altitude ? ClimbSpeed : SinkSpeed;
	InOutMember.Altitude = FMath::FInterpConstantTo(InOutMember.Altitude, Wanted, InSeconds, Rate);
	if (Distance - Step > 1.0 || InOutMember.Altitude > 1.f) return;

	InOutMember.Altitude = 0.f;
	InOutMember.Landing.Reset();
	InOutMember.State = EFaunaState::Look;
	InOutMember.Timer = Random.FRandRange(0.8f, 3.f);
	if (Perch) Spot = *Perch;
}

bool FFaunaGroupSim::Walk(const FFaunaGround& InGround, FFaunaMember& InOutMember, float InSpeed, float InSeconds) const
{
	const auto Footing = InOutMember.State == EFaunaState::Dive ? EFaunaFooting::Water : FaunaPlaces::GetFooting(GetKind());
	double Left = InSpeed * InSeconds;
	while (InOutMember.IsOnTheWay() && Left > 0.0)
	{
		const auto Next = InOutMember.Path[InOutMember.PathNext];
		// Something was built or grew there since the way was found.
		const auto Tile = TileOf(InGround, Next);
		if (Tile != TileOf(InGround, InOutMember.Position) && !FaunaGround::CanStand(InGround, Tile, Footing))
		{
			InOutMember.Path.Reset();
			InOutMember.PathNext = 0;
			return true;
		}

		const auto Way = Next - InOutMember.Position;
		const auto Distance = Way.Size();
		if (Distance > UE_KINDA_SMALL_NUMBER)
		{
			const auto Step = FMath::Min(Distance, Left);
			InOutMember.Position += Way / Distance * Step;
			InOutMember.Yaw = FaunaSimPrivate::YawTowards(Way);
			InOutMember.Stride += Step;
			Left -= Step;
			if (Step < Distance) break;
		}
		++InOutMember.PathNext;
	}
	return !InOutMember.IsOnTheWay();
}

void FFaunaGroupSim::SetPath(const FFaunaGround& InGround, FFaunaMember& InOutMember, TConstArrayView<FIntPoint> InTiles)
{
	using namespace FaunaSimPrivate;

	const auto& Layout = InGround.Grid.GetLayout();
	const bool bZigZag = GetKind().Kind == EFaunaKind::Hopper;
	InOutMember.Path.Reset();
	InOutMember.PathNext = 0;
	auto Before = InOutMember.Position;
	for (int32 Index = 0; Index < InTiles.Num(); ++Index)
	{
		auto Point = PointOn(InGround, InTiles[Index]);
		if (bZigZag && Index < InTiles.Num() - 1)
		{
			const auto Centre = FVector2D(Layout.TileCenter(InTiles[Index]));
			const auto Aside = (Centre - Before).GetSafeNormal().GetRotated(90.f);
			Point = Centre + Aside * (Index % 2 ? ZigZag : -ZigZag) * Layout.TileSize;
		}
		InOutMember.Path.Add(Point);
		Before = Point;
	}
}

void FFaunaGroupSim::MoveTo(const FFaunaGround& InGround, const FIntPoint& InSpot)
{
	if (InSpot == Spot) return;
	Spot = InSpot;
	StirAll();
}

void FFaunaGroupSim::TakeCover(const FFaunaGround& InGround, const FIntPoint& InSpot)
{
	bSheltering = true;
	Spot = InSpot;
	// Also when the group is there already: its members stand further apart than the cover reaches.
	StirAll();
}

void FFaunaGroupSim::StirAll()
{
	float Delay = 0.f;
	for (auto& Member : Members)
	{
		Delay += Random.FRandRange(0.4f, 1.6f);
		Member.Stir = Delay;
	}
}

void FFaunaGroupSim::Leave(const FFaunaGround& InGround, const FVector2D& InAwayFrom)
{
	if (bLeaving) return;
	bLeaving = true;
	Fear = InAwayFrom;
	Refuge.Reset();
	Perch.Reset();
	for (auto& Member : Members) Member.Stir = Random.FRandRange(0.1f, 3.f);
}

FVector2D FFaunaGroupSim::GetCentre() const
{
	if (Members.IsEmpty()) return FVector2D::ZeroVector;
	auto Sum = FVector2D::ZeroVector;
	for (const auto& Member : Members) Sum += Member.Position;
	return Sum / Members.Num();
}

bool FFaunaGroupSim::IsAlarmed() const
{
	for (const auto& Member : Members) if (Member.Startle >= 0.f || (Member.IsGettingAway() && !bLeaving)) return true;
	return false;
}

FVector2D FFaunaGroupSim::PointOn(const FFaunaGround& InGround, const FIntPoint& InTile)
{
	const auto& Layout = InGround.Grid.GetLayout();
	const float Reach = FaunaSimPrivate::TileJitter * Layout.TileSize;
	const float X = Random.FRandRange(-Reach, Reach);
	const float Y = Random.FRandRange(-Reach, Reach);
	return FVector2D(Layout.TileCenter(InTile)) + FVector2D(X, Y);
}

FIntPoint FFaunaGroupSim::TileOf(const FFaunaGround& InGround, const FVector2D& InPosition) const
{
	return InGround.Grid.GetLayout().WorldToTile(FVector(InPosition, 0.0));
}

bool FFaunaGroupSim::IsByFarmer(const FFaunaGround& InGround, const FFaunaMember& InMember, const FIntPoint& InTile) const
{
	if (!Farmer) return false;
	// One that is near already can still walk off.
	const auto Closest = FMath::Min<double>(GetKind().WalkScare, FVector2D::Distance(InMember.Position, *Farmer));
	return FVector2D::Distance(FVector2D(InGround.Grid.GetLayout().TileCenter(InTile)), *Farmer) < Closest;
}

bool FFaunaGroupSim::IsGoodStop(const FFaunaGround& InGround, const FIntPoint& InTile) const
{
	const auto& Kind = GetKind();
	if (!FaunaGround::CanStand(InGround, InTile, FaunaPlaces::GetFooting(Kind))) return false;
	return Kind.Water != EFaunaWater::Shore || FaunaGround::HasWaterBeside(InGround, InTile);
}
