#include "TownLayout.h"

#include "Algo/Reverse.h"
#include "Math/RandomStream.h"
#include "TileNoise.h"
#include "TileReachability.h"
#include "VillagerPosts.h"

FVillageBuilding FTownBuilding::AsVillageBuilding() const
{
	constexpr auto IsSameKind = [](ETownBuildingKind InTown, EVillageBuildingKind InVillage)
	{
		return static_cast<uint8>(InTown) == static_cast<uint8>(InVillage);
	};
	static_assert(IsSameKind(ETownBuildingKind::Well, EVillageBuildingKind::Well));
	static_assert(IsSameKind(ETownBuildingKind::GeneralStore, EVillageBuildingKind::GeneralStore));
	static_assert(IsSameKind(ETownBuildingKind::SeedStall, EVillageBuildingKind::SeedStall));
	static_assert(IsSameKind(ETownBuildingKind::House, EVillageBuildingKind::House));
	static_assert(IsSameKind(ETownBuildingKind::Inn, EVillageBuildingKind::Inn));
	static_assert(IsSameKind(ETownBuildingKind::Clinic, EVillageBuildingKind::Clinic));
	static_assert(IsSameKind(ETownBuildingKind::Henhouse, EVillageBuildingKind::Henhouse));
	static_assert(static_cast<uint8>(ETownBuildingKind::Num) == static_cast<uint8>(EVillageBuildingKind::Henhouse) + 1);
	return { static_cast<EVillageBuildingKind>(Kind), NW, Size, Facing };
}

int32 FTownPlan::CountBuildings() const
{
	int32 Count = 0;
	for (const auto& Building : Buildings)
	{
		if (Building.Kind != ETownBuildingKind::Well && Building.Kind != ETownBuildingKind::Noticeboard) ++Count;
	}
	return Count;
}

namespace TownLayout
{
	namespace
	{
		// Where in the town a kind wants to stand.
		enum class ETownZone : uint8 { Middle, Square, Stall, Craft, Home, Edge };

		struct FKindShape
		{
			ETownBuildingKind Kind;
			int32 Width;
			int32 Depth;
			ETownZone Zone;
		};

		// In enum order: the kind is the index.
		constexpr FKindShape KindShapes[] =
		{
			{ ETownBuildingKind::Well,         2, 2, ETownZone::Middle },
			{ ETownBuildingKind::Noticeboard,  2, 1, ETownZone::Middle },
			{ ETownBuildingKind::GeneralStore, 5, 5, ETownZone::Square },
			{ ETownBuildingKind::Smithy,       4, 4, ETownZone::Craft },
			{ ETownBuildingKind::SeedStall,    2, 2, ETownZone::Stall },
			{ ETownBuildingKind::FeedStore,    4, 4, ETownZone::Craft },
			{ ETownBuildingKind::House,        6, 6, ETownZone::Home },
			{ ETownBuildingKind::Inn,          7, 6, ETownZone::Square },
			{ ETownBuildingKind::Bakery,       5, 5, ETownZone::Square },
			{ ETownBuildingKind::TownHall,     7, 7, ETownZone::Square },
			{ ETownBuildingKind::Chapel,       6, 8, ETownZone::Square },
			{ ETownBuildingKind::Carpenter,    5, 5, ETownZone::Craft },
			{ ETownBuildingKind::Weaver,       5, 5, ETownZone::Craft },
			{ ETownBuildingKind::Clinic,       5, 5, ETownZone::Craft },
			{ ETownBuildingKind::MarketStall,  2, 2, ETownZone::Stall },
			{ ETownBuildingKind::Barn,         4, 4, ETownZone::Edge },
			{ ETownBuildingKind::Henhouse,     2, 2, ETownZone::Edge },
		};
		static_assert(UE_ARRAY_COUNT(KindShapes) == static_cast<int32>(ETownBuildingKind::Num), "A kind has no shape");

		// The sides a house may be set to have.
		constexpr int32 LeastHouseSide = 3;
		constexpr int32 MostHouseSide = 10;
		constexpr uint32 HouseSizeSalt = 0x53495A45u;

		// The order buildings with walls are added as a town gets bigger. Past its end every one is a house.
		constexpr ETownBuildingKind ShoppingOrder[] =
		{
			ETownBuildingKind::GeneralStore, ETownBuildingKind::SeedStall, ETownBuildingKind::Smithy,
			ETownBuildingKind::FeedStore, ETownBuildingKind::House, ETownBuildingKind::House, ETownBuildingKind::House,
			ETownBuildingKind::Inn, ETownBuildingKind::House, ETownBuildingKind::Bakery, ETownBuildingKind::MarketStall,
			ETownBuildingKind::House, ETownBuildingKind::Carpenter, ETownBuildingKind::House, ETownBuildingKind::House,
			ETownBuildingKind::Weaver, ETownBuildingKind::House, ETownBuildingKind::TownHall, ETownBuildingKind::House,
			ETownBuildingKind::MarketStall, ETownBuildingKind::House, ETownBuildingKind::Clinic, ETownBuildingKind::House,
			ETownBuildingKind::Barn, ETownBuildingKind::House, ETownBuildingKind::Chapel, ETownBuildingKind::House,
			ETownBuildingKind::Henhouse, ETownBuildingKind::House, ETownBuildingKind::MarketStall,
		};

		constexpr int32 MaxBuildingCount = 120;
		constexpr int32 MinTownRadius = 16;
		constexpr int32 MaxTownRadius = 96;

		// The square: half its sides along and across the main street, smaller for a small town, and the
		// smallest one worth having.
		const FIntPoint LargeSquareHalf(8, 6);
		const FIntPoint SmallSquareHalf(6, 5);
		const FIntPoint LeastSquareHalf(3, 3);
		constexpr int32 SmallTownCount = 18;
		constexpr int32 MaxCornerCut = 3;
		constexpr int32 SquareSearch = 14;

		// Streets. Widths in tiles, lengths and distances too.
		constexpr int32 MainWidth = 3;
		constexpr int32 SideWidth = 2;
		constexpr int32 LaneWidth = 1;
		constexpr int32 LeastStreet = 6;
		constexpr int32 TangentReach = 4;
		// How near another street one may run, and how far past that it has to be from where it branches
		// before that is measured: until then it is still leaving the street it came from.
		constexpr int32 ApartSide = 14;
		constexpr int32 ApartLane = 12;
		constexpr int32 LeaveSlack = 3;
		constexpr int32 MaxLoops = 4;
		constexpr int32 LoopNear = 8;
		constexpr int32 LoopFar = 22;
		// Along the main street from one turning to the next, at least and at most.
		constexpr float TurningStep = 15.f;
		constexpr float TurningStepMost = 21.f;
		constexpr int32 CurveSamples = 24;
		constexpr float CurveWeight = 0.9f;
		constexpr float SlopeCost = 3.f;
		constexpr float RoughCost = 2.f;
		constexpr float PavedCost = 0.7f;
		constexpr float DetourLimit = 1.8f;

		// The green.
		const FIntPoint LargeGreen(9, 7);
		const FIntPoint SmallGreen(6, 5);
		constexpr int32 GreenNotNearer = 18;
		// How far out of the middle the green is wanted, as a share of the town's reach: houses go round it.
		constexpr float GreenPlace = 0.4f;
		constexpr int32 GreenWaterReach = 8;
		constexpr float GreenWaterBonus = 14.f;

