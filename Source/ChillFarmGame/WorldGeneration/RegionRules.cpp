#include "RegionRules.h"

#include "TileAlgorithms.h"
#include "TileGridLayout.h"

#include "Async/ParallelFor.h"


namespace RegionRules
{
	constexpr float ReliefReferenceWidthTiles = 1024.f;

	FMap::FMap()
	{
		auto& Neutral = Profiles.AddDefaulted_GetRef();
		Neutral.bUseBiomeSettings = true;
		Neutral.bUseSeaLevel = true;
		Neutral.MaxLedgeStep = 0;
		Neutral.PreferredRiverSpan = 0;
		Neutral.SourceDensityScale = 1.f;
		Neutral.SourceSpacing = Neutral.StreamLength = Neutral.PondSpacing = 0;
		Neutral.LargeLakeDensity = Neutral.PondDensity = 0.f;
		Neutral.Tilt = 0.f;
		Neutral.DetailAmount = 0.f;
		Neutral.TreeDensity = 1.f;
		constexpr int32 NeutralElevationLimitLevels = 255;
		Neutral.TreeLine = Neutral.BroadleafLimit = Neutral.SnowLine = NeutralElevationLimitLevels;
		Neutral.MaxLakeSize = Neutral.MaxStraightRun = 0;
		Neutral.bKeepLandConnected = false;
	}

	TArray<FRegionSettings> BuiltInProfiles()
	{
		TArray<FRegionSettings> Profiles;
		Profiles.SetNum(static_cast<int32>(ERegionId::Count));
		auto& Meadow = Profiles[static_cast<int32>(ERegionId::Meadow)];
		Meadow.bPreferFarm = true;
		auto& Mountains = Profiles[static_cast<int32>(ERegionId::Mountains)];
		Mountains.BaseLevel = 2.f;
		Mountains.HeightScale = 1.5f;
		Mountains.ReliefAmount = 2.5f;
		Mountains.MaxLedgeStep = 3;
		Mountains.MaxLevel = 100;
		Mountains.MaxLakeSize = 400;
		Mountains.LargeLakeDensity = 0.f;
		Mountains.TreeDensity = 1.f;
		Mountains.Lowland = EBiomeType::Forest;
		Mountains.Upland = EBiomeType::Mountains;
		Mountains.UplandMoisture = 1.f;

		auto& Badlands = Profiles[static_cast<int32>(ERegionId::Badlands)];
		Badlands.Lowland = EBiomeType::Desert;
		Badlands.Upland = EBiomeType::Desert;
		Badlands.RiverAmount = 0.f;
		return Profiles;
	}

	FIntPoint FField::Tile(int32 X, int32 Y) const
	{
		switch (Turn)
		{
			case 1: return FIntPoint(Size.Y - 1 - Y, X);
			case 2: return FIntPoint(Size.X - 1 - X, Size.Y - 1 - Y);
			case 3: return FIntPoint(Y, Size.X - 1 - X);
			default: return FIntPoint(X, Y);
		}
	}

	constexpr auto HalfBlend = 66.f;

	// A smooth partition on each axis. At a junction split one side's share between
	// its neighbours, leaving the opposite side's influence unchanged.
	void FField::ForEachWeight(int32 X, int32 Y, TFunctionRef<void(ERegionId, float)> Visit) const
	{
		const auto AddSide = [&](const TArray<FBand>& Bands, float Along, float Share)
		{
			if (Share <= 0.f) return;
			auto Remaining = Share;
			for (int32 I = 1; I < Bands.Num(); ++I)
			{
				const auto Next = Share * FMath::SmoothStep(-HalfBlend, HalfBlend,
					Along - Bands[I].Start);
				if (Remaining > Next) Visit(Bands[I - 1].Id, Remaining - Next);
				if (Next <= 0.f) return;
				Remaining = Next;
			}
			Visit(Bands.Last().Id, Remaining);
		};
		const auto Across = Upland.IsEmpty() ? 0.f
			: FMath::SmoothStep(-HalfBlend, HalfBlend, Divide[Y] - X);
		AddSide(Valley, Y + Offsets[X].X, 1.f - Across);
		AddSide(Upland, Y + Offsets[X].Y, Across);
	}

