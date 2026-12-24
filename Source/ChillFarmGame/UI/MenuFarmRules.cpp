#include "MenuFarmRules.h"

#include "FarmCalendar.h"
#include "FishingFloat.h"
#include "TileGrid.h"


namespace MenuFarmRulesPrivate
{
	// The signpost against the farmer, in the scene's own axes: about half way to the camera, on the left.
	const FVector2D SignOffset(-460.0, -160.0);

	// The strip between the camera and the farmer that has to be free, in world units.
	constexpr double StripHalfWidth = 100.0;
	constexpr double StripStep = 50.0;

	// What the camera sees to each side of the scene's axis, in degrees: half of its 40, turned by CameraYaw.
	constexpr double ViewLeft = 28.0;
	constexpr double ViewRight = 12.0;

	// Kept free beside the view as far as the signpost: a trunk or a wall is wider than the middle of its tile.
	constexpr double ViewMargin = 150.0;

	// Crops this near the camera would fill the picture; those near the farmer belong in it.
	constexpr double CropFreeDistance = 450.0;

	// The land the picture is judged by, from the camera on.
	constexpr double SightDistance = 3000.0;
	constexpr double SightHalfAngle = 18.0;
	constexpr int32 EnoughSights = 10;

	// How far there should be land in the picture: beyond the map's edge is nothing.
	constexpr double LandDistance = 10000.0;
	constexpr double LandStep = 500.0;

	// More than everything else together: a view past the map's edge only when there is no other. Next to the edge a
	// little of the picture always reaches over it.
	constexpr double MostLand = 0.85;
	constexpr double MostLandWorth = 10.0;

	// A long cast over open water against one into a puddle.
	constexpr double CastWorth = 0.5;

	// Where a float shows on screen, to each side for each unit ahead: right of the planks, inside the picture.
	constexpr double FloatLeft = -0.1;
	constexpr double FloatRight = 0.3;

	// Kept clear of the farmer, with room for the line beside them, and of the bank, whose drawn edge is not quite its tiles'.
	constexpr double FarmerHalfWidth = 130.0;
	constexpr double BankMargin = 6.0;
	constexpr double FloatStep = 20.0;

	// The cosine of how far the farmer turns from the bank to cast, and the tiles before them that need not be water.
	constexpr double MinCastFacing = 0.5;
	constexpr double OverBank = 1.5;

	// Where the signpost is on screen (AMenuPlayerController::SpawnSign): how far ahead of the camera it stands, and
	// its left and right side for each unit ahead, with room for a leaning stalk.
	constexpr double SignAhead = 480.0;
	constexpr double SignLeft = -0.42;
	constexpr double SignRight = -0.07;

	// How far a line of sight drops for each unit ahead: to the lowest plank, and to the farmer's shins.
	constexpr double SignDrop = 0.2;
	constexpr double FarmerDrop = 0.09;

	// Nothing tall right before the lens either.
	constexpr double LensAhead = 250.0;
	constexpr double LensHeight = 45.0;

	// Until the sun is high enough to light the land.
	constexpr float HoursAfterSunrise = 1.5f;

	// What a tile further from the player costs a view.
	constexpr double DistanceCost = 0.04;

	// The farmer looks a little towards the camera: the cosine between their look and the camera's.
	constexpr double BestFacing = -0.5;

	FVector2D ToWorld(const FTileGridLayout& InLayout, const FIntPoint& InTile, double InYaw, const FVector2D& InOffset)
	{
		return FVector2D(InLayout.TileCenter(InTile)) + InOffset.GetRotated(InYaw);
	}

	// Ground that neither hides the farmer nor has anything on it. Lower ground and water are fine to look over.
	bool IsOpen(const FMenuFarmGround& InGround, const FIntPoint& InTile, int32 InLevel)
	{
		const auto* Tile = InGround.Grid.FindTile(InTile);
		return Tile && Tile->IsGenerated() && TileData::GetTopLevel(*Tile) <= InLevel && !Tile->HasFlag(ETileFlags::Occupied);
	}