		constexpr int32 MaxFrontYard = 2;
		constexpr int32 MaxGarden = 3;
		constexpr float FenceChance = 0.7f;
		constexpr float WideGapChance = 0.3f;
		constexpr float ScoreJitter = 9.f;

		enum class ETownUse : uint8 { Free, Road, Street, Square, Green, Path, Garden, Fence, Building };

		bool IsPavedUse(ETownUse InUse) { return InUse == ETownUse::Road || InUse == ETownUse::Street || InUse == ETownUse::Square; }

		FIntPoint Round(const FVector2D& InPoint) { return FIntPoint(FMath::RoundToInt32(InPoint.X), FMath::RoundToInt32(InPoint.Y)); }

		float Dist(const FIntPoint& A, const FIntPoint& B) { return static_cast<float>(FVector2D(A - B).Size()); }

		// 0..1 from a tile and a salt, the same on every machine.
		float Hash01(const FIntPoint& InTile, uint32 InSalt)
		{
			uint32 Value = static_cast<uint32>(InTile.X) * 0x8DA6B343u ^ static_cast<uint32>(InTile.Y) * 0xD8163841u ^ InSalt * 0xCB1AB31Fu;
			Value = (Value ^ (Value >> 15)) * 0x2C1B3C6Du;
			Value = (Value ^ (Value >> 12)) * 0x297A2D39u;
			return static_cast<float>((Value ^ (Value >> 15)) & 0xFFFFFF) / 16777216.f;
		}

		// Where a footprint lies behind its door: the inverse of VillagePosts::GetDoorTile, which knows whose door is
		// not in the middle.
		FIntPoint NorthWestBehind(const FTownBuilding& InBuilding)
		{
			auto AtOrigin = InBuilding.AsVillageBuilding();
			AtOrigin.NW = FIntPoint::ZeroValue;
			return InBuilding.Door - VillagePosts::GetDoorTile(AtOrigin);
		}

		// The street tile a building was laid out from and the way from it to the building. Nothing of the
		// kind for what stands on the square.
		struct FFront
		{
			FIntPoint Tile = FIntPoint::NoneValue;
			FIntPoint Out = FIntPoint::ZeroValue;
		};

		// A street while the town is being laid out.
		struct FStreetDraft
		{
			FTownStreet Street;
			int32 Width = SideWidth;
			// Path index up to which the street must stay, whatever stands along it.
			int32 Needed = 0;
			// The street this one branches from and the index on it.
			int32 Parent = INDEX_NONE;
			int32 ParentIndex = 0;
			// A way round also ends on a street: which one and where.
			bool bLoop = false;
			int32 Target = INDEX_NONE;
			int32 TargetIndex = 0;

			// The first and last offset from the middle that the paving covers, both ways.
			int32 LowSide() const { return Width > 2 ? -1 : 0; }
			int32 HighSide() const { return Width > 1 ? 1 : 0; }

			bool Paves(const FIntPoint& InTile) const
			{
				return Street.Path.ContainsByPredicate([this, &InTile](const FIntPoint& InMiddle)
				{
					const auto Offset = InTile - InMiddle;
					return Offset.X >= LowSide() && Offset.X <= HighSide() && Offset.Y >= LowSide() && Offset.Y <= HighSide();
				});
			}
		};

		struct FCandidate
		{
			FIntPoint Frontage = FIntPoint::ZeroValue;
			FIntPoint Out = FIntPoint::ZeroValue;
			int32 Yard = 0;
			FTownBuilding Building;
			float Score = 0.f;
		};

		// The part of the map the town may use, and what each of its tiles has become.
		class FTownBuilder
		{
		public:
			FTownBuilder(const FTileGrid& InGrid, const FTownInput& InInput, const FTownSettings& InSettings)
				: Grid(InGrid)
				, Input(InInput)
				, Count(FMath::Clamp(InSettings.BuildingCount, 0, MaxBuildingCount))
				, Radius(FMath::Clamp(InSettings.Radius, MinTownRadius, MaxTownRadius))
				, MinHouseSide(FMath::Clamp(InSettings.MinHouseSide, LeastHouseSide, MostHouseSide))
				, MaxHouseSide(FMath::Clamp(InSettings.MaxHouseSide, MinHouseSide, MostHouseSide))
				, Salt(LayoutSalt ^ static_cast<uint32>(InInput.Seed))
				, Stream(static_cast<int32>(Salt))
				, Origin(InInput.Centre - FIntPoint(Radius + SquareSearch, Radius + SquareSearch))
				, Side(2 * (Radius + SquareSearch) + 1)
			{
				Use.Init(ETownUse::Free, Side * Side);
				Spaced.Init(false, Side * Side);
			}

			FTownPlan Build();

		private:
			int32 Index(const FIntPoint& InTile) const { return InTile.X - Origin.X + (InTile.Y - Origin.Y) * Side; }
			FIntPoint TileAt(int32 InIndex) const { return Origin + FIntPoint(InIndex % Side, InIndex / Side); }
			bool InWindow(const FIntPoint& InTile) const
			{
				const auto Local = InTile - Origin;
				return Local.X >= 0 && Local.Y >= 0 && Local.X < Side && Local.Y < Side;
			}
			ETownUse UseAt(const FIntPoint& InTile) const { return Use[Index(InTile)]; }
			void SetUse(const FIntPoint& InTile, ETownUse InUse) { Use[Index(InTile)] = InUse; }

			// Land of the town: on the map, near enough, dry, not the farm's and with nothing standing on it.
			bool IsOpen(const FIntPoint& InTile) const
			{
				if (!InWindow(InTile)) return false;
				const auto Offset = InTile - Centre;
				if (Offset.X * Offset.X + Offset.Y * Offset.Y > Radius * Radius) return false;
				const auto* Data = Grid.FindTile(InTile);
				if (!Data || !TileReachability::IsWalkable(*Data) || Data->Type == ETileType::Farmland) return false;
				if (Input.Kept.Contains(InTile)) return false;
				return !Data->HasFlag(ETileFlags::Occupied) || Input.FreeGround.Contains(InTile);
			}

			// Open land of the kind a building or a garden may take.
			bool IsBare(const FIntPoint& InTile) const
			{
				if (!IsOpen(InTile) || UseAt(InTile) != ETownUse::Free) return false;
				const auto& Data = Grid.GetTile(InTile);
				return !Data.IsSlope()
					&& (Data.Type == ETileType::Grass || Data.Type == ETileType::Dirt || Data.Type == ETileType::Sand);
			}

			bool IsBareAt(const FIntPoint& InTile, int32 InLevel) const
			{
				return IsBare(InTile) && Grid.GetTile(InTile).Height == InLevel;
			}

			bool CanStep(const FIntPoint& InFrom, const FIntPoint& InTo) const
			{
				const auto* From = Grid.FindTile(InFrom);
				const auto* To = Grid.FindTile(InTo);
				return From && To && TileReachability::CanStep(*From, *To, InTo - InFrom);
			}

			bool FindSquare();
			void LaySquare();
			void LayMainStreet();
			void LaySideStreets();
			void LayLanes(float InFrom, float InTo);
			void LayLoops();
			void LayGreen();
			void PlaceWellAndBoard();
			void PlaceBuildings(TArray<ETownBuildingKind>& InOutWanted);
			bool PlaceStall(ETownBuildingKind InKind);
			bool PlaceOnFrontage(ETownBuildingKind InKind);
			void TrimStreets();
			void GrowHouses();
			// Whether a house may take the bigger footprint: its new ground free and level with it, and still a tile
			// clear of every other building.
			bool CanGrow(const FTownBuilding& InFrom, const FTownBuilding& InTo) const;
			void PlaceGardens();
			FTownPlan Collect() const;