	float FRidge::Relief(const FVector2f& Point) const
	{
		const auto Offset = Point - Start;
		const auto T = FMath::Clamp((Offset | Delta) * InverseLengthSquared, 0.f, 1.f);
		const auto DistanceSquared = (Offset - Delta * T).SizeSquared();
		if (DistanceSquared >= Width * Width) return 0.f;
		return Strength * (1.f - FMath::Sqrt(DistanceSquared) / Width);
	}

	float Sample(const FRandomStream& Stream, float Low, float High)
	{
		return FMath::Lerp(Low, High, Stream.FRand());
	}

	// One continuous divide with crooked arms towards the valley and shorter counter-spurs.
	// Use the highest profile at a fork, so junctions never pile up into a broad level cap.
	TArray<FRidge> MakeRidges(const FRandomStream& Stream, const FIntPoint& Size,
		const FRegionReliefSettings& Settings)
	{
		constexpr float RidgeStartMinXTiles = 55.f;
		constexpr float RidgeStartMaxXTiles = 185.f;
		constexpr float RidgeStartYTiles = -50.f;
		constexpr float RidgeRootJitterTiles = 48.f;
		constexpr float RidgeRootMinXTiles = 70.f;
		constexpr float RidgeRootMaxXTiles = 208.f;
		constexpr float RidgeElbowMinXTiles = 255.f;
		constexpr float RidgeElbowMaxXTiles = 330.f;
		constexpr float RidgeElbowJitterTiles = 75.f;
		constexpr float RidgeTipMinXTiles = 375.f;
		constexpr float RidgeTipMaxXTiles = 487.f;
		constexpr float RidgeTipJitterTiles = 55.f;
		constexpr float RidgeSpineWidthTiles = 105.f;
		constexpr float RidgeArmWidthTiles = 88.f;
		constexpr float RidgeTipWidthTiles = 71.f;
		constexpr float RidgeTipStrength = 0.91f;
		constexpr float NegativeSpurSideChance = 0.5f;
		constexpr float ElbowSpurMinOffsetXTiles = -95.f;
		constexpr float ElbowSpurMaxOffsetXTiles = 100.f;
		constexpr float ElbowSpurOffsetYTiles = 118.f;
		constexpr float ElbowSpurWidthTiles = 68.f;
		constexpr float ElbowSpurStrength = 0.82f;
		constexpr float RootSpurMinXTiles = -62.f;
		constexpr float RootSpurMaxXTiles = 8.f;
		constexpr float RootSpurOffsetYTiles = 100.f;
		constexpr float RootSpurWidthTiles = 95.f;
		constexpr float RootSpurStrength = 0.92f;

		TArray<FRidge> Ridges;
		const auto Add = [&Ridges](FVector2f Start, FVector2f End, float Width, float Strength)
		{
			const auto Delta = End - Start;
			Ridges.Add({ Start, Delta, 1.f / FMath::Max(1.f, Delta.SizeSquared()), Width, Strength });
		};

		const auto Scale = Size.X / ReliefReferenceWidthTiles;
		auto Last = FVector2f(Sample(Stream, RidgeStartMinXTiles, RidgeStartMaxXTiles) * Scale, RidgeStartYTiles);
		const int32 Spacing = FMath::Max(1, FMath::RoundToInt32(Settings.RidgeSpacing));
		for (int32 Row = 0; Row <= Size.Y + Spacing / 2; Row += Spacing)
		{
			const auto Y = Row + Sample(Stream, -RidgeRootJitterTiles, RidgeRootJitterTiles);
			const auto Root = FVector2f(Sample(Stream, RidgeRootMinXTiles, RidgeRootMaxXTiles) * Scale, Y);
			const auto ElbowX = Sample(Stream, RidgeElbowMinXTiles, RidgeElbowMaxXTiles) * Scale;
			const auto Elbow = FVector2f(ElbowX, Y + Sample(Stream, -RidgeElbowJitterTiles, RidgeElbowJitterTiles));
			const auto TipX = Sample(Stream, RidgeTipMinXTiles, RidgeTipMaxXTiles) * Scale;
			const auto Tip = FVector2f(TipX, Y + Sample(Stream, -RidgeTipJitterTiles, RidgeTipJitterTiles));
			Add(Last, Root, RidgeSpineWidthTiles, 1.f);
			Add(Root, Elbow, RidgeArmWidthTiles, 1.f);
			Add(Elbow, Tip, RidgeTipWidthTiles, RidgeTipStrength);
			const auto Side = Stream.FRand() < NegativeSpurSideChance ? -1.f : 1.f;
			Add(Elbow, Elbow + FVector2f(Sample(Stream, ElbowSpurMinOffsetXTiles, ElbowSpurMaxOffsetXTiles),
				Side * ElbowSpurOffsetYTiles), ElbowSpurWidthTiles, ElbowSpurStrength);
			Add(Root, FVector2f(Sample(Stream, RootSpurMinXTiles, RootSpurMaxXTiles), Y - Side * RootSpurOffsetYTiles),
				RootSpurWidthTiles, RootSpurStrength);
			Last = Root;
		}
		return Ridges;
	}