	// The share of the picture's ground that is there, 0 to 1.
	double GetLandShare(const FMenuFarmGround& InGround, const FVector2D& InCamera, const FVector2D& InForward)
	{
		int32 Samples = 0;
		int32 Land = 0;
		for (const auto Angle : { -SightHalfAngle, 0.0, SightHalfAngle })
		{
			const auto Way = InForward.GetRotated(Angle);
			for (auto Distance = LandStep; Distance <= LandDistance; Distance += LandStep)
			{
				const auto* Tile = InGround.Grid.FindTile(InGround.Grid.GetLayout().WorldToTile(FVector(InCamera + Way * Distance, 0.0)));
				++Samples;
				if (Tile && Tile->IsGenerated()) ++Land;
			}
		}
		return static_cast<double>(Land) / Samples;
	}

	double ScoreView(const FMenuFarmGround& InGround, const FIntPoint& InTile, const FIntPoint& InLook, double InYaw)
	{
		const auto& Layout = InGround.Grid.GetLayout();
		const auto Camera = ToWorld(Layout, InTile, InYaw, FVector2D(MenuFarmRules::CameraOffset));
		const auto Forward = FVector2D(1.0, 0.0).GetRotated(InYaw + MenuFarmRules::CameraYaw);
		const auto MinCosine = FMath::Cos(FMath::DegreesToRadians(SightHalfAngle));

		int32 Seen = 0;
		for (const auto& Sight : InGround.Sights)
		{
			const auto Way = FVector2D(Layout.TileCenter(Sight)) - Camera;
			const auto Distance = Way.Size();
			if (Distance > UE_KINDA_SMALL_NUMBER && Distance <= SightDistance && (Way | Forward) >= Distance * MinCosine) ++Seen;
		}
		const auto Land = GetLandShare(InGround, Camera, Forward);
		const auto Shown = static_cast<double>(FMath::Min(Seen, EnoughSights)) / EnoughSights + Land + (Land >= MostLand ? MostLandWorth : 0.0);
		if (InLook == FIntPoint::ZeroValue) return Shown;

		const auto Facing = FVector2D(InLook).GetSafeNormal() | Forward;
		const auto Cast = static_cast<double>(MenuFarmRules::GetCastLength(InGround.Grid, InTile, InLook)) / MenuFarmRules::MaxCast;
		return Shown + 1.0 - FMath::Abs(Facing - BestFacing) + Cast * CastWorth;
	}

	TOptional<FMenuFarmView> FindViewWithin(const FMenuFarmGround& InGround, const FIntPoint& InPlayer, int32 InRadius);
}


float MenuFarmRules::GetShownTimeOfDay01(float InSaved, float InSunriseHour)
{
	const auto Hour = InSunriseHour + MenuFarmRulesPrivate::HoursAfterSunrise;
	const auto Light = (Hour - FarmCalendar::DayStartHour) / (FarmCalendar::DayEndHour - FarmCalendar::DayStartHour);
	return FMath::Max(InSaved, Light);
}

bool MenuFarmRules::CanStand(const FMenuFarmGround& InGround, const FIntPoint& InTile)
{
	const auto* Tile = InGround.Grid.FindTile(InTile);
	if (!Tile || !Tile->IsGenerated() || Tile->IsWater() || Tile->IsSlope()) return false;
	if (InGround.Bridges.Contains(InTile)) return false;
	return !Tile->HasFlag(ETileFlags::Occupied) && !InGround.Crops.Contains(InTile) && !InGround.Weeds.Contains(InTile);
}