			// A walkable way between two tiles that keeps close to a curve bent InBend tiles aside. Empty without one.
			TArray<FIntPoint> Route(const FIntPoint& InFrom, const FIntPoint& InTo, float InBend) const;
			// A street from InFrom the way of InHeading (radians), shortened until it can be walked. Returns false
			// when nothing worth a street is left.
			bool GrowStreet(const FIntPoint& InFrom, float InHeading, float InLength, int32 InApart, TArray<FIntPoint>& OutPath) const;
			void Pave(const FStreetDraft& InDraft, int32 InFrom);
			// A street or a road that near. The square does not count: streets start from it.
			bool IsStreetWithin(const FIntPoint& InTile, int32 InReach) const;
			float HeadingAt(const TArray<FIntPoint>& InPath, int32 InAt) const;
			void Claim(const FTownBuilding& InBuilding);
			bool KeepsClear(const FIntPoint& InTile) const { return !Spaced[Index(InTile)]; }
			FTownBuilding FaceCentre(ETownBuildingKind InKind, const FIntPoint& InNW) const;
			bool FitsOnSquare(const FTownBuilding& InBuilding) const;

		private:
			const FTileGrid& Grid;
			const FTownInput& Input;
			const int32 Count;
			const int32 Radius;
			const int32 MinHouseSide;
			const int32 MaxHouseSide;
			const uint32 Salt;
			FRandomStream Stream;
			const FIntPoint Origin;
			const int32 Side;

			FIntPoint Centre = FIntPoint::ZeroValue;
			FIntPoint SquareHalf = FIntPoint::ZeroValue;
			// Which way the main street leaves the square towards the farm, in radians.
			float FarmHeading = 0.f;
			FIntPoint Green = FIntPoint::NoneValue;

			TArray<ETownUse> Use;
			// Tiles too near a building for another one.
			TArray<bool> Spaced;
			TArray<FStreetDraft> Streets;
			TArray<FTownBuilding> Buildings;
			// Per building the street it faces, for the garden behind and for what the street is kept for.
			TArray<FFront> Fronts;
		};

		bool FTownBuilder::FindSquare()
		{
			Centre = Input.Centre;
			const float Farm = Input.Farm == FIntPoint::NoneValue
				? Stream.FRandRange(-UE_PI, UE_PI)
				: FMath::Atan2(static_cast<float>(Input.Farm.Y - Input.Centre.Y), static_cast<float>(Input.Farm.X - Input.Centre.X));
			FarmHeading = Farm;
			const auto bAlongX = FMath::Abs(FMath::Cos(Farm)) >= FMath::Abs(FMath::Sin(Farm));
			const auto Turn = [bAlongX](const FIntPoint& InHalf) { return bAlongX ? InHalf : FIntPoint(InHalf.Y, InHalf.X); };

			const auto Fits = [this](const FIntPoint& InCentre, const FIntPoint& InHalf)
			{
				const auto* Middle = Grid.FindTile(InCentre);
				if (!Middle) return false;
				for (int32 Y = -InHalf.Y; Y <= InHalf.Y; ++Y)
				{
					for (int32 X = -InHalf.X; X <= InHalf.X; ++X)
					{
						const auto Tile = InCentre + FIntPoint(X, Y);
						if (!IsOpen(Tile)) return false;
						const auto& Data = Grid.GetTile(Tile);
						if (Data.IsSlope() || Data.Height != Middle->Height) return false;
					}
				}
				return true;
			};

			const auto Wanted = Count < SmallTownCount ? SmallSquareHalf : LargeSquareHalf;
			for (const auto& Half : { Turn(Wanted), Turn(SmallSquareHalf), Turn(LeastSquareHalf) })
			{
				for (int32 Ring = 0; Ring <= SquareSearch; ++Ring)
				{
					for (int32 Y = -Ring; Y <= Ring; ++Y)
					{
						for (int32 X = -Ring; X <= Ring; ++X)
						{
							if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) continue;
							// Fits measures the town's reach from the centre, so it moves with the try.
							Centre = Input.Centre + FIntPoint(X, Y);
							if (!Fits(Centre, Half)) continue;
							SquareHalf = Half;
							return true;
						}
					}
				}
			}
			return false;
		}

		void FTownBuilder::LaySquare()
		{
			// The corners are cut unevenly, so the square is not a rectangle.
			int32 Cuts[4];
			for (auto& Cut : Cuts) Cut = Stream.RandRange(1, MaxCornerCut);
			const int32 Level = Grid.GetTile(Centre).Height;
			for (int32 Y = -SquareHalf.Y; Y <= SquareHalf.Y; ++Y)
			{
				for (int32 X = -SquareHalf.X; X <= SquareHalf.X; ++X)
				{
					const int32 Corner = (X > 0 ? 1 : 0) + (Y > 0 ? 2 : 0);
					if (SquareHalf.X - FMath::Abs(X) + SquareHalf.Y - FMath::Abs(Y) < Cuts[Corner]) continue;
					const auto Tile = Centre + FIntPoint(X, Y);
					if (IsOpen(Tile) && Grid.GetTile(Tile).Height == Level) SetUse(Tile, ETownUse::Square);
				}
			}
		}

		TArray<FIntPoint> FTownBuilder::Route(const FIntPoint& InFrom, const FIntPoint& InTo, float InBend) const
		{
			if (!IsOpen(InFrom) || !IsOpen(InTo)) return {};

			const auto From = FVector2D(InFrom);
			const auto To = FVector2D(InTo);
			const auto Along = (To - From).GetSafeNormal();
			const auto Control = (From + To) * 0.5 + FVector2D(-Along.Y, Along.X) * InBend;
			FVector2D Curve[CurveSamples + 1];
			for (int32 Sample = 0; Sample <= CurveSamples; ++Sample)
			{
				const double T = static_cast<double>(Sample) / CurveSamples;
				Curve[Sample] = From * FMath::Square(1.0 - T) + Control * (2.0 * T * (1.0 - T)) + To * FMath::Square(T);
			}

			struct FOpen
			{
				float Total;
				int32 Index;
				bool operator<(const FOpen& Other) const { return Total != Other.Total ? Total < Other.Total : Index < Other.Index; }
			};
			TArray<FOpen> Heap;
			TArray<float> Cost;
			TArray<int32> Came;
			Cost.Init(MAX_flt, Side * Side);
			Came.Init(INDEX_NONE, Side * Side);
			const int32 Start = Index(InFrom);
			const int32 Goal = Index(InTo);
			Cost[Start] = 0.f;
			Heap.HeapPush({ 0.f, Start });
			while (!Heap.IsEmpty())
			{
				FOpen Best;
				Heap.HeapPop(Best, EAllowShrinking::No);
				if (Best.Index == Goal) break;
				const auto Tile = TileAt(Best.Index);
				for (const auto& Offset : FTileGrid::GetCardinalOffsets())
				{
					const auto Next = Tile + Offset;
					if (!IsOpen(Next) || !CanStep(Tile, Next)) continue;
					const auto State = UseAt(Next);
					if (State != ETownUse::Free && !IsPavedUse(State)) continue;

					double Off = UE_DOUBLE_BIG_NUMBER;
					const auto Point = FVector2D(Next);
					for (const auto& Sample : Curve) Off = FMath::Min(Off, FVector2D::DistSquared(Sample, Point));
					const auto& Data = Grid.GetTile(Next);
					float Step = IsPavedUse(State) ? PavedCost : 1.f;
					Step += CurveWeight * static_cast<float>(FMath::Sqrt(Off));
					if (Data.IsSlope()) Step += SlopeCost;
					if (Data.Type == ETileType::Rock) Step += RoughCost;
					const int32 NextIndex = Index(Next);
					const float Total = Cost[Best.Index] + Step;
					if (Total >= Cost[NextIndex]) continue;
					Cost[NextIndex] = Total;
					Came[NextIndex] = Best.Index;
					Heap.HeapPush({ Total + PavedCost * Dist(Next, InTo), NextIndex });
				}
			}
			if (Came[Goal] == INDEX_NONE) return {};

			TArray<FIntPoint> Path;
			for (int32 At = Goal; At != INDEX_NONE; At = Came[At]) Path.Add(TileAt(At));
			Algo::Reverse(Path);
			return Path;
		}

