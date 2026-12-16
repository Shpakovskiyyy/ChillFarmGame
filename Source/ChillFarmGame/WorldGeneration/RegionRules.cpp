#include "RegionRules.h"

#include "TileGridLayout.h"


namespace RegionRules
{
	FRegionSettings Meadow()
	{
		return FRegionSettings();
	}

	FRegionSettings Mountains()
	{
		FRegionSettings Settings;
		Settings.BaseHeight = 2.83f;
		Settings.Roughness = 1.f;
		Settings.MaxLevel = 100;
		Settings.WaterLevel = 3;
		Settings.Lowland = EBiomeType::Forest;
		Settings.Upland = EBiomeType::Mountains;
		return Settings;
	}

	float MountainWeight(float InDistance)
	{
		return FMath::SmoothStep(-66.f, 66.f, InDistance);
	}

	// Work in coordinates across (X, downhill) and along (Y) the range. Rotate the whole
	// drainage basin together, including the outlets, when the seed changes.
	struct FFrame
	{
		FIntPoint Size;
		int32 Turn;

		FIntPoint Tile(int32 X, int32 Y) const
		{
			switch (Turn)
			{
				case 1: return FIntPoint(Size.Y - 1 - Y, X);
				case 2: return FIntPoint(Size.X - 1 - X, Size.Y - 1 - Y);
				case 3: return FIntPoint(Y, Size.X - 1 - X);
				default: return FIntPoint(X, Y);
			}
		}
	};

	struct FRidge
	{
		FVector2f Start;
		FVector2f Delta;
		float InverseLengthSquared;
		float Width;
		float Strength;

		float Relief(const FVector2f& Point) const
		{
			const auto Offset = Point - Start;
			const auto T = FMath::Clamp((Offset | Delta) * InverseLengthSquared, 0.f, 1.f);
			const auto DistanceSquared = (Offset - Delta * T).SizeSquared();
			if (DistanceSquared >= Width * Width) return 0.f;
			return Strength * (1.f - FMath::Sqrt(DistanceSquared) / Width);
		}
	};

	float Sample(const FRandomStream& Stream, float Low, float High)
	{
		return FMath::Lerp(Low, High, Stream.FRand());
	}