bool MenuFarmRules::IsClear(const FMenuFarmGround& InGround, const FIntPoint& InTile, double InYaw)
{
	using namespace MenuFarmRulesPrivate;
	const auto& Layout = InGround.Grid.GetLayout();
	const auto* Stand = InGround.Grid.FindTile(InTile);
	if (!Stand) return false;
	const int32 Level = Stand->Height;
	const auto TileAt = [&](const FVector2D& InOffset) { return Layout.WorldToTile(FVector(ToWorld(Layout, InTile, InYaw, InOffset), 0.0)); };

	for (auto X = CameraOffset.X; X < 0.0; X += StripStep)
	{
		for (const auto Y : { -StripHalfWidth, 0.0, StripHalfWidth })
		{
			const auto Tile = TileAt(FVector2D(X, Y));
			if (!IsOpen(InGround, Tile, Level)) return false;
			if (X - CameraOffset.X <= CropFreeDistance && InGround.Crops.Contains(Tile)) return false;
			if (InGround.Weeds.Contains(Tile)) return false;
		}
	}

	// The whole view up to the signpost, so nothing stands before the planks.
	for (auto X = CameraOffset.X; X <= SignOffset.X; X += StripStep)
	{
		const auto Depth = X - CameraOffset.X;
		const auto Left = -Depth * FMath::Tan(FMath::DegreesToRadians(ViewLeft)) - ViewMargin;
		const auto Right = Depth * FMath::Tan(FMath::DegreesToRadians(ViewRight)) + ViewMargin;
		for (auto Y = Left; Y <= Right; Y += StripStep)
		{
			const auto Tile = TileAt(FVector2D(X, Y));
			if (!IsOpen(InGround, Tile, Level) || InGround.Weeds.Contains(Tile)) return false;
		}
	}

	// A giant crop hides everything behind it, so none in the picture before the farmer.
	if (!InGround.Giants.IsEmpty())
	{
		for (auto X = CameraOffset.X; X < 0.0; X += StripStep)
		{
			const auto Depth = X - CameraOffset.X;
			const auto Left = -Depth * FMath::Tan(FMath::DegreesToRadians(ViewLeft)) - ViewMargin;
			const auto Right = Depth * FMath::Tan(FMath::DegreesToRadians(ViewRight)) + ViewMargin;
			for (auto Y = Left; Y <= Right; Y += StripStep)
			{
				if (InGround.Giants.Contains(TileAt(FVector2D(X, Y)))) return false;
			}
		}
	}

	// A crown reaches over its neighbours, and the camera must not be in one.
	const auto Camera = TileAt(FVector2D(CameraOffset));
	for (int32 Y = -1; Y <= 1; ++Y)
	{
		for (int32 X = -1; X <= 1; ++X) if (!IsOpen(InGround, Camera + FIntPoint(X, Y), Level)) return false;
	}

	// The signpost stands on the ground, so it needs some at the farmer's height.
	const auto Sign = TileAt(SignOffset);
	return CanStand(InGround, Sign) && InGround.Grid.GetTile(Sign).Height == Level;
}

TOptional<double> MenuFarmRules::GetCoverLimit(const FVector2D& InFromCamera)
{
	using namespace MenuFarmRulesPrivate;
	const auto Ahead = InFromCamera.X;
	const auto Side = InFromCamera.Y;
	if (Ahead <= 0.0) return {};

	TOptional<double> Limit;
	const auto Lower = [&Limit](double InHeight) { Limit = FMath::Min(InHeight, Limit.Get(InHeight)); };
	if (Ahead < LensAhead) Lower(LensHeight);
	if (Ahead < SignAhead && Side > Ahead * SignLeft - StripStep && Side < Ahead * SignRight + StripStep) Lower(CameraOffset.Z - Ahead * SignDrop);

	// The farmer stands on the scene's axis, which the camera is turned away from.
	const auto OnAxis = InFromCamera.GetRotated(CameraYaw);
	if (OnAxis.X < -CameraOffset.X + StripStep && FMath::Abs(OnAxis.Y) < StripHalfWidth) Lower(CameraOffset.Z - Ahead * FarmerDrop);
	return Limit;
}