	float FCrest::Relief(const FVector2f& Point) const
	{
		const auto Offset = Point - Start;
		const auto Along = FMath::Clamp(Offset | Axis, 0.f, Length);
		const auto Height = Peak - Fall * Along;
		const auto Across = (Offset - Axis * Along).SizeSquared() * Grade * Grade;
		if (Across >= Height * Height) return 0.f;
		const auto Remaining = Height - FMath::Sqrt(Across);
		constexpr float CrestFalloffLinearWeight = 0.32f;
		constexpr float CrestFalloffQuadraticWeight = 0.68f;
		return Remaining * (CrestFalloffLinearWeight + CrestFalloffQuadraticWeight * Remaining / Height);
	}

	// Stagger peaks along the spine. Valleys form between spurs before the flood runs.
	TArray<FCrest> MakeCrests(const FRandomStream& Stream, const FIntPoint& Size,
		const FRegionReliefSettings& Settings)
	{
		constexpr float PeakMinXTiles = 158.f;
		constexpr float PeakMaxXTiles = 365.f;
		constexpr float PeakMinSpanFraction = 0.32f;
		constexpr float PeakMaxSpanFraction = 0.68f;
		constexpr float SaddleMinSpanFraction = 0.37f;
		constexpr float SaddleMaxSpanFraction = 0.63f;
		constexpr float SaddleMinOffsetXTiles = -65.f;
		constexpr float SaddleMaxOffsetXTiles = 35.f;
		constexpr float ShoulderJitterYTiles = 86.f;
		constexpr float ShoulderMinOffsetXTiles = 48.f;
		constexpr float ShoulderMaxOffsetXTiles = 90.f;
		constexpr float ShoulderMinLevel = 29.f;
		constexpr float ShoulderMaxLevel = 48.f;
		constexpr float ShoulderSpurOffsetXTiles = 89.f;
		constexpr float ShoulderSpurYScale = 0.65f;
		constexpr float ShoulderSpurEndLevel = 6.f;
		constexpr float BackSpurOffsetXTiles = -154.f;
		constexpr float BackSpurJitterYTiles = 98.f;
		constexpr float BackSpurEndLevel = 18.f;

		TArray<FCrest> Crests;
		const int32 Count = FMath::Max(1, FMath::RoundToInt32(Size.Y / Settings.PeakSpacing));
		const auto Span = static_cast<float>(Size.Y) / Count;
		const auto Scale = Size.X / ReliefReferenceWidthTiles;
		auto Last = FVector2f::ZeroVector;
		auto LastHeight = 0.f;
		for (int32 I = 0; I < Count; ++I)
		{
			const auto X = Sample(Stream, PeakMinXTiles, PeakMaxXTiles) * Scale;
			const auto Y = (I + Sample(Stream, PeakMinSpanFraction, PeakMaxSpanFraction)) * Span;
			const auto Peak = FVector2f(X, Y);
			const auto Height = Sample(Stream, Settings.MinPeak, Settings.MaxPeak);
			const auto Add = [&](FVector2f Start, float Top, FVector2f End, float Bottom)
			{
				const auto Length = FMath::Max(1.f, (End - Start).Size());
				Crests.Add({ Start, (End - Start) / Length, Length, Top, (Top - Bottom) / Length,
					Sample(Stream, Settings.MinGrade, Settings.MaxGrade) });
			};
			if (I)
			{
				const auto Saddle = FMath::Lerp(Last, Peak,
					Sample(Stream, SaddleMinSpanFraction, SaddleMaxSpanFraction))
					+ FVector2f(Sample(Stream, SaddleMinOffsetXTiles, SaddleMaxOffsetXTiles), 0.f);
				const auto Pass = Sample(Stream, Settings.MinSaddle, Settings.MaxSaddle);
				Add(Last, LastHeight, Saddle, Pass);
				Add(Peak, Height, Saddle, Pass);
			}
			const auto Side = Sample(Stream, -ShoulderJitterYTiles, ShoulderJitterYTiles);
			const auto Shoulder = Peak + FVector2f(
				Sample(Stream, ShoulderMinOffsetXTiles, ShoulderMaxOffsetXTiles), Side);
			const auto Spur = Sample(Stream, ShoulderMinLevel, ShoulderMaxLevel);
			Add(Peak, Height, Shoulder, Spur);
			Add(Shoulder, Spur, Shoulder + FVector2f(ShoulderSpurOffsetXTiles, -ShoulderSpurYScale * Side),
				ShoulderSpurEndLevel);
			Add(Peak, Height, Peak + FVector2f(BackSpurOffsetXTiles * Scale,
				Sample(Stream, -BackSpurJitterYTiles, BackSpurJitterYTiles)), BackSpurEndLevel);
			Last = Peak;
			LastHeight = Height;
		}
		return Crests;
	}