		bool FTownBuilder::IsStreetWithin(const FIntPoint& InTile, int32 InReach) const
		{
			for (int32 Y = -InReach; Y <= InReach; ++Y)
			{
				for (int32 X = -InReach; X <= InReach; ++X)
				{
					if (X * X + Y * Y > InReach * InReach) continue;
					const auto Tile = InTile + FIntPoint(X, Y);
					if (InWindow(Tile) && (UseAt(Tile) == ETownUse::Street || UseAt(Tile) == ETownUse::Road)) return true;
				}
			}
			return false;
		}

		bool FTownBuilder::GrowStreet(const FIntPoint& InFrom, float InHeading, float InLength, int32 InApart,
			TArray<FIntPoint>& OutPath) const
		{
			constexpr float Shortening = 3.f;
			const float Bend = (Hash01(InFrom, Salt) - 0.5f) * 0.5f;
			for (float Length = InLength; Length >= LeastStreet; Length -= Shortening)
			{
				const auto End = InFrom + Round(FVector2D(FMath::Cos(InHeading), FMath::Sin(InHeading)) * Length);
				auto Path = Route(InFrom, End, Bend * Length);
				if (Path.IsEmpty() || Path.Num() > DetourLimit * Length + Shortening) continue;

				// Where it would run beside another street there is no room for plots between them: it stops there.
				// One that is beside another from the moment it has left its own is not laid at all.
				int32 Keep = Path.Num();
				auto bLeft = false;
				for (int32 At = 1; At < Path.Num(); ++At)
				{
					if (Dist(Path[At], InFrom) <= InApart + LeaveSlack) continue;
					if (IsStreetWithin(Path[At], InApart))
					{
						if (!bLeft) return false;
						Keep = At;
						break;
					}
					bLeft = true;
				}
				Path.SetNum(Keep);
				if (Path.Num() < LeastStreet) continue;
				OutPath = MoveTemp(Path);
				return true;
			}
			return false;
		}

		void FTownBuilder::Pave(const FStreetDraft& InDraft, int32 InFrom)
		{
			const int32 Low = InDraft.LowSide();
			const int32 High = InDraft.HighSide();
			for (int32 At = InFrom; At < InDraft.Street.Path.Num(); ++At)
			{
				const auto Middle = InDraft.Street.Path[At];
				for (int32 Y = Low; Y <= High; ++Y)
				{
					for (int32 X = Low; X <= High; ++X)
					{
						const auto Tile = Middle + FIntPoint(X, Y);
						if (!IsOpen(Tile) || UseAt(Tile) != ETownUse::Free) continue;
						const auto Corner = Middle + FIntPoint(X, 0);
						if (Tile != Middle && !((X == 0 || CanStep(Middle, Corner)) && (Y == 0 || CanStep(Corner, Tile)))) continue;
						SetUse(Tile, ETownUse::Street);
					}
				}
			}
		}

		void FTownBuilder::LayMainStreet()
		{
			// Each arm heads out from the square; a blocked heading is turned a little either way. Both bend the
			// same way round, so the street sweeps through the square in one long S.
			const float Sway = Stream.FRand() < 0.5f ? -1.f : 1.f;
			const auto Arm = [this, Sway](float InHeading, float InLength)
			{
				constexpr float TurnStep = 0.26f;
				constexpr int32 Turns[] = { 0, 1, -1, 2, -2, 3, -3 };
				const float Bend = Sway * Stream.FRandRange(0.18f, 0.4f);
				for (float Length = InLength; Length >= LeastStreet; Length -= 4.f)
				{
					for (const int32 Turn : Turns)
					{
						const float Heading = InHeading + TurnStep * Turn;
						const auto End = Centre + Round(FVector2D(FMath::Cos(Heading), FMath::Sin(Heading)) * Length);
						auto Path = Route(Centre, End, Bend * Length);
						if (!Path.IsEmpty() && Path.Num() <= DetourLimit * Length) return Path;
					}
				}
				return TArray<FIntPoint>();
			};

			const auto ToFarm = Arm(FarmHeading, Radius * 0.92f);
			const auto Away = Arm(FarmHeading + UE_PI + Stream.FRandRange(-0.6f, 0.6f), Radius * Stream.FRandRange(0.6f, 0.85f));

			FStreetDraft Draft;
			Draft.Street.Kind = ETownStreetKind::Main;
			Draft.Width = MainWidth;
			Draft.Street.Path = ToFarm;
			Algo::Reverse(Draft.Street.Path);
			if (Draft.Street.Path.IsEmpty()) Draft.Street.Path.Add(Centre);
			for (int32 At = 1; At < Away.Num(); ++At) Draft.Street.Path.Add(Away[At]);
			// It is kept across the square; the far end only as far as something stands along it.
			const int32 AtCentre = FMath::Max(ToFarm.Num() - 1, 0);
			Draft.Needed = FMath::Min(AtCentre + FMath::Max(SquareHalf.X, SquareHalf.Y), Draft.Street.Path.Num() - 1);
			Pave(Draft, 0);
			Streets.Add(MoveTemp(Draft));
		}

		float FTownBuilder::HeadingAt(const TArray<FIntPoint>& InPath, int32 InAt) const
		{
			const auto From = InPath[FMath::Max(InAt - TangentReach, 0)];
			const auto To = InPath[FMath::Min(InAt + TangentReach, InPath.Num() - 1)];
			return FMath::Atan2(static_cast<float>(To.Y - From.Y), static_cast<float>(To.X - From.X));
		}