TOptional<double> MenuFarmRules::GetCoverLimit(const FVector2D& InPlace, const FVector2D& InFarmer, double InYaw)
{
	const auto Camera = InFarmer + FVector2D(CameraOffset).GetRotated(InYaw);
	return GetCoverLimit((InPlace - Camera).GetRotated(-InYaw - CameraYaw));
}

int32 MenuFarmRules::GetCastLength(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InLook)
{
	int32 Length = 0;
	while (Length < MaxCast)
	{
		const auto* Tile = InGrid.FindTile(InTile + InLook * (Length + 1));
		if (!Tile || !Tile->IsWater()) break;
		++Length;
	}
	return Length;
}

bool MenuFarmRules::IsFloatSeen(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InCast, double InYaw)
{
	using namespace MenuFarmRulesPrivate;
	const auto* Stand = InGrid.FindTile(InTile);
	const auto* Water = InGrid.FindTile(InCast);
	if (!Stand || !Water || !Water->IsWater()) return false;

	const auto& Layout = InGrid.GetLayout();
	const auto Camera = FVector(ToWorld(Layout, InTile, InYaw, FVector2D(CameraOffset)), Layout.LevelToZ(Stand->Height) + CameraOffset.Z);
	const auto Way = AFishingFloat::GetWaterPlace(InGrid, InCast) - Camera;

	const auto OnAxis = FVector2D(Way).GetRotated(-InYaw);
	if (OnAxis.X <= 0.0 || FMath::Abs(OnAxis.Y) * -CameraOffset.X < OnAxis.X * FarmerHalfWidth) return false;
	const auto OnScreen = OnAxis.GetRotated(-CameraYaw);
	if (OnScreen.Y < OnScreen.X * FloatLeft || OnScreen.Y > OnScreen.X * FloatRight) return false;

	const auto Distance = FVector2D(Way).Size();
	for (auto Along = FloatStep; Along < Distance; Along += FloatStep)
	{
		const auto Point = Camera + Way * (Along / Distance);
		const auto* Tile = InGrid.FindTile(Layout.WorldToTile(Point));
		if (!Tile || !Tile->IsGenerated() || Tile->HasFlag(ETileFlags::Occupied)) return false;
		if (Tile->IsWater() && Tile->Height <= Water->Height) continue;
		if (Point.Z < Layout.LevelToZ(TileData::GetTopLevel(*Tile)) + BankMargin) return false;
	}
	return true;
}

TOptional<FIntPoint> MenuFarmRules::FindSeenCast(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InLook, double InYaw)
{
	using namespace MenuFarmRulesPrivate;
	const auto IsOpenWater = [&InGrid, &InTile](const FVector2D& InWay, double InLength)
	{
		// The line leaves the rod high above the first tiles.
		for (auto Along = OverBank; Along < InLength; Along += 0.5)
		{
			const auto Point = FVector2D(InTile) + InWay * (Along / InLength);
			const auto* Tile = InGrid.FindTile(FIntPoint(FMath::RoundToInt32(Point.X), FMath::RoundToInt32(Point.Y)));
			if (!Tile || !Tile->IsWater()) return false;
		}
		return true;
	};

	TOptional<FIntPoint> Best;
	double BestLength = MaxSeenCast;
	for (int32 Y = -MaxSeenCast; Y <= MaxSeenCast; ++Y)
	{
		for (int32 X = -MaxSeenCast; X <= MaxSeenCast; ++X)
		{
			const auto Way = FVector2D(X, Y);
			const auto Length = Way.Size();
			if (Length < 1.0 || Length >= BestLength || (Way | FVector2D(InLook)) < Length * MinCastFacing) continue;

			const auto Cast = InTile + FIntPoint(X, Y);
			if (!IsFloatSeen(InGrid, InTile, Cast, InYaw) || !IsOpenWater(Way, Length)) continue;
			Best = Cast;
			BestLength = Length;
		}
	}
	return Best;
}

