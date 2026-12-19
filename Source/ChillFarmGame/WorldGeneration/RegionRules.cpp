#include "RegionRules.h"

#include "TileGridLayout.h"

#include "Async/ParallelFor.h"


namespace RegionRules
{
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
		Neutral.TreeLine = Neutral.BroadleafLimit = Neutral.SnowLine = 255;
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
				const auto Next = Share * FMath::SmoothStep(-HalfBlend, HalfBlend, Along - Bands[I].Start);
				if (Remaining > Next) Visit(Bands[I - 1].Id, Remaining - Next);
				if (Next <= 0.f) return;
				Remaining = Next;
			}
			Visit(Bands.Last().Id, Remaining);
		};
		const auto Across = Upland.IsEmpty() ? 0.f : FMath::SmoothStep(-HalfBlend, HalfBlend, Divide[Y] - X);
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
		TArray<FRidge> Ridges;
		const auto Add = [&Ridges](FVector2f Start, FVector2f End, float Width, float Strength)
		{
			const auto Delta = End - Start;
			Ridges.Add({ Start, Delta, 1.f / FMath::Max(1.f, Delta.SizeSquared()), Width, Strength });
		};

		const auto Scale = Size.X / 1024.f;
		auto Last = FVector2f(Sample(Stream, 55.f, 185.f) * Scale, -50.f);
		const int32 Spacing = FMath::Max(1, FMath::RoundToInt32(Settings.RidgeSpacing));
		for (int32 Row = 0; Row <= Size.Y + Spacing / 2; Row += Spacing)
		{
			const auto Y = Row + Sample(Stream, -48.f, 48.f);
			const auto Root = FVector2f(Sample(Stream, 70.f, 208.f) * Scale, Y);
			const auto ElbowX = Sample(Stream, 255.f, 330.f) * Scale;
			const auto Elbow = FVector2f(ElbowX, Y + Sample(Stream, -75.f, 75.f));
			const auto TipX = Sample(Stream, 375.f, 487.f) * Scale;
			const auto Tip = FVector2f(TipX, Y + Sample(Stream, -55.f, 55.f));
			Add(Last, Root, 105.f, 1.f);
			Add(Root, Elbow, 88.f, 1.f);
			Add(Elbow, Tip, 71.f, 0.91f);
			const auto Side = Stream.FRand() < 0.5f ? -1.f : 1.f;
			Add(Elbow, Elbow + FVector2f(Sample(Stream, -95.f, 100.f), Side * 118.f), 68.f, 0.82f);
			Add(Root, FVector2f(Sample(Stream, -62.f, 8.f), Y - Side * 100.f), 95.f, 0.92f);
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
		return Remaining * (0.32f + 0.68f * Remaining / Height);
	}

	// Stagger peaks along the spine. Valleys form between spurs before the flood runs.
	TArray<FCrest> MakeCrests(const FRandomStream& Stream, const FIntPoint& Size,
		const FRegionReliefSettings& Settings)
	{
		TArray<FCrest> Crests;
		const int32 Count = FMath::Max(1, FMath::RoundToInt32(Size.Y / Settings.PeakSpacing));
		const auto Span = static_cast<float>(Size.Y) / Count;
		const auto Scale = Size.X / 1024.f;
		auto Last = FVector2f::ZeroVector;
		auto LastHeight = 0.f;
		for (int32 I = 0; I < Count; ++I)
		{
			const auto X = Sample(Stream, 158.f, 365.f) * Scale;
			const auto Y = (I + Sample(Stream, 0.32f, 0.68f)) * Span;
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
				const auto Saddle = FMath::Lerp(Last, Peak, Sample(Stream, 0.37f, 0.63f))
					+ FVector2f(Sample(Stream, -65.f, 35.f), 0.f);
				const auto Pass = Sample(Stream, Settings.MinSaddle, Settings.MaxSaddle);
				Add(Last, LastHeight, Saddle, Pass);
				Add(Peak, Height, Saddle, Pass);
			}
			const auto Side = Sample(Stream, -86.f, 86.f);
			const auto Shoulder = Peak + FVector2f(Sample(Stream, 48.f, 90.f), Side);
			const auto Spur = Sample(Stream, 29.f, 48.f);
			Add(Peak, Height, Shoulder, Spur);
			Add(Shoulder, Spur, Shoulder + FVector2f(89.f, -0.65f * Side), 6.f);
			Add(Peak, Height, Peak + FVector2f(-154.f * Scale, Sample(Stream, -98.f, 98.f)), 18.f);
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
		const auto bRange = FMath::Min(Size.X, Size.Y) >= 300
			&& Map.Profiles.IsValidIndex(static_cast<int32>(ERegionId::Mountains));
		const auto bLarge = FMath::Min(Size.X, Size.Y) >= 1536;
		// Draw both ends independently of the terrain stream. Leave a stretch of
		// autumn facing the range between the two three-way junctions.
		const auto Bands = FRandomStream(Stream.GetInitialSeed() ^ 0x42414E44);
		const auto Dry = Sample(Bands, 0.565f, 0.735f);
		const auto Autumn = Sample(Bands, 0.31f, FMath::Min(0.50f, Dry - 0.18f));
		const auto DryStart = Size.Y * Dry;
		Field.Valley.Add({ ERegionId::Meadow, 0.f });
		if (bRange) Field.Upland.Add({ ERegionId::Mountains, 0.f });
		if (bLarge && Map.Profiles.IsValidIndex(static_cast<int32>(ERegionId::Autumn)))
		{
			Field.Valley.Add({ ERegionId::Autumn, Size.Y * Autumn });
		}
		const auto bDryEnd = bLarge && Map.Profiles.IsValidIndex(static_cast<int32>(ERegionId::Badlands));
		if (bDryEnd) Field.Upland.Add({ ERegionId::Badlands, DryStart });

		float P[9];
		for (auto& Angle : P) Angle = Sample(Stream, 0.f, 2.f * UE_PI);

		// Broad bends across each half of the map, with smaller, independent bends
		// along them. Reduce the swing near the divide to keep the junctions apart.
		const auto ValleyRate = Sample(Bands, 5.4f, 7.8f);
		const auto UplandRate = Sample(Bands, 5.4f, 7.8f);
		Field.Offsets.Reserve(Size.X);
		for (int32 X = 0; X < Size.X; ++X)
		{
			const auto T = 2.f * X / Size.X - 1.f;
			const auto Swing = 0.28f + 0.72f * FMath::SmoothStep(0.10f, 0.44f, FMath::Abs(T));
			const auto Offset = [&](float Rate, int32 Phase)
			{
				return Size.Y * Swing * (0.084f * FMath::Sin(T * Rate + P[Phase])
					+ 0.022f * FMath::Sin(T * 15.f + P[Phase + 1])
					+ 0.008f * FMath::Sin(T * 35.f + P[Phase + 2]));
			};
			Field.Offsets.Emplace(Offset(ValleyRate, 3), Offset(UplandRate, 6));
		}

		const int32 Rows = FMath::Max(1, FMath::RoundToInt32(Size.Y / 512.f));
		TArray<float> Divides;
		for (int32 Row = 0; Row < Rows; ++Row) Divides.Add(Size.X * 0.5f + Sample(Stream, -18.f, 18.f));

		const auto Rate = Sample(Bands, 0.007f, 0.010f);
		Field.Divide.Reserve(Size.Y);
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			if (bLarge)
			{
				// Use the full 88 m available on either side of the central cells.
				const auto Bend = Y * Rate + 0.8f * FMath::Sin(Y * 0.004f + P[1]);
				Field.Divide.Add(Size.X * 0.5f + 68.f * FMath::Sin(Bend + P[0])
					+ 14.f * FMath::Sin(Y * 0.019f + P[1]) + 5.f * FMath::Sin(Y * 0.043f + P[2]));
				continue;
			}
			const auto Row = FMath::Clamp(Y * static_cast<float>(Rows) / Size.Y - 0.5f, 0.f, Rows - 1.f);
			const int32 A = FMath::FloorToInt32(Row);
			const int32 B = FMath::Min(A + 1, Rows - 1);
			Field.Divide.Add(FMath::Lerp(Divides[A], Divides[B], FMath::SmoothStep(0.f, 1.f, Row - A))
				+ 47.f * FMath::Sin(Y * 0.006f + P[0]) + 17.f * FMath::Sin(Y * 0.017f + P[1])
				+ 6.f * FMath::Sin(Y * 0.043f + P[2]));
		}

		// Rows on several cores: a tile reads only the finished field and writes only its own weights.
		ParallelFor(TEXT("RegionWeights"), Size.Y, 16, [&](int32 Y)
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
		const auto U = X + 27.f * FMath::Sin(0.015f * Y + 0.005f * X + Phase[0])
			+ 9.f * FMath::Sin(0.043f * Y - 0.021f * X + Phase[1])
			+ 4.f * FMath::Sin(0.078f * X + 0.068f * Y + Phase[2]);
		const auto V = Y + 29.f * FMath::Sin(0.016f * X - 0.005f * Y + Phase[3])
			+ 11.f * FMath::Sin(0.024f * Y + 0.039f * X + Phase[4])
			+ 4.f * FMath::Sin(0.067f * Y - 0.073f * X + Phase[5]);
		const auto Point = FVector2f(U, V);
		auto RidgeHeight = 0.f;
		for (const auto& Ridge : Ridges) RidgeHeight = FMath::Max(RidgeHeight, Ridge.Relief(Point));

		const auto Rock = FMath::Lerp(FVector2f(X, Y), Point, Settings.CrestWarp);
		auto Alpine = 0.f;
		for (const auto& Crest : Crests) Alpine = FMath::Max(Alpine, Crest.Relief(Rock));
		const auto Folds = FMath::Sin(0.13f * U + 0.071f * V + Phase[0])
			+ 0.6f * FMath::Sin(0.19f * V - 0.11f * U + Phase[2]);
		const auto Relief = Settings.RidgeHeight * RidgeHeight + Alpine
			+ Settings.FoldHeight * Folds * FMath::SmoothStep(4.f, 35.f, Alpine);

		// The spurs die away before the far end of the range.
		const auto Distance = Field.Upland.Num() > 1 ? Field.Upland[1].Start - Field.Offsets[X].Y - Y
			: Settings.TaperDistance;
		return Relief * Settings.NoisePerLevel * FMath::SmoothStep(0.f, Settings.TaperDistance, Distance);
	}
}