		void FTownBuilder::LaySideStreets()
		{
			struct FBranch
			{
				int32 At;
				int32 Turn;
				float FromCentre;
			};
			const auto& Main = Streets[0].Street.Path;
			const int32 Middle = Main.IndexOfByKey(Centre);
			TArray<FBranch> Branches;
			// Past the streets off the square, or the first turnings would only run beside them.
			const float FirstTurn = static_cast<float>(ApartSide + MainWidth);
			for (const int32 Direction : { -1, 1 })
			{
				int32 Turn = Stream.RandRange(0, 1) * 2 - 1;
				for (float Step = FirstTurn + Stream.FRandRange(0.f, 3.f); ; Step += Stream.FRandRange(TurningStep, TurningStepMost))
				{
					const int32 At = Middle + Direction * FMath::RoundToInt32(Step);
					if (At < 2 || At > Main.Num() - 3) break;
					Branches.Add({ At, Turn, Dist(Main[At], Centre) });
					// Now and then a crossroads instead of a single turning.
					if (Stream.FRand() < 0.35f) Branches.Add({ At, -Turn, Dist(Main[At], Centre) });
					Turn = -Turn;
				}
			}
			// A street off each side of the square, across the main one.
			if (Middle != INDEX_NONE)
			{
				for (const int32 Turn : { -1, 1 }) Branches.Add({ Middle, Turn, 0.f });
			}
			Branches.StableSort([](const FBranch& A, const FBranch& B) { return A.FromCentre < B.FromCentre; });

			for (const auto& Branch : Branches)
			{
				const auto From = Streets[0].Street.Path[Branch.At];
				const float Heading = HeadingAt(Streets[0].Street.Path, Branch.At)
					+ Branch.Turn * (UE_HALF_PI + Stream.FRandRange(-0.5f, 0.5f));
				const float Reach = 1.f - 0.3f * Branch.FromCentre / Radius;
				const float Length = Stream.FRandRange(0.5f, 0.9f) * Radius * Reach;
				FStreetDraft Draft;
				Draft.Parent = 0;
				Draft.ParentIndex = Branch.At;
				if (!GrowStreet(From, Heading, Length, ApartSide, Draft.Street.Path)) continue;
				Pave(Draft, 0);
				Streets.Add(MoveTemp(Draft));
			}
		}

		// Smaller ways off the streets there are, between InFrom and InTo of the way along each.
		void FTownBuilder::LayLanes(float InFrom, float InTo)
		{
			const int32 NumStreets = Streets.Num();
			for (int32 Parent = 1; Parent < NumStreets; ++Parent)
			{
				if (Streets[Parent].bLoop || Streets[Parent].Street.Path.Num() < 2 * LeastStreet) continue;
				const int32 At = FMath::RoundToInt32(Stream.FRandRange(InFrom, InTo) * (Streets[Parent].Street.Path.Num() - 1));
				const auto From = Streets[Parent].Street.Path[At];
				const int32 Turn = Stream.RandRange(0, 1) * 2 - 1;
				const float Along = HeadingAt(Streets[Parent].Street.Path, At);
				const float Length = Stream.FRandRange(0.2f, 0.45f) * Radius;
				for (const int32 Way : { Turn, -Turn })
				{
					FStreetDraft Draft;
					Draft.Street.Kind = ETownStreetKind::Lane;
					Draft.Width = LaneWidth;
					Draft.Parent = Parent;
					Draft.ParentIndex = At;
					const float Heading = Along + Way * (UE_HALF_PI + Stream.FRandRange(-0.6f, 0.6f));
					if (!GrowStreet(From, Heading, Length, ApartLane, Draft.Street.Path)) continue;
					Pave(Draft, 0);
					Streets.Add(MoveTemp(Draft));
					break;
				}
			}
		}

		// Back lanes joining the end of one street to another: a town that grew has ways round.
		void FTownBuilder::LayLoops()
		{
			int32 Loops = 0;
			const int32 NumStreets = Streets.Num();
			for (int32 From = 1; From < NumStreets && Loops < MaxLoops; ++From)
			{
				const auto End = Streets[From].Street.Path.Last();
				auto Target = FIntPoint::NoneValue;
				int32 TargetStreet = INDEX_NONE;
				int32 TargetAt = 0;
				float Best = static_cast<float>(LoopFar);
				for (int32 Other = 0; Other < NumStreets; ++Other)
				{
					if (Other == From || Other == Streets[From].Parent) continue;
					const auto& Path = Streets[Other].Street.Path;
					for (int32 At = 0; At < Path.Num(); ++At)
					{
						const float Distance = Dist(Path[At], End);
						if (Distance < LoopNear || Distance >= Best) continue;
						Best = Distance;
						Target = Path[At];
						TargetStreet = Other;
						TargetAt = At;
					}
				}
				if (Target == FIntPoint::NoneValue) continue;

				FStreetDraft Draft;
				Draft.Street.Kind = ETownStreetKind::Lane;
				Draft.Width = LaneWidth;
				Draft.Parent = From;
				Draft.ParentIndex = Streets[From].Street.Path.Num() - 1;
				Draft.bLoop = true;
				Draft.Street.Path = Route(End, Target, (Hash01(End, Salt) - 0.5f) * Best * 0.6f);
				if (Draft.Street.Path.IsEmpty() || Draft.Street.Path.Num() > DetourLimit * Best) continue;
				Draft.Target = TargetStreet;
				Draft.TargetIndex = TargetAt;
				Pave(Draft, 0);
				Streets.Add(MoveTemp(Draft));
				++Loops;
			}
		}

		void FTownBuilder::LayGreen()
		{
			struct FSpot
			{
				FIntPoint Min = FIntPoint::ZeroValue;
				FIntPoint Size = FIntPoint::ZeroValue;
				int32 Street = INDEX_NONE;
				int32 At = 0;
				float Score = MAX_flt;
			};
			const auto Fits = [this](const FIntPoint& InMin, const FIntPoint& InSize)
			{
				const auto* First = Grid.FindTile(InMin);
				if (!First) return false;
				for (int32 Y = 0; Y < InSize.Y; ++Y)
				{
					for (int32 X = 0; X < InSize.X; ++X)
					{
						if (!IsBareAt(InMin + FIntPoint(X, Y), First->Height)) return false;
					}
				}
				return true;
			};
			const auto IsNearWater = [this](const FIntPoint& InTile)
			{
				for (int32 Y = -GreenWaterReach; Y <= GreenWaterReach; ++Y)
				{
					for (int32 X = -GreenWaterReach; X <= GreenWaterReach; ++X)
					{
						const auto* Data = Grid.FindTile(InTile + FIntPoint(X, Y));
						if (Data && Data->IsWater()) return true;
					}
				}
				return false;
			};

			const auto Wanted = Count < SmallTownCount ? SmallGreen : LargeGreen;
			FSpot Best;
			for (const auto& Size : { Wanted, SmallGreen })
			{
				// Off a side street or a lane; the main street only when none has room.
				for (int32 Street = Size == SmallGreen ? 0 : 1; Street < Streets.Num(); ++Street)
				{
					const auto& Path = Streets[Street].Street.Path;
					for (int32 At = 2; At < Path.Num(); At += 2)
					{
						for (const auto& Out : FTileGrid::GetCardinalOffsets())
						{
							const auto Turned = Out.X != 0 ? FIntPoint(Size.Y, Size.X) : Size;
							// The rectangle whose nearer edge lies against the street, on whichever side of its middle it is.
							const int32 Width = Streets[Street].Width;
							const auto Near = Path[At] + Out * (Out.X + Out.Y > 0 ? (Width > 1 ? 2 : 1) : (Width > 2 ? 2 : 1));
							const auto Min = Near - FIntPoint(Out.X > 0 ? 0 : Out.X < 0 ? Turned.X - 1 : Turned.X / 2,
								Out.Y > 0 ? 0 : Out.Y < 0 ? Turned.Y - 1 : Turned.Y / 2);
							const auto Middle = Min + Turned / 2;
							const float FromCentre = Dist(Middle, Centre);
							if (FromCentre < GreenNotNearer) continue;
							float Score = FMath::Abs(FromCentre - GreenPlace * Radius) + ScoreJitter * Hash01(Min, Salt);
							if (Score - GreenWaterBonus >= Best.Score || !Fits(Min, Turned)) continue;
							if (IsNearWater(Middle)) Score -= GreenWaterBonus;
							if (Score >= Best.Score) continue;
							Best = { Min, Turned, Street, At, Score };
						}
					}
				}
				if (Best.Street != INDEX_NONE) break;
			}
			if (Best.Street == INDEX_NONE) return;

			for (int32 Y = 0; Y < Best.Size.Y; ++Y)
			{
				for (int32 X = 0; X < Best.Size.X; ++X)
				{
					// Rounded corners.
					if ((X == 0 || X == Best.Size.X - 1) && (Y == 0 || Y == Best.Size.Y - 1)) continue;
					SetUse(Best.Min + FIntPoint(X, Y), ETownUse::Green);
				}
			}
			Green = Best.Min + Best.Size / 2;
			Streets[Best.Street].Needed = FMath::Max(Streets[Best.Street].Needed,
				FMath::Min(Best.At + FMath::Max(Best.Size.X, Best.Size.Y) / 2, Streets[Best.Street].Street.Path.Num() - 1));
		}