	FMap Generate(const FTileGridLayout& InLayout, FRandomStream Stream, TArray<FRegionSettings> Profiles)
	{
		FMap Map;
		if (InLayout.IsEmpty() || Profiles.IsEmpty()) return Map;
		if (Profiles.Num() > static_cast<int32>(ERegionId::Count)) return Map;
		Map.Profiles = MoveTemp(Profiles);
		Map.Tiles.SetNum(InLayout.NumTiles());

		const int32 Turn = Stream.RandRange(0, 3);
		const auto Size = Turn % 2 ? FIntPoint(InLayout.Size.Y, InLayout.Size.X) : InLayout.Size;
		auto& Field = Map.Field;
		Field.Size = Size;
		Field.Turn = Turn;
		constexpr int32 MinMountainMapSideTiles = 300;
		constexpr int32 MinFourRegionMapSideTiles = 1536;
		const auto bRange = FMath::Min(Size.X, Size.Y) >= MinMountainMapSideTiles
			&& Map.Profiles.IsValidIndex(static_cast<int32>(ERegionId::Mountains));
		const auto bLarge = FMath::Min(Size.X, Size.Y) >= MinFourRegionMapSideTiles;
		// Draw both ends independently of the terrain stream. Leave a stretch of
		// autumn facing the range between the two three-way junctions.
		constexpr int32 RegionBandSalt = 0x42414E44;
		constexpr float BadlandsStartMinFraction = 0.565f;
		constexpr float BadlandsStartMaxFraction = 0.735f;
		constexpr float AutumnStartMinFraction = 0.31f;
		constexpr float AutumnStartMaxFraction = 0.50f;
		constexpr float MinAutumnBadlandsGapFraction = 0.18f;
		const auto Bands = FRandomStream(Stream.GetInitialSeed() ^ RegionBandSalt);
		const auto Dry = Sample(Bands, BadlandsStartMinFraction, BadlandsStartMaxFraction);
		const auto Autumn = Sample(Bands, AutumnStartMinFraction,
			FMath::Min(AutumnStartMaxFraction, Dry - MinAutumnBadlandsGapFraction));
		const auto DryStart = Size.Y * Dry;
		Field.Valley.Add({ ERegionId::Meadow, 0.f });
		if (bRange) Field.Upland.Add({ ERegionId::Mountains, 0.f });
		if (bLarge && Map.Profiles.IsValidIndex(static_cast<int32>(ERegionId::Autumn)))
		{
			Field.Valley.Add({ ERegionId::Autumn, Size.Y * Autumn });
		}
		const auto bDryEnd = bLarge && Map.Profiles.IsValidIndex(static_cast<int32>(ERegionId::Badlands));
		if (bDryEnd) Field.Upland.Add({ ERegionId::Badlands, DryStart });

		constexpr int32 LayoutPhaseCount = 9;
		float P[LayoutPhaseCount];
		for (auto& Angle : P) Angle = Sample(Stream, 0.f, 2.f * UE_PI);

		// Broad bends across each half of the map, with smaller, independent bends
		// along them. Reduce the swing near the divide to keep the junctions apart.
		constexpr float BandBendMinRate = 5.4f;
		constexpr float BandBendMaxRate = 7.8f;
		constexpr float BandSwingBaseWeight = 0.28f;
		constexpr float BandSwingEdgeWeight = 0.72f;
		constexpr float BandSwingFadeStartFraction = 0.10f;
		constexpr float BandSwingFadeEndFraction = 0.44f;
		constexpr float BandBroadBendAmplitudeFraction = 0.084f;
		constexpr float BandMidBendAmplitudeFraction = 0.022f;
		constexpr float BandFineBendAmplitudeFraction = 0.008f;
		constexpr float BandMidBendRate = 15.f;
		constexpr float BandFineBendRate = 35.f;
		const auto ValleyRate = Sample(Bands, BandBendMinRate, BandBendMaxRate);
		const auto UplandRate = Sample(Bands, BandBendMinRate, BandBendMaxRate);
		Field.Offsets.Reserve(Size.X);
		for (int32 X = 0; X < Size.X; ++X)
		{
			const auto T = 2.f * X / Size.X - 1.f;
			const auto Swing = BandSwingBaseWeight
				+ BandSwingEdgeWeight * FMath::SmoothStep(BandSwingFadeStartFraction, BandSwingFadeEndFraction,
					FMath::Abs(T));
			const auto Offset = [&](float Rate, int32 Phase)
			{
				return Size.Y * Swing * (BandBroadBendAmplitudeFraction * FMath::Sin(T * Rate + P[Phase])
					+ BandMidBendAmplitudeFraction * FMath::Sin(T * BandMidBendRate + P[Phase + 1])
					+ BandFineBendAmplitudeFraction * FMath::Sin(T * BandFineBendRate + P[Phase + 2]));
			};
			Field.Offsets.Emplace(Offset(ValleyRate, 3), Offset(UplandRate, 6));
		}

		constexpr float DivideControlRowSpacingTiles = 512.f;
		constexpr float DivideControlJitterTiles = 18.f;
		constexpr float LargeDivideMinBendRatePerTile = 0.007f;
		constexpr float LargeDivideMaxBendRatePerTile = 0.010f;
		const int32 Rows = FMath::Max(1, FMath::RoundToInt32(Size.Y / DivideControlRowSpacingTiles));
		TArray<float> Divides;
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			Divides.Add(Size.X * 0.5f + Sample(Stream, -DivideControlJitterTiles, DivideControlJitterTiles));
		}