FIntPoint MenuFarmRules::GetCastTile(const FTileGrid& InGrid, const FIntPoint& InTile, const FIntPoint& InLook, double InYaw)
{
	return FindSeenCast(InGrid, InTile, InLook, InYaw).Get(InTile + InLook * GetCastLength(InGrid, InTile, InLook));
}

TOptional<FMenuFarmView> MenuFarmRulesPrivate::FindViewWithin(const FMenuFarmGround& InGround, const FIntPoint& InPlayer, int32 InRadius)
{
	using namespace MenuFarmRules;

	// Every place and what can be done there, nearest first within each activity.
	TArray<FMenuFarmView> Places;
	for (int32 Y = -InRadius; Y <= InRadius; ++Y)
	{
		for (int32 X = -InRadius; X <= InRadius; ++X)
		{
			FMenuFarmView Place;
			Place.Tile = InPlayer + FIntPoint(X, Y);
			if (!CanStand(InGround, Place.Tile)) continue;

			Places.Add(Place);
			for (const auto& Offset : FTileGrid::GetCardinalOffsets())
			{
				Place.Look = Offset;
				const auto Beside = Place.Tile + Offset;
				const auto* Tile = InGround.Grid.FindTile(Beside);
				const auto* bRipe = InGround.Crops.Find(Beside);
				if (bRipe && !*bRipe && InGround.bRaining) continue;
				if (!bRipe && (!Tile || !Tile->IsWater() || InGround.Bridges.Contains(Beside))) continue;

				Place.Activity = !bRipe ? EMenuActivity::Shore : *bRipe ? EMenuActivity::Harvest : EMenuActivity::Water;
				Places.Add(Place);
			}
		}
	}
	const auto DistanceTo = [&InPlayer](const FMenuFarmView& InPlace) { return FVector2D(InPlace.Tile - InPlayer).Size(); };
	Places.StableSort([&DistanceTo](const FMenuFarmView& A, const FMenuFarmView& B)
	{
		return A.Activity != B.Activity ? A.Activity < B.Activity : DistanceTo(A) < DistanceTo(B);
	});

	TOptional<FMenuFarmView> Best;
	auto BestScore = 0.0;
	for (auto Place : Places)
	{
		if (Best && Place.Activity != Best->Activity) break;

		for (int32 Direction = 0; Direction < NumDirections; ++Direction)
		{
			Place.Yaw = Direction * 360.0 / NumDirections;
			if (!IsClear(InGround, Place.Tile, Place.Yaw)) continue;
			// A line that ends behind the bank looks broken: rather rest by narrow water than fish in it.
			if (Place.Activity == EMenuActivity::Shore)
			{
				const auto Cast = FindSeenCast(InGround.Grid, Place.Tile, Place.Look, Place.Yaw);
				if (!Cast || InGround.Bridges.Contains(*Cast)) continue;
			}

			const auto Score = MenuFarmRulesPrivate::ScoreView(InGround, Place.Tile, Place.Look, Place.Yaw)
				- DistanceTo(Place) * MenuFarmRulesPrivate::DistanceCost;
			if (Best && Score <= BestScore) continue;
			Best = Place;
			BestScore = Score;
		}
	}
	return Best;
}

TOptional<FMenuFarmView> MenuFarmRules::FindView(const FMenuFarmGround& InGround, const FIntPoint& InPlayer)
{
	using namespace MenuFarmRulesPrivate;
	auto Best = FindViewWithin(InGround, InPlayer, SearchRadius);
	if (!Best && !InGround.Giants.IsEmpty()) Best = FindViewWithin(InGround, InPlayer, WideSearchRadius);
	if (Best || (InGround.Weeds.IsEmpty() && InGround.Giants.IsEmpty())) return Best;

	// Weeds or giant crops on every side: better a farmer among them than no farm. The weeds are let in first.
	auto Overgrown = InGround;
	if (Overgrown.Weeds.IsEmpty()) Overgrown.Giants.Reset();
	else Overgrown.Weeds.Reset();
	return FindView(Overgrown, InPlayer);
}