		void FTownBuilder::Claim(const FTownBuilding& InBuilding)
		{
			const int32 Gap = Stream.FRand() < WideGapChance ? 2 : 1;
			for (int32 Y = InBuilding.NW.Y - Gap; Y <= InBuilding.GetMax().Y + Gap; ++Y)
			{
				for (int32 X = InBuilding.NW.X - Gap; X <= InBuilding.GetMax().X + Gap; ++X)
				{
					if (InWindow(FIntPoint(X, Y))) Spaced[Index(FIntPoint(X, Y))] = true;
				}
			}
			for (int32 Y = InBuilding.NW.Y; Y <= InBuilding.GetMax().Y; ++Y)
			{
				for (int32 X = InBuilding.NW.X; X <= InBuilding.GetMax().X; ++X) SetUse(FIntPoint(X, Y), ETownUse::Building);
			}
			Buildings.Add(InBuilding);
		}

		void FTownBuilder::PlaceWellAndBoard()
		{
			// The well a little off the middle, where the main street does not run over it.
			const auto Spot = [this](const FIntPoint& InAim, ETownBuildingKind InKind)
			{
				FTownBuilding Building;
				float Best = MAX_flt;
				for (int32 Y = -SquareHalf.Y; Y <= SquareHalf.Y; ++Y)
				{
					for (int32 X = -SquareHalf.X; X <= SquareHalf.X; ++X)
					{
						const auto Candidate = FaceCentre(InKind, Centre + FIntPoint(X, Y));
						if (!FitsOnSquare(Candidate)) continue;
						const float Score = Dist(Candidate.NW, InAim) + Hash01(Candidate.NW, Salt);
						if (Score >= Best) continue;
						Best = Score;
						Building = Candidate;
					}
				}
				if (Best == MAX_flt) return;

				Claim(Building);
				Fronts.Add(FFront());
			};

			const auto Along = FVector2D(FMath::Cos(FarmHeading), FMath::Sin(FarmHeading));
			const auto Across = FVector2D(-Along.Y, Along.X);
			Spot(Centre + Round(Across * 2.5), ETownBuildingKind::Well);
			Spot(Centre + Round(Along * FMath::Max(SquareHalf.X, SquareHalf.Y) - Across * 3.0), ETownBuildingKind::Noticeboard);
		}

		// Something standing on the square at InNW with its front to the middle.
		FTownBuilding FTownBuilder::FaceCentre(ETownBuildingKind InKind, const FIntPoint& InNW) const
		{
			const auto Shape = FootprintOf(InKind);
			FTownBuilding Building;
			Building.Kind = InKind;
			Building.NW = InNW;
			const auto Offset = FVector2D(Centre) - (FVector2D(InNW) + FVector2D(Shape.X - 1, Shape.Y - 1) * 0.5);
			Building.Facing = FMath::Abs(Offset.X) >= FMath::Abs(Offset.Y)
				? (Offset.X >= 0 ? ETileDirection::East : ETileDirection::West)
				: (Offset.Y >= 0 ? ETileDirection::South : ETileDirection::North);
			const auto Front = TileData::GetDirectionOffset(Building.Facing);
			Building.Size = Front.X == 0 ? Shape : FIntPoint(Shape.Y, Shape.X);
			Building.Door = InNW + FIntPoint(Front.X < 0 ? -1 : Front.X > 0 ? Building.Size.X : Building.Size.X / 2,
				Front.Y < 0 ? -1 : Front.Y > 0 ? Building.Size.Y : Building.Size.Y / 2);
			return Building;
		}

		// All of it and its doorstep on the square, apart from the rest and clear of the main street.
		bool FTownBuilder::FitsOnSquare(const FTownBuilding& InBuilding) const
		{
			if (!InWindow(InBuilding.Door) || UseAt(InBuilding.Door) != ETownUse::Square) return false;
			for (int32 Y = InBuilding.NW.Y; Y <= InBuilding.GetMax().Y; ++Y)
			{
				for (int32 X = InBuilding.NW.X; X <= InBuilding.GetMax().X; ++X)
				{
					const auto Tile = FIntPoint(X, Y);
					if (!InWindow(Tile) || UseAt(Tile) != ETownUse::Square || !KeepsClear(Tile)) return false;
					for (const auto& Step : Streets[0].Street.Path)
					{
						if (FMath::Max(FMath::Abs(Step.X - X), FMath::Abs(Step.Y - Y)) <= 1) return false;
					}
				}
			}
			return true;
		}

		bool FTownBuilder::PlaceStall(ETownBuildingKind InKind)
		{
			FTownBuilding Best;
			float BestScore = MAX_flt;
			for (int32 Y = -SquareHalf.Y; Y <= SquareHalf.Y; ++Y)
			{
				for (int32 X = -SquareHalf.X; X <= SquareHalf.X; ++X)
				{
					const auto Stall = FaceCentre(InKind, Centre + FIntPoint(X, Y));
					if (!FitsOnSquare(Stall)) continue;

					// Out by the edge of the square, spread along it.
					const float Score = -Dist(Stall.NW, Centre) + 4.f * Hash01(Stall.NW, Salt);
					if (Score >= BestScore) continue;
					BestScore = Score;
					Best = Stall;
				}
			}
			if (BestScore == MAX_flt) return false;

			Claim(Best);
			Fronts.Add(FFront());
			return true;
		}