		const auto Rate = Sample(Bands, LargeDivideMinBendRatePerTile, LargeDivideMaxBendRatePerTile);
		Field.Divide.Reserve(Size.Y);
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			if (bLarge)
			{
				// Use the full 88 m available on either side of the central cells.
				constexpr float LargeDividePhaseSway = 0.8f;
				constexpr float LargeDividePhaseSwayRatePerTile = 0.004f;
				constexpr float LargeDivideBroadBendTiles = 68.f;
				constexpr float LargeDivideMidBendTiles = 14.f;
				constexpr float LargeDivideMidBendRatePerTile = 0.019f;
				constexpr float LargeDivideFineBendTiles = 5.f;
				constexpr float LargeDivideFineBendRatePerTile = 0.043f;
				const auto Bend = Y * Rate
					+ LargeDividePhaseSway * FMath::Sin(Y * LargeDividePhaseSwayRatePerTile + P[1]);
				Field.Divide.Add(Size.X * 0.5f + LargeDivideBroadBendTiles * FMath::Sin(Bend + P[0])
					+ LargeDivideMidBendTiles * FMath::Sin(Y * LargeDivideMidBendRatePerTile + P[1])
					+ LargeDivideFineBendTiles * FMath::Sin(Y * LargeDivideFineBendRatePerTile + P[2]));
				continue;
			}
			constexpr float SmallDivideBroadBendTiles = 47.f;
			constexpr float SmallDivideBroadBendRatePerTile = 0.006f;
			constexpr float SmallDivideMidBendTiles = 17.f;
			constexpr float SmallDivideMidBendRatePerTile = 0.017f;
			constexpr float SmallDivideFineBendTiles = 6.f;
			constexpr float SmallDivideFineBendRatePerTile = 0.043f;
			const auto Row = FMath::Clamp(Y * static_cast<float>(Rows) / Size.Y - 0.5f, 0.f, Rows - 1.f);
			const int32 A = FMath::FloorToInt32(Row);
			const int32 B = FMath::Min(A + 1, Rows - 1);
			Field.Divide.Add(FMath::Lerp(Divides[A], Divides[B], FMath::SmoothStep(0.f, 1.f, Row - A))
				+ SmallDivideBroadBendTiles * FMath::Sin(Y * SmallDivideBroadBendRatePerTile + P[0])
				+ SmallDivideMidBendTiles * FMath::Sin(Y * SmallDivideMidBendRatePerTile + P[1])
				+ SmallDivideFineBendTiles * FMath::Sin(Y * SmallDivideFineBendRatePerTile + P[2]));
		}

		// Rows on several cores: a tile reads only the finished field and writes only its own weights.
		ParallelFor(TEXT("RegionWeights"), Size.Y, TileAlgorithms::MinParallelRows, [&](int32 Y)
		{
			for (int32 X = 0; X < Size.X; ++X)
			{
				auto& Pair = Map.Tiles[InLayout.ToIndex(Field.Tile(X, Y))];
				auto First = 0.f, Second = 0.f;
				Field.ForEachWeight(X, Y, [&](ERegionId Id, float Weight)
				{
					Pair.Weights[static_cast<int32>(Id)] = Weight;
					if (Weight <= Second) return;
					Pair.Secondary = Id;
					Second = Weight;
					if (Second <= First) return;
					Swap(Pair.Primary, Pair.Secondary);
					Swap(First, Second);
				});
				if (Second == 0.f) Pair.Secondary = Pair.Primary;
				Pair.Blend = Second / (First + Second);
			}
		});
		return Map;
	}

	FRelief::FRelief(const FField& Field, FRandomStream Stream, const FRegionReliefSettings& InSettings)
		: Settings(InSettings)
	{
		if (Field.Size == FIntPoint::ZeroValue) return;
		for (auto& Angle : Phase) Angle = Sample(Stream, 0.f, 2.f * UE_PI);
		Ridges = MakeRidges(Stream, Field.Size, Settings);
		Crests = MakeCrests(Stream, Field.Size, Settings);
	}

	float FRelief::SampleAt(const FField& Field, int32 X, int32 Y) const
	{
		constexpr float WarpXBroadAmplitudeTiles = 27.f;
		constexpr float WarpXBroadRateYPerTile = 0.015f;
		constexpr float WarpXBroadRateXPerTile = 0.005f;
		constexpr float WarpXMidAmplitudeTiles = 9.f;
		constexpr float WarpXMidRateYPerTile = 0.043f;
		constexpr float WarpXMidRateXPerTile = 0.021f;
		constexpr float WarpXFineAmplitudeTiles = 4.f;
		constexpr float WarpXFineRateXPerTile = 0.078f;
		constexpr float WarpXFineRateYPerTile = 0.068f;
		constexpr float WarpYBroadAmplitudeTiles = 29.f;
		constexpr float WarpYBroadRateXPerTile = 0.016f;
		constexpr float WarpYBroadRateYPerTile = 0.005f;
		constexpr float WarpYMidAmplitudeTiles = 11.f;
		constexpr float WarpYMidRateYPerTile = 0.024f;
		constexpr float WarpYMidRateXPerTile = 0.039f;
		constexpr float WarpYFineAmplitudeTiles = 4.f;
		constexpr float WarpYFineRateYPerTile = 0.067f;
		constexpr float WarpYFineRateXPerTile = 0.073f;

		const auto U = X
			+ WarpXBroadAmplitudeTiles * FMath::Sin(WarpXBroadRateYPerTile * Y + WarpXBroadRateXPerTile * X + Phase[0])
			+ WarpXMidAmplitudeTiles * FMath::Sin(WarpXMidRateYPerTile * Y - WarpXMidRateXPerTile * X + Phase[1])
			+ WarpXFineAmplitudeTiles * FMath::Sin(WarpXFineRateXPerTile * X + WarpXFineRateYPerTile * Y + Phase[2]);
		const auto V = Y
			+ WarpYBroadAmplitudeTiles * FMath::Sin(WarpYBroadRateXPerTile * X - WarpYBroadRateYPerTile * Y + Phase[3])
			+ WarpYMidAmplitudeTiles * FMath::Sin(WarpYMidRateYPerTile * Y + WarpYMidRateXPerTile * X + Phase[4])
			+ WarpYFineAmplitudeTiles * FMath::Sin(WarpYFineRateYPerTile * Y - WarpYFineRateXPerTile * X + Phase[5]);
		const auto Point = FVector2f(U, V);
		auto RidgeHeight = 0.f;
		for (const auto& Ridge : Ridges) RidgeHeight = FMath::Max(RidgeHeight, Ridge.Relief(Point));

		const auto Rock = FMath::Lerp(FVector2f(X, Y), Point, Settings.CrestWarp);
		auto Alpine = 0.f;
		for (const auto& Crest : Crests) Alpine = FMath::Max(Alpine, Crest.Relief(Rock));
		constexpr float BroadFoldRateUPerTile = 0.13f;
		constexpr float BroadFoldRateVPerTile = 0.071f;
		constexpr float FineFoldWeight = 0.6f;
		constexpr float FineFoldRateVPerTile = 0.19f;
		constexpr float FineFoldRateUPerTile = 0.11f;
		constexpr float FoldFadeStartLevel = 4.f;
		constexpr float FoldFadeEndLevel = 35.f;
		const auto Folds = FMath::Sin(BroadFoldRateUPerTile * U + BroadFoldRateVPerTile * V + Phase[0])
			+ FineFoldWeight * FMath::Sin(FineFoldRateVPerTile * V - FineFoldRateUPerTile * U + Phase[2]);
		const auto Relief = Settings.RidgeHeight * RidgeHeight + Alpine
			+ Settings.FoldHeight * Folds * FMath::SmoothStep(FoldFadeStartLevel, FoldFadeEndLevel, Alpine);

		// The spurs die away before the far end of the range.
		const auto Distance = Field.Upland.Num() > 1 ? Field.Upland[1].Start - Field.Offsets[X].Y - Y
			: Settings.TaperDistance;
		return Relief * Settings.NoisePerLevel * FMath::SmoothStep(0.f, Settings.TaperDistance, Distance);
	}
}