	// One continuous divide with crooked arms towards the valley and shorter counter-spurs.
	// Use the highest profile at a fork, so junctions never pile up into a broad level cap.
	TArray<FRidge> MakeRidges(const FRandomStream& Stream, const FIntPoint& Size)
	{
		TArray<FRidge> Ridges;
		const auto Add = [&Ridges](FVector2f Start, FVector2f End, float Width, float Strength)
		{
			const auto Delta = End - Start;
			Ridges.Add({ Start, Delta, 1.f / FMath::Max(1.f, Delta.SizeSquared()), Width, Strength });
		};

		const auto Scale = Size.X / 1024.f;
		auto Last = FVector2f(Sample(Stream, 55.f, 185.f) * Scale, -50.f);
		for (int32 Row = 0; Row <= Size.Y + 128; Row += 256)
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

	struct FSection
	{
		int32 Low;
		int32 High;
		bool bJoint = false;

		float Center() const { return (Low + High) * 0.5f; }
	};

	struct FChannel
	{
		int32 Source = 0;
		int32 Head = 0;
		int32 LakeLength = 0;
		int32 Flow = 1; // Number of springs feeding this cross section.
		int32 Joins = INDEX_NONE;
		TArray<float> Course; // Proposed centre at each downhill coordinate.
		TArray<FSection> Sections; // Wet intervals from Source up to the join or map edge.
	};

	// Cross the valley on broad swings, with shorter bends of independently chosen length
	// and depth. The last stretch of a tributary aims across its receiving channel.
	void PlotCourse(const FRandomStream& Stream, FChannel& Channel, int32 Length, float Target, int32 End)
	{
		auto& Course = Channel.Course;
		Course.Init(Channel.Head, Length);
		const int32 Start = Channel.Source + Channel.LakeLength;
		for (int32 X = Start; X < Length; ++X)
		{
			const auto T = static_cast<float>(X - Start) / FMath::Max(1, End - Start);
			Course[X] += (Target - Channel.Head) * T * FMath::SmoothStep(0.f, 0.36f, T);
		}

		const auto Meander = [&](int32 MinRun, int32 MaxRun, float Depth)
		{
			auto Offset = 0.f;
			for (int32 X = Start; X < Length;)
			{
				const int32 Run = Stream.RandRange(MinRun, MaxRun);
				const auto Next = Sample(Stream, -Depth, Depth);
				for (int32 I = 0; I < Run && X + I < Length; ++I)
				{
					const auto T = FMath::SmoothStep(0.f, static_cast<float>(Run), static_cast<float>(I));
					const auto Fade = FMath::SmoothStep(0.f, 70.f, static_cast<float>(End - X - I));
					Course[X + I] += FMath::Lerp(Offset, Next, T) * Fade;
				}
				Offset = Next;
				X += Run;
			}
		};
		Meander(96, 190, Sample(Stream, 68.f, 120.f));
		Meander(31, 82, Sample(Stream, 22.f, 48.f));
		Meander(16, 43, Sample(Stream, 6.f, 15.f));
	}

	// When the whole channel would cover the same line for 25 columns, deepen
	// a nearby bend. Spread the correction over a reach instead of kinking one bank.
	void ShapeBends(FChannel& Channel, bool bMain, int32 Limit)
	{
		auto& Course = Channel.Course;
		const int32 Start = Channel.Source + Channel.LakeLength;
		for (auto& Y : Course) Y = FMath::Clamp(Y, 30.f, Limit - 31.f);
		for (int32 X = Start + 24; X < Course.Num(); ++X)
		{
			const auto Lower = FMath::SmoothStep(0.52f * Course.Num(), 0.84f * Course.Num(), static_cast<float>(X));
			const auto Width = FMath::Min(3.2f, 1.8f + (X - Start) * 0.01f) + (bMain ? 1.6f * Lower : 0.f);
			for (int32 Step = -1; Step <= 1; ++Step)
			{
				auto Low = MAX_flt;
				auto High = -MAX_flt;
				int32 Peak = X;
				auto Best = -MAX_flt;
				for (int32 D = 0; D <= 24; ++D)
				{
					const auto Y = Course[X - D] + D * Step;
					Low = FMath::Min(Low, Y);
					High = FMath::Max(High, Y);
					const auto Offset = Y - FMath::Lerp(Course[X], Course[X - 24] + 24 * Step, D / 24.f);
					const auto Score = FMath::Abs(Offset) + FMath::Abs(D - 12) * 0.025f;
					if (Score <= Best) continue;
					Best = Score;
					Peak = X - D;
				}
				if (High - Low >= Width) continue;
				const auto Y = Course[Peak] + (X - Peak) * Step;
				const auto Shift = Y > (Low + High) * 0.5f ? Low + Width - Y : High - Width - Y;
				const int32 Radius = FMath::Clamp(32 - FMath::RoundToInt32(Best * 4.f), 15, 32);
				const int32 End = FMath::Min(Peak + Radius, Course.Num() - 1);
				for (int32 I = FMath::Max(Start + 1, Peak - Radius); I <= End; ++I)
				{
					const auto T = static_cast<float>(FMath::Abs(I - Peak)) / Radius;
					Course[I] += Shift * (1.f - FMath::SmoothStep(0.f, 1.f, T));
				}
			}
		}
	}

	FSection Bend(const FChannel& Channel, int32 X, int32 Limit)
	{
		const auto& Course = Channel.Course;
		const int32 D = X - Channel.Source - Channel.LakeLength;
		const auto Slope = (Course[X] - Course[FMath::Max(0, X - 4)]) / 4.f;
		const int32 Growth = (D >= 64) + (D >= 166);
		// A steep crossing needs extra rows for the same width across the current.
		const int32 Base = 2 + Growth + 2 * (Channel.Flow - 1);
		const int32 Width = Base + FMath::Min(10, FMath::RoundToInt32(Slope * Slope * 1.45f));
		int32 Low = FMath::Clamp(FMath::RoundToInt32(Course[X] - (Width - 1) * 0.5f), 1, Limit - Width - 1);
		if (!Channel.Sections.IsEmpty())
		{
			const auto& Back = Channel.Sections.Last();
			Low = FMath::Clamp(Low, Back.Low - Width + 1, Back.High);
		}
		return { Low, Low + Width - 1 };
	}

	bool CanTrim(TConstArrayView<FSection*> Path, int32 I, int32 Cut)
	{
		if (I <= 0 || I + 1 >= Path.Num() || Path[I]->bJoint) return false;
		const int32 Low = Path[I]->Low + FMath::Max(0, Cut);
		const int32 High = Path[I]->High + FMath::Min(0, Cut);
		return High > Low && Low <= FMath::Min(Path[I - 1]->High, Path[I + 1]->High)
			&& High >= FMath::Max(Path[I - 1]->Low, Path[I + 1]->Low);
	}

	// Project each cross section onto the last one. Any remaining overlap is a straight
	// run of 25 wet tiles. Narrow one bank gradually, preserving both connections.
	bool TrimReach(TConstArrayView<FSection*> Path, int32 End, int32 Step)
	{
		int32 First = MIN_int32;
		int32 Last = MAX_int32;
		for (int32 D = 0; D <= 24; ++D)
		{
			const auto& Section = *Path[End - D];
			First = FMath::Max(First, Section.Low + D * Step);
			Last = FMath::Min(Last, Section.High + D * Step);
			if (First > Last) return true;
		}

		int32 Best = MIN_int32;
		int32 Cut = 0;
		int32 At = 0;
		for (int32 I = End - 23; I < End; ++I)
		{
			const auto& Section = *Path[I];
			const int32 Offset = (End - I) * Step;
			const int32 Left = First - Offset - Section.Low;
			const int32 Right = Section.High + Offset - Last;
			const int32 Keep = FMath::Max(Left, Right);
			const int32 Remove = Section.High - Section.Low + 1 - Keep;
			const int32 Score = 4 * Keep - 2 * Remove - FMath::Abs(End - I - 12) / 4;
			const int32 Change = Left > Right ? -Remove : Remove;
			if (Score <= Best || !CanTrim(Path, I, Change)) continue;
			Best = Score;
			Cut = Change;
			At = I;
		}
		if (!Cut) return false;
		Path[At]->Low += FMath::Max(0, Cut);
		Path[At]->High += FMath::Min(0, Cut);
		for (int32 Side : { -1, 1 })
		{
			for (int32 D = 1; D < 6; ++D)
			{
				const int32 I = At + Side * D;
				const int32 Amount = FMath::RoundToInt32(FMath::Abs(Cut) * (1.f - D / 6.f));
				const int32 Change = Cut < 0 ? -Amount : Amount;
				if (!CanTrim(Path, I, Change)) break;
				Path[I]->Low += FMath::Max(0, Change);
				Path[I]->High += FMath::Min(0, Change);
			}
		}
		return true;
	}

	// Follow each arm through its confluence. Trim the most exposed bank where even
	// a curved centre line leaves an unbroken axial or diagonal strip of water.
	bool TrimBanks(TArray<FChannel>& Channels)
	{
		auto bClear = true;
		for (auto& Source : Channels)
		{
			TArray<FSection*> Path;
			auto* Channel = &Source;
			int32 X = Channel->Source + Channel->LakeLength;
			while (Channel)
			{
				while (X < Channel->Source + Channel->Sections.Num())
				{
					auto& Section = Channel->Sections[X - Channel->Source];
					bClear &= Section.High - Section.Low < 24;
					Path.Add(&Section);
					++X;
				}
				Channel = Channel->Joins == INDEX_NONE ? nullptr : &Channels[Channel->Joins];
			}

			for (int32 End = 24; End < Path.Num(); ++End)
			{
				for (int32 Step = -1; Step <= 1; ++Step) bClear &= TrimReach(Path, End, Step);
			}
		}
		return bClear;
	}

	// Advance all streams together. Close the gap once, then carry both catchments in the
	// channel nearer the outlet. A tributary never emerges again on the opposite bank.
	void JoinChannels(TArray<FChannel>& Channels, int32 Main, const FIntPoint& Size)
	{
		for (int32 X = 0; X < Size.X; ++X)
		{
			int32 Previous = INDEX_NONE;
			for (int32 I = 0; I < Channels.Num(); ++I)
			{
				auto& Channel = Channels[I];
				if (X < Channel.Source + Channel.LakeLength || Channel.Joins != INDEX_NONE) continue;
				Channel.Sections.Add(Bend(Channel, X, Size.Y));
				if (Previous == INDEX_NONE || Channels[Previous].Sections.Last().High + 3 < Channel.Sections.Last().Low)
				{
					Previous = I;
					continue;
				}

				const int32 Parent = I <= Main ? I : Previous;
				const int32 Branch = I <= Main ? Previous : I;
				auto& River = Channels[Parent];
				auto& Feeder = Channels[Branch];
				auto& Joint = River.Sections.Last();
				Joint.Low = FMath::Min(Joint.Low, Feeder.Sections.Last().Low);
				Joint.High = FMath::Max(Joint.High, Feeder.Sections.Last().High);
				Joint.bJoint = true;
				River.Flow += Feeder.Flow;
				Feeder.Sections.Pop(EAllowShrinking::No);
				Feeder.Joins = Parent;
				Previous = Parent;
			}
		}
	}

	TArray<FChannel> PlotDrainage(const FRandomStream& Stream, const FIntPoint& Size,
		TFunctionRef<float(int32, int32)> Relief)
	{
		TArray<FChannel> Channels;
		if (Size.X < 128 || Size.Y < 340) return Channels;
		const int32 Count = FMath::Clamp(Size.Y / 240, 2, 5);
		const int32 Main = Stream.RandRange((Count - 1) / 2, Count / 2);
		const int32 Lake = Stream.FRand() < 0.5f ? Stream.RandRange(0, Count - 1) : INDEX_NONE;
		const auto Span = static_cast<float>(Size.Y) / Count;
		Channels.SetNum(Count);
		for (int32 I = 0; I < Count; ++I)
		{
			// Prefer a hollow between spurs to starting a stream on the crest.
			auto& Channel = Channels[I];
			auto Best = MAX_flt;
			for (int32 Try = 0; Try < 24; ++Try)
			{
				const int32 X = FMath::RoundToInt32(Size.X * Sample(Stream, 0.16f, 0.33f));
				const int32 Y = FMath::RoundToInt32(Span * (I + Sample(Stream, 0.18f, 0.82f)));
				const auto Score = Relief(X, Y) + 0.6f * Relief(X + 48, Y) + 0.16f * Stream.FRand();
				if (Score >= Best) continue;
				Best = Score;
				Channel.Source = X;
				Channel.Head = Y;
			}

			Channel.LakeLength = I == Lake ? Stream.RandRange(13, 24) : 0;
			Channel.Sections.Reserve(Size.X);
			if (!Channel.LakeLength) continue;
			const auto Phase = Sample(Stream, 0.f, 2.f * UE_PI);
			const auto Radius = Sample(Stream, 5.f, 8.f);
			for (int32 D = 0; D < Channel.LakeLength; ++D)
			{
				const auto T = (D + 0.5f) / Channel.LakeLength;
				const auto Bulge = FMath::Sqrt(4.f * T * (1.f - T));
				const auto Center = Channel.Head + 3.f * Bulge * FMath::Sin(Phase + T * 5.f);
				const auto R = Radius * Bulge * (0.9f + 0.2f * FMath::Sin(Phase + T * 11.f));
				Channel.Sections.Add({ FMath::FloorToInt32(Center - R), FMath::CeilToInt32(Center + R) });
			}
		}

		auto& River = Channels[Main];
		const auto Outlet = Size.Y * Sample(Stream, 0.24f, 0.76f);
		PlotCourse(Stream, River, Size.X, Outlet, Size.X + 80);
		for (int32 I = 0; I < Count; ++I)
		{
			if (I == Main) continue;
			auto& Channel = Channels[I];
			const int32 Rank = FMath::Abs(I - Main);
			const auto Reach = Rank > 1 ? Sample(Stream, 0.8f, 0.92f)
				: Sample(Stream, 0.51f, 0.63f) + (I < Main ? 0.13f : 0.f);
			const int32 End = FMath::RoundToInt32(Reach * Size.X);
			PlotCourse(Stream, Channel, Size.X, River.Course[End], End);
		}

		// In the open meadow the main river can swing further across the floodplain.
		const int32 BendStart = FMath::RoundToInt32(0.76f * Size.X);
		const auto Swing = Sample(Stream, 52.f, 100.f) * (Outlet > Size.Y * 0.5f ? -1.f : 1.f);
		const auto Angle = Sample(Stream, 3.6f, 5.2f);
		for (int32 X = BendStart; X < Size.X; ++X)
		{
			const auto T = static_cast<float>(X - BendStart) / (Size.X - BendStart);
			River.Course[X] += Swing * FMath::SmoothStep(0.f, 0.5f, T) * FMath::Sin(T * Angle);
		}
		for (int32 I = 0; I < Count; ++I)
		{
			auto& Channel = Channels[I];
			// Leave space between the springs, then draw the tributaries into the
			// principal valley. At the foot of the valley all courses share an outlet.
			const auto Springs = Size.X * 0.33f + 24.f;
			for (int32 X = Channel.Source; X < Size.X; ++X)
			{
				auto& Y = Channel.Course[X];
				const auto Room = FMath::Max(0.f, X - Springs) * 1.6f;
				Y = FMath::Clamp(Y, (I + 0.07f) * Span - Room, (I + 0.93f) * Span + Room);
				if (I == Main) continue;
				const auto T = FMath::SmoothStep(Size.X * 0.8f, Size.X * 0.94f, static_cast<float>(X));
				Y = FMath::Lerp(Y, River.Course[X], T);
			}
			ShapeBends(Channel, I == Main, Size.Y);
		}
		JoinChannels(Channels, Main, Size);
		return Channels;
	}

	// All branches share a downhill profile, including the junction itself.
	float Surface(const FMap& Map, int32 X, int32 Length)
	{
		const auto T = FMath::SmoothStep(Length * 0.3f, Length * 0.5f, static_cast<float>(X));
		const auto Head = static_cast<float>(Map.Mountains.WaterLevel);
		return FMath::Lerp(Head, FMath::Min(Head, static_cast<float>(Map.Meadow.WaterLevel)), T);
	}

	void AddWater(const FTileGridLayout& Layout, const FFrame& Frame, const TArray<FChannel>& Channels, FMap& Map)
	{
		for (const auto& Channel : Channels)
		{
			int32 Upstream = INDEX_NONE;
			int32 Lake = INDEX_NONE;
			for (int32 D = 0; D < Channel.Sections.Num(); ++D)
			{
				const int32 X = Channel.Source + D;
				const auto& Section = Channel.Sections[D];
				const auto IndexAt = [&](int32 Y) { return Layout.ToIndex(Frame.Tile(X, Y)); };
				const int32 Center = IndexAt(FMath::RoundToInt32(Section.Center()));
				if (Lake == INDEX_NONE) Lake = Center;
				const int32 Body = D < Channel.LakeLength ? Lake : INDEX_NONE;
				const int32 Level = FMath::RoundToInt32(Surface(Map, X, Frame.Size.X));
				if (Upstream != INDEX_NONE) Map.Flow.Emplace(Upstream, Center);
				for (int32 Y = Section.Low; Y <= Section.High; ++Y)
				{
					const int32 Index = IndexAt(Y);
					Map.Water.Add({ Index, Body, static_cast<uint8>(FMath::Clamp(Level, 0, 9)) });
					if (Index == Center) continue;
					// Keep the full cross section level even if one bank comes down.
					Map.Flow.Emplace(Center, Index);
					Map.Flow.Emplace(Index, Center);
				}
				Upstream = Center;
			}
			if (Channel.Joins == INDEX_NONE || Upstream == INDEX_NONE) continue;
			const int32 X = Channel.Source + Channel.Sections.Num();
			// Three branches can meet in the same column.
			const auto* Parent = &Channels[Channel.Joins];
			while (X == Parent->Source + Parent->Sections.Num()) Parent = &Channels[Parent->Joins];
			const int32 Y = FMath::RoundToInt32(Parent->Sections[X - Parent->Source].Center());
			Map.Flow.Emplace(Upstream, Layout.ToIndex(Frame.Tile(X, Y)));
		}
	}

	// Each crest falls towards its saddle along the spine and more steeply across it.
	// A convex cross section leaves a wide gentle apron below a narrow arête.
	struct FCrest
	{
		FVector2f Start;
		FVector2f Axis;
		float Length;
		float Peak;
		float Fall;
		float Grade;

		float Relief(const FVector2f& Point) const
		{
			const auto Offset = Point - Start;
			const auto Along = FMath::Clamp(Offset | Axis, 0.f, Length);
			const auto Height = Peak - Fall * Along;
			const auto Across = (Offset - Axis * Along).SizeSquared() * Grade * Grade;
			if (Across >= Height * Height) return 0.f;
			const auto Remaining = Height - FMath::Sqrt(Across);
			return Remaining * (0.32f + 0.68f * Remaining / Height);
		}
	};

	// Choose a high point between headwaters in each reach, with an irregular skyline
	// even when viewed straight across the valley. Keep the drainage stream independent.
	TArray<FCrest> MakeCrests(const FRandomStream& Stream, const FIntPoint& Size, const TArray<FChannel>& Channels)
	{
		TArray<FCrest> Crests;
		const int32 Count = FMath::Max(1, FMath::RoundToInt32(Size.Y / 195.f));
		const auto Span = static_cast<float>(Size.Y) / Count;
		const auto Scale = Size.X / 1024.f;
		auto Last = FVector2f::ZeroVector;
		auto LastHeight = 0.f;
		for (int32 I = 0; I < Count; ++I)
		{
			auto Peak = FVector2f::ZeroVector;
			auto Best = -1.f;
			for (int32 Try = 0; Try < 22; ++Try)
			{
				const auto X = Sample(Stream, 158.f, 365.f) * Scale;
				const auto Y = (I + Sample(Stream, 0.28f, 0.72f)) * Span;
				auto Clearance = 86.f;
				for (const auto& Channel : Channels)
				{
					const int32 D = FMath::RoundToInt32(X) - Channel.Source;
					if (D >= Channel.Sections.Num() || Channel.Sections.IsEmpty()) continue;
					const auto DY = Y - Channel.Sections[FMath::Max(D, 0)].Center();
					const int32 DX = FMath::Min(0, D);
					Clearance = FMath::Min(Clearance, FMath::Sqrt(DY * DY + DX * DX));
				}
				const auto Score = Clearance + 12.f * Stream.FRand() + 0.045f * X / Scale;
				if (Score <= Best) continue;
				Peak = FVector2f(X, Y);
				Best = Score;
			}

			const auto Height = Sample(Stream, 68.f, 90.f);
			const auto Add = [&](FVector2f Start, float Top, FVector2f End, float Bottom)
			{
				const auto Length = FMath::Max(1.f, (End - Start).Size());
				Crests.Add({ Start, (End - Start) / Length, Length, Top, (Top - Bottom) / Length,
					Sample(Stream, 0.53f, 0.79f) });
			};
			if (I)
			{
				const auto Saddle = FMath::Lerp(Last, Peak, Sample(Stream, 0.37f, 0.63f))
					+ FVector2f(Sample(Stream, -65.f, 35.f), 0.f);
				const auto Pass = Sample(Stream, 25.f, 42.f);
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

	FMap Generate(const FTileGridLayout& InLayout, FRandomStream Stream,
		const FRegionSettings& InMeadow, const FRegionSettings& InMountains)
	{
		FMap Map;
		if (InLayout.IsEmpty()) return Map;
		Map.Meadow = InMeadow;
		Map.Mountains = InMountains;
		Map.MountainWeight.SetNumUninitialized(InLayout.NumTiles());
		Map.Levels.SetNumUninitialized(InLayout.NumTiles());

		const int32 Turn = Stream.RandRange(0, 3);
		const auto Size = Turn % 2 ? FIntPoint(InLayout.Size.Y, InLayout.Size.X) : InLayout.Size;
		const auto Frame = FFrame{ Size, Turn };
		// Independent phases for the divide, the two warp axes and the rolling ground.
		float P[12];
		for (auto& Angle : P) Angle = Sample(Stream, 0.f, 2.f * UE_PI);
		const auto Ridges = MakeRidges(Stream, Size);
		const auto Warp = [&](int32 X, int32 Y)
		{
			const auto U = X + 27.f * FMath::Sin(0.015f * Y + 0.005f * X + P[3])
				+ 9.f * FMath::Sin(0.043f * Y - 0.021f * X + P[4])
				+ 4.f * FMath::Sin(0.078f * X + 0.068f * Y + P[5]);
			const auto V = Y + 29.f * FMath::Sin(0.016f * X - 0.005f * Y + P[6])
				+ 11.f * FMath::Sin(0.024f * Y + 0.039f * X + P[7])
				+ 4.f * FMath::Sin(0.067f * Y - 0.073f * X + P[8]);
			return FVector2f(U, V);
		};
		const auto RidgeHeight = [&](const FVector2f& Point)
		{
			auto Height = 0.f;
			for (const auto& Ridge : Ridges) Height = FMath::Max(Height, Ridge.Relief(Point));
			return Height;
		};

		const auto RiverStream = Stream;
		// Give each kilometre of range its own outlet. Feeding the entire 2048 m valley
		// into a single river leaves too little water in the meadow and very wide joins.
		const int32 Outlets = FMath::Max(1, FMath::RoundToInt32(Size.Y / 1024.f));
		TArray<FChannel> Channels;
		for (int32 I = 0; I < Outlets; ++I)
		{
			const int32 Start = I * Size.Y / Outlets;
			const auto BasinSize = FIntPoint(Size.X, (I + 1) * Size.Y / Outlets - Start);
			const auto ReliefAt = [&](int32 X, int32 Y) { return RidgeHeight(Warp(X, Start + Y)); };
			TArray<FChannel> Basin;
			// Retry a bend or junction that cannot be trimmed without severing a stream.
			for (int32 Attempt = 0; Attempt < 12; ++Attempt)
			{
				Basin = PlotDrainage(RiverStream, BasinSize, ReliefAt);
				if (TrimBanks(Basin)) break;
			}
			for (auto& Channel : Basin)
			{
				Channel.Head += Start;
				if (Channel.Joins != INDEX_NONE) Channel.Joins += Channels.Num();
				for (auto& Section : Channel.Sections)
				{
					Section.Low += Start;
					Section.High += Start;
				}
			}
			Channels.Append(MoveTemp(Basin));
		}
		AddWater(InLayout, Frame, Channels, Map);

		// Preserve the original seven draws per basin for the region boundaries.
		const int32 Basins = Size.X >= 128 ? Size.Y / 340 : 0;
		for (int32 I = 0; I < Basins * 7; ++I) Stream.FRand();

		// Only the central divide separates different regions. The outer 512 m columns
		// on a 2048 m map continue the same terrain. Warping the divide by at most 88 m
		// leaves the two cells beside it 424 to 600 m wide.
		const int32 Rows = FMath::Max(1, FMath::RoundToInt32(Size.Y / 512.f));
		TArray<float> Divides;
		for (int32 Row = 0; Row < Rows; ++Row) Divides.Add(Size.X * 0.5f + Sample(Stream, -18.f, 18.f));
		const auto Crests = MakeCrests(Stream, Size, Channels);

		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			const auto Row = FMath::Clamp(Y * static_cast<float>(Rows) / Size.Y - 0.5f, 0.f, Rows - 1.f);
			const int32 A = FMath::FloorToInt32(Row);
			const int32 B = FMath::Min(A + 1, Rows - 1);
			const auto Split = FMath::Lerp(Divides[A], Divides[B], FMath::SmoothStep(0.f, 1.f, Row - A))
				+ 47.f * FMath::Sin(Y * 0.006f + P[0]) + 17.f * FMath::Sin(Y * 0.017f + P[1])
				+ 6.f * FMath::Sin(Y * 0.043f + P[2]);

			for (int32 X = 0; X < Size.X; ++X)
			{
				const int32 Index = InLayout.ToIndex(Frame.Tile(X, Y));
				const auto Weight = MountainWeight(Split - X);
				Map.MountainWeight[Index] = Weight;

				// Bend both coordinates before measuring the distance to the ridge skeleton.
				const auto Point = Warp(X, Y);
				const auto U = Point.X;
				const auto V = Point.Y;
				const auto Hills = 0.55f * FMath::Sin(0.016f * U + 0.018f * V + P[9])
					+ 0.49f * FMath::Sin(0.034f * U - 0.022f * V + P[10])
					+ 0.32f * FMath::Sin(0.046f * U + 0.031f * V + P[11]);
				const auto Plain = InMeadow.BaseHeight + InMeadow.Roughness * Hills;
				auto Height = Plain;
				if (Weight > 0.f)
				{
					// Warp the divide less than the foothills so steep faces never fold over.
					const auto Rock = FMath::Lerp(FVector2f(X, Y), Point, 0.48f);
					auto Alpine = 0.f;
					for (const auto& Crest : Crests) Alpine = FMath::Max(Alpine, Crest.Relief(Rock));
					const auto Folds = FMath::Sin(0.13f * U + 0.071f * V + P[3])
						+ 0.6f * FMath::Sin(0.19f * V - 0.11f * U + P[5]);
					const auto Relief = 8.f * RidgeHeight(Point) + Alpine
						+ 2.8f * Folds * FMath::SmoothStep(4.f, 35.f, Alpine);
					const auto Range = InMountains.BaseHeight + InMountains.Roughness * (Hills + Relief);
					Height = FMath::Lerp(Plain, Range, Weight);
				}
				for (const auto& Channel : Channels)
				{
					const int32 D = X - Channel.Source;
					if (Channel.Sections.IsEmpty() || D >= Channel.Sections.Num()) continue;
					const auto DY = Y - Channel.Sections[FMath::Max(0, D)].Center();
					const int32 DX = FMath::Max(0, -D);
					const auto DistanceSquared = DX * DX + DY * DY;
					if (DistanceSquared >= 54.f * 54.f) continue;
					const auto Bank = Surface(Map, X, Size.X) + 1.f;
					Height = FMath::Lerp(Bank, Height, FMath::SmoothStep(0.f, 54.f, FMath::Sqrt(DistanceSquared)));
				}
				const auto Cap = FMath::Lerp(static_cast<float>(InMeadow.MaxLevel),
					static_cast<float>(InMountains.MaxLevel), Weight);
				const int32 Limit = FMath::Clamp(FMath::RoundToInt32(Cap), 1, 253);
				Map.Levels[Index] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Height), 1, Limit));
			}
		}
		return Map;
	}
}