		bool FTownBuilder::PlaceOnFrontage(ETownBuildingKind InKind)
		{
			const auto Shape = FootprintOf(InKind, 0, MinHouseSide);
			const auto Zone = KindShapes[static_cast<int32>(InKind)].Zone;
			const uint32 KindSalt = Salt ^ (static_cast<uint32>(InKind) * 0x9E3779B9u);
			FCandidate Best;
			Best.Score = MAX_flt;
			for (int32 At = 0; At < Use.Num(); ++At)
			{
				if (!IsPavedUse(Use[At])) continue;
				const auto Frontage = TileAt(At);
				for (const auto& Out : FTileGrid::GetCardinalOffsets())
				{
					for (int32 Yard = 0; Yard <= MaxFrontYard; ++Yard)
					{
						const auto Door = Frontage + Out * Yard;
						if (!InWindow(Door) || !InWindow(Door + Out)) break;

						FCandidate Candidate;
						Candidate.Frontage = Frontage;
						Candidate.Out = Out;
						Candidate.Yard = Yard;
						auto& Building = Candidate.Building;
						Building.Kind = InKind;
						Building.Door = Door;
						Building.Facing = Out.Y > 0 ? ETileDirection::North : Out.Y < 0 ? ETileDirection::South
							: Out.X > 0 ? ETileDirection::West : ETileDirection::East;
						Building.Size = Out.X == 0 ? Shape : FIntPoint(Shape.Y, Shape.X);
						Building.NW = NorthWestBehind(Building);

						const float FromCentre = Dist(Door, Centre);
						float Score = FromCentre;
						const auto bOnSquare = Use[At] == ETownUse::Square;
						switch (Zone)
						{
							case ETownZone::Square: Score = bOnSquare ? FromCentre - Radius : FromCentre; break;
							case ETownZone::Craft: Score = FMath::Abs(FromCentre - 0.35f * Radius); break;
							case ETownZone::Edge: Score = 2.f * FMath::Abs(FromCentre - 0.75f * Radius); break;
							default: Score = bOnSquare ? FromCentre + 0.3f * Radius : FromCentre; break;
						}
						Score += ScoreJitter * Hash01(Door + Out * 7, KindSalt) + 2.f * Hash01(Frontage, KindSalt);
						if (Score >= Best.Score) continue;

						// The yard from the street to the door has to be free and walkable.
						const auto* DoorData = Grid.FindTile(Door);
						if (!DoorData || DoorData->IsSlope()) continue;
						const int32 Level = DoorData->Height;
						auto bFits = true;
						for (int32 Step = 1; Step <= Yard && bFits; ++Step)
						{
							const auto Tile = Frontage + Out * Step;
							bFits = IsOpen(Tile) && UseAt(Tile) == ETownUse::Free && CanStep(Tile - Out, Tile);
						}
						for (int32 Y = 0; Y < Building.Size.Y && bFits; ++Y)
						{
							for (int32 X = 0; X < Building.Size.X && bFits; ++X)
							{
								const auto Tile = Building.NW + FIntPoint(X, Y);
								bFits = IsBareAt(Tile, Level) && KeepsClear(Tile);
							}
						}
						if (!bFits) continue;

						Candidate.Score = Score;
						Best = Candidate;
					}
				}
			}
			if (Best.Score == MAX_flt) return false;

			Claim(Best.Building);
			Fronts.Add({ Best.Frontage, Best.Out });
			// On the square a stall could still be set down on the tile the building faces.
			Spaced[Index(Best.Frontage)] = true;
			for (int32 Step = 1; Step <= Best.Yard; ++Step) SetUse(Best.Frontage + Best.Out * Step, ETownUse::Path);
			return true;
		}

		// Places what it can of InOutWanted and leaves the rest in it.
		void FTownBuilder::PlaceBuildings(TArray<ETownBuildingKind>& InOutWanted)
		{
			TArray<ETownBuildingKind> Left;
			// Kinds that found no room this round.
			TSet<ETownBuildingKind> Hopeless;
			for (const auto Kind : InOutWanted)
			{
				if (!Hopeless.Contains(Kind))
				{
					const auto bStall = KindShapes[static_cast<int32>(Kind)].Zone == ETownZone::Stall;
					if ((bStall && PlaceStall(Kind)) || PlaceOnFrontage(Kind)) continue;
					Hopeless.Add(Kind);
				}
				Left.Add(Kind);
			}
			InOutWanted = MoveTemp(Left);
		}

		// Cuts each street back to the last thing that faces it, and drops those with nothing.
		void FTownBuilder::TrimStreets()
		{
			constexpr int32 Tail = 2;
			// A frontage lies on a street's paving, which is at most a tile off its middle.
			const auto IsFaced = [this](const FIntPoint& InTile)
			{
				return Fronts.ContainsByPredicate([&InTile](const FFront& InFront)
				{
					if (InFront.Tile == FIntPoint::NoneValue) return false;
					const auto Offset = InFront.Tile - InTile;
					return FMath::Max(FMath::Abs(Offset.X), FMath::Abs(Offset.Y)) <= 1;
				});
			};
			const auto Reach = [this](int32 InStreet, int32 InAt)
			{
				Streets[InStreet].Needed = FMath::Max(Streets[InStreet].Needed, InAt);
			};

			// A way round that something faces, or with the green on it, is a street like any other and needs both
			// the streets it joins.
			for (auto& Draft : Streets)
			{
				if (!Draft.bLoop) continue;
				// Faced means a building's street tile is this way's paving and no other street's.
				const auto bUsed = Draft.Needed > 0 || Fronts.ContainsByPredicate([this, &Draft](const FFront& InFront)
				{
					const auto Tile = InFront.Tile;
					if (Tile == FIntPoint::NoneValue || UseAt(Tile) != ETownUse::Street || !Draft.Paves(Tile)) return false;
					return !Streets.ContainsByPredicate([&Tile](const FStreetDraft& InOther) { return !InOther.bLoop && InOther.Paves(Tile); });
				});
				if (!bUsed) continue;
				Draft.Needed = Draft.Street.Path.Num() - 1;
				Reach(Draft.Parent, Draft.ParentIndex);
				Reach(Draft.Target, Draft.TargetIndex);
			}

			// From the last laid to the first, so a branch has its say before the street it leaves.
			for (int32 Street = Streets.Num() - 1; Street >= 0; --Street)
			{
				auto& Draft = Streets[Street];
				if (Draft.bLoop) continue;
				const auto& Path = Draft.Street.Path;
				for (int32 At = Path.Num() - 1; At > Draft.Needed; --At)
				{
					if (!IsFaced(Path[At])) continue;
					Draft.Needed = FMath::Min(At + Tail, Path.Num() - 1);
					break;
				}
				// The street it branches from has to reach it.
				if (Draft.Needed > 0 && Draft.Parent != INDEX_NONE) Reach(Draft.Parent, Draft.ParentIndex);
			}

			// The other ways round only join what is there anyway: they keep no street alive by themselves.
			const auto Reaches = [this](int32 InStreet, int32 InAt)
			{
				return (InStreet == 0 || Streets[InStreet].Needed > 0) && Streets[InStreet].Needed >= InAt;
			};
			for (auto& Draft : Streets)
			{
				if (!Draft.bLoop || !Reaches(Draft.Parent, Draft.ParentIndex) || !Reaches(Draft.Target, Draft.TargetIndex)) continue;
				Draft.Needed = Draft.Street.Path.Num() - 1;
			}

			for (int32 Street = 0; Street < Streets.Num(); ++Street)
			{
				// The main street is always there.
				auto& Draft = Streets[Street];
				Draft.Street.Path.SetNum(Street > 0 && Draft.Needed == 0 ? 0 : Draft.Needed + 1);
			}
			for (auto& State : Use)
			{
				if (State == ETownUse::Street) State = ETownUse::Free;
			}
			for (const auto& Draft : Streets) Pave(Draft, 0);

			// A yard or a door that leaned on a tile the trim took away gets it back.
			for (const auto& Building : Buildings)
			{
				if (InWindow(Building.Door) && UseAt(Building.Door) == ETownUse::Free) SetUse(Building.Door, ETownUse::Path);
			}
		}

		bool FTownBuilder::CanGrow(const FTownBuilding& InFrom, const FTownBuilding& InTo) const
		{
			const int32 Level = Grid.GetTile(InFrom.NW).Height;
			for (int32 Y = InTo.NW.Y - 1; Y <= InTo.GetMax().Y + 1; ++Y)
			{
				for (int32 X = InTo.NW.X - 1; X <= InTo.GetMax().X + 1; ++X)
				{
					const auto Tile = FIntPoint(X, Y);
					if (InFrom.Contains(Tile)) continue;
					if (InTo.Contains(Tile))
					{
						if (!IsBareAt(Tile, Level)) return false;
					}
					else if (InWindow(Tile) && UseAt(Tile) == ETownUse::Building) return false;
				}
			}
			return true;
		}

		// After the streets are cut to length, so that their ground counts as free, and before the gardens, which
		// take what is left behind. The door stays where it is.
		void FTownBuilder::GrowHouses()
		{
			for (int32 Which = 0; Which < Buildings.Num(); ++Which)
			{
				auto& Building = Buildings[Which];
				if (Building.Kind != ETownBuildingKind::House) continue;

				// The size it would like, so that open ground does not make every house the largest.
				const int32 Sizes = MaxHouseSide - MinHouseSide + 1;
				const int32 Wanted = FMath::FloorToInt32(Hash01(Building.Door, Salt ^ HouseSizeSalt) * Sizes);
				for (int32 Extra = Wanted; Extra > 0; --Extra)
				{
					auto Bigger = Building;
					Bigger.Size = FootprintOf(Building.Kind, Extra, MinHouseSide);
					Bigger.NW = NorthWestBehind(Bigger);
					Bigger.Variant = static_cast<uint8>(Extra);
					if (!CanGrow(Building, Bigger)) continue;

					Building = Bigger;
					for (int32 Y = Building.NW.Y; Y <= Building.GetMax().Y; ++Y)
					{
						for (int32 X = Building.NW.X; X <= Building.GetMax().X; ++X) SetUse(FIntPoint(X, Y), ETownUse::Building);
					}
					break;
				}
			}
		}

		void FTownBuilder::PlaceGardens()
		{
			for (int32 Which = 0; Which < Buildings.Num(); ++Which)
			{
				const auto& Building = Buildings[Which];
				const auto Out = Fronts[Which].Out;
				const auto Zone = KindShapes[static_cast<int32>(Building.Kind)].Zone;
				if (Out == FIntPoint::ZeroValue || Zone == ETownZone::Stall) continue;

				const auto Across = FIntPoint(FMath::Abs(Out.Y), FMath::Abs(Out.X));
				const int32 Width = Out.X == 0 ? Building.Size.X : Building.Size.Y;
				const int32 Depth = Out.X == 0 ? Building.Size.Y : Building.Size.X;
				// The first tile behind the building at its low side.
				const auto Corner = FIntPoint(Out.X > 0 ? Building.NW.X + Building.Size.X : Out.X < 0 ? Building.NW.X - 1 : Building.NW.X,
					Out.Y > 0 ? Building.NW.Y + Building.Size.Y : Out.Y < 0 ? Building.NW.Y - 1 : Building.NW.Y);
				const int32 Level = Grid.GetTile(Building.NW).Height;
				const int32 Deepest = Stream.RandRange(1, MaxGarden);

				int32 Rows = 0;
				for (; Rows < Deepest; ++Rows)
				{
					auto bFree = true;
					for (int32 Column = 0; Column < Width; ++Column) bFree &= IsBareAt(Corner + Out * Rows + Across * Column, Level);
					if (!bFree) break;
				}
				for (int32 Row = 0; Row < Rows; ++Row)
				{
					for (int32 Column = 0; Column < Width; ++Column) SetUse(Corner + Out * Row + Across * Column, ETownUse::Garden);
				}
				if (Rows == 0 || Stream.FRand() >= FenceChance) continue;

				// Round the back and down both sides, with a gate somewhere along the back.
				const auto Fence = [this, Level](const FIntPoint& InTile)
				{
					if (IsBareAt(InTile, Level)) SetUse(InTile, ETownUse::Fence);
				};
				const int32 Gate = Stream.RandRange(0, Width - 1);
				for (int32 Column = -1; Column <= Width; ++Column)
				{
					if (Column != Gate) Fence(Corner + Out * Rows + Across * Column);
				}
				for (int32 Row = -Depth / 2; Row < Rows; ++Row)
				{
					Fence(Corner + Out * Row - Across);
					Fence(Corner + Out * Row + Across * Width);
				}
			}
		}

		FTownPlan FTownBuilder::Collect() const
		{
			FTownPlan Plan;
			Plan.Centre = Centre;
			Plan.Green = Green;
			Plan.Entry = Streets[0].Street.Path[0];
			Plan.Buildings = Buildings;
			for (const auto& Draft : Streets)
			{
				if (!Draft.Street.Path.IsEmpty()) Plan.Streets.Add(Draft.Street);
			}
			for (int32 At = 0; At < Use.Num(); ++At)
			{
				switch (Use[At])
				{
					case ETownUse::Street: Plan.StreetTiles.Add(TileAt(At)); break;
					case ETownUse::Square: Plan.SquareTiles.Add(TileAt(At)); break;
					case ETownUse::Green: Plan.GreenTiles.Add(TileAt(At)); break;
					case ETownUse::Path: Plan.PathTiles.Add(TileAt(At)); break;
					case ETownUse::Garden: Plan.GardenTiles.Add(TileAt(At)); break;
					case ETownUse::Fence: Plan.FenceTiles.Add(TileAt(At)); break;
					default: break;
				}
			}
			return Plan;
		}

		FTownPlan FTownBuilder::Build()
		{
			if (!FindSquare()) return {};

			// The farm road and any other road already there: streets may follow it and plots may face it.
			for (int32 At = 0; At < Use.Num(); ++At)
			{
				const auto Tile = TileAt(At);
				if (IsOpen(Tile) && Grid.GetTile(Tile).Type == ETileType::Road) Use[At] = ETownUse::Road;
			}
			LaySquare();
			LayMainStreet();
			LaySideStreets();
			LayLanes(0.45f, 0.8f);
			LayLoops();
			LayGreen();
			PlaceWellAndBoard();

			auto Wanted = MakeShoppingList(Count);
			PlaceBuildings(Wanted);
			// Short of room: more lanes, and another try.
			constexpr int32 MoreRounds = 8;
			for (int32 Round = 0; Round < MoreRounds && !Wanted.IsEmpty(); ++Round)
			{
				const int32 Before = Streets.Num();
				LayLanes(0.2f, 0.95f);
				// A round that lays nothing draws other places the next time.
				if (Streets.Num() == Before) continue;
				PlaceBuildings(Wanted);
			}
			TrimStreets();
			GrowHouses();
			PlaceGardens();
			return Collect();
		}
	}

	FIntPoint FootprintOf(ETownBuildingKind InKind, int32 InVariant, int32 InHouseSide)
	{
		if (InKind == ETownBuildingKind::House)
		{
			const int32 Side = InHouseSide + FMath::Max(InVariant, 0);
			return FIntPoint(Side, Side);
		}
		const auto& Shape = KindShapes[static_cast<int32>(InKind)];
		return FIntPoint(Shape.Width, Shape.Depth);
	}

	TArray<ETownBuildingKind> MakeShoppingList(int32 InCount)
	{
		TArray<ETownBuildingKind> List;
		for (int32 At = 0; At < FMath::Min(InCount, MaxBuildingCount); ++At)
		{
			List.Add(At < static_cast<int32>(UE_ARRAY_COUNT(ShoppingOrder)) ? ShoppingOrder[At] : ETownBuildingKind::House);
		}
		return List;
	}

	FTownPlan Build(const FTileGrid& InGrid, const FTownInput& InInput, const FTownSettings& InSettings)
	{
		return FTownBuilder(InGrid, InInput, InSettings).Build();
	}
}
