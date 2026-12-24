// How a group of wild animals behaves: noticing, fleeing, flying up, diving, moving on and leaving.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FaunaGroupSim.h"

using namespace TileTestUtils;

namespace FaunaSimSpecPrivate
{
	inline constexpr int32 MapSize = 96;
	inline constexpr float Frame = 0.05f;
	inline constexpr uint32 Seed = 1234;

	void SetTiles(FTileGrid& InOutGrid, const FIntPoint& InFirst, const FIntPoint& InLast, const FTileMutation& InMutation)
	{
		for (int32 Y = InFirst.Y; Y <= InLast.Y; ++Y)
		{
			for (int32 X = InFirst.X; X <= InLast.X; ++X) InOutGrid.ApplyMutation(FIntPoint(X, Y), InMutation);
		}
	}

	FTileGrid MakeMap()
	{
		FTileGrid Grid(MakeLayout(MapSize, MapSize));
		SetTiles(Grid, FIntPoint(0, 0), FIntPoint(MapSize - 1, MapSize - 1),
			FTileMutation().SetType(ETileType::Grass).SetBiome(EBiomeType::Plains));
		return Grid;
	}

	void AddPond(FTileGrid& InOutGrid, const FIntPoint& InFirst, const FIntPoint& InLast)
	{
		SetTiles(InOutGrid, InFirst, InLast, FTileMutation().SetType(ETileType::Water).SetBiome(EBiomeType::Water));
	}

	bool Nothing(const FIntPoint&) { return false; }

	FFaunaGroupSim MakeGroup(const FFaunaGround& InGround, const TCHAR* InName, int32 InCount, const FIntPoint& InSpot,
		uint32 InSeed = Seed, EFaunaActivity InActivity = EFaunaActivity::Busy)
	{
		FFaunaGroupSim Group;
		Group.Start(InGround, FaunaSpecies::Find(InName), InCount, InSpot, InSeed, InActivity);
		return Group;
	}

	void Run(FFaunaGroupSim& InOutGroup, const FFaunaGround& InGround, float InSeconds, const TOptional<FFaunaThreat>& InThreat = {})
	{
		for (float Time = 0.f; Time < InSeconds; Time += Frame) InOutGroup.Advance(InGround, Frame, InThreat);
	}

	// A farmer west of the westernmost member, so that one is InDistance away and no other is nearer.
	FFaunaThreat ThreatWestOf(const FFaunaGroupSim& InGroup, double InDistance, EFarmerPace InPace)
	{
		auto West = InGroup.GetMembers()[0].Position;
		for (const auto& Member : InGroup.GetMembers()) if (Member.Position.X < West.X) West = Member.Position;
		return FFaunaThreat{ West - FVector2D(InDistance, 0.0), InPace };
	}

	double Nearest(const FFaunaGroupSim& InGroup, const FVector2D& InPoint)
	{
		auto Least = TNumericLimits<double>::Max();
		for (const auto& Member : InGroup.GetMembers()) Least = FMath::Min(Least, FVector2D::Distance(Member.Position, InPoint));
		return Least;
	}

	bool AnyIn(const FFaunaGroupSim& InGroup, EFaunaState InState)
	{
		for (const auto& Member : InGroup.GetMembers()) if (Member.State == InState) return true;
		return false;
	}

	FIntPoint TileOf(const FTileGrid& InGrid, const FVector2D& InPosition)
	{
		return InGrid.GetLayout().WorldToTile(FVector(InPosition, 0.0));
	}
}

BEGIN_DEFINE_SPEC(FFaunaGroupSimSpec, "ChillFarmGame.Fauna.Group", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFaunaGroupSimSpec)

void FFaunaGroupSimSpec::Define()
{
	using namespace FaunaSimSpecPrivate;

	Describe("A farmer coming near", [this]()
	{
		It("is fled from sooner when running than when walking, and later still when standing", [this]()
		{
			const auto Grid = MakeMap();
			const FFaunaGround Ground{ Grid, Nothing };
			const auto& Deer = FaunaSpecies::GetAll()[FaunaSpecies::Find(TEXT("Deer"))];
			const double Between = (Deer.WalkScare + Deer.RunScare) * 0.5;

			auto Walked = MakeGroup(Ground, TEXT("Deer"), 4, FIntPoint(48, 48), Seed, EFaunaActivity::Resting);
			Walked.Advance(Ground, Frame, ThreatWestOf(Walked, Between, EFarmerPace::Walking));
			TestEqual(TEXT("A walker there is not feared"), Walked.GetScares(), 0);
			auto Ran = MakeGroup(Ground, TEXT("Deer"), 4, FIntPoint(48, 48), Seed, EFaunaActivity::Resting);
			Ran.Advance(Ground, Frame, ThreatWestOf(Ran, Between, EFarmerPace::Running));
			TestEqual(TEXT("A runner there is"), Ran.GetScares(), 1);

			const double Close = Deer.WalkScare * 0.8;
			auto Still = MakeGroup(Ground, TEXT("Deer"), 4, FIntPoint(48, 48), Seed, EFaunaActivity::Resting);
			Still.Advance(Ground, Frame, ThreatWestOf(Still, Close, EFarmerPace::Still));
			TestEqual(TEXT("Someone standing may be that close"), Still.GetScares(), 0);
		});

		It("sets a herd off together but not in the same instant", [this]()
		{
			const auto Grid = MakeMap();
			const FFaunaGround Ground{ Grid, Nothing };
			auto Herd = MakeGroup(Ground, TEXT("Deer"), 6, FIntPoint(48, 48));
			const auto Threat = ThreatWestOf(Herd, 300.0, EFarmerPace::Walking);

			TArray<int32> SetOff;
			SetOff.Init(INDEX_NONE, 6);
			for (int32 Step = 0; Step < 60; ++Step)
			{
				Herd.Advance(Ground, Frame, Threat);
				for (int32 Index = 0; Index < 6; ++Index)
				{
					if (SetOff[Index] == INDEX_NONE && Herd.GetMembers()[Index].State == EFaunaState::Flee) SetOff[Index] = Step;
				}
			}
			const int32 First = FMath::Min(SetOff);
			const int32 Last = FMath::Max(SetOff);
			TestTrue(TEXT("All of them run"), First != INDEX_NONE);
			TestTrue(TEXT("Within two seconds"), Last * Frame < 2.f);
			TestTrue(TEXT("Not all in one frame"), Last > First);
			TestEqual(TEXT("One fright"), Herd.GetScares(), 1);
		});

		It("sets every one of them off, also when their moments fall in one step", [this]()
		{
			const auto Grid = MakeMap();
			const FFaunaGround Ground{ Grid, Nothing };
			auto Herd = MakeGroup(Ground, TEXT("Deer"), 6, FIntPoint(48, 48));
			const auto Threat = ThreatWestOf(Herd, 300.0, EFarmerPace::Walking);

			// Steps longer than the alarm takes to pass through the herd, so all six are due at once.
			TArray<int32> SetOff;
			SetOff.Init(INDEX_NONE, 6);
			for (int32 Step = 0; Step < 8; ++Step)
			{
				Herd.Advance(Ground, 2.f, Threat);
				for (int32 Index = 0; Index < 6; ++Index)
				{
					if (SetOff[Index] == INDEX_NONE && Herd.GetMembers()[Index].State == EFaunaState::Flee) SetOff[Index] = Step;
				}
			}
			TestFalse(TEXT("None is left standing"), SetOff.Contains(INDEX_NONE));
			TSet<int32> Steps(SetOff);
			TestEqual(TEXT("One way out is searched for in a step"), Steps.Num(), 6);
		});

		It("drives them off, never into trees, water or a field", [this]()
		{
			auto Grid = MakeMap();
			AddPond(Grid, FIntPoint(56, 30), FIntPoint(60, 52));
			SetTiles(Grid, FIntPoint(40, 56), FIntPoint(60, 58), FTileMutation().SetType(ETileType::Farmland));
			for (int32 X = 36; X < 66; X += 3)
			{
				for (int32 Y = 36; Y < 56; Y += 3) Grid.ApplyMutation(FIntPoint(X, Y), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			}
			const FFaunaGround Ground{ Grid, Nothing };
			auto Herd = MakeGroup(Ground, TEXT("Deer"), 5, FIntPoint(47, 47));
			auto Threat = ThreatWestOf(Herd, 400.0, EFarmerPace::Running);
			const double Before = Nearest(Herd, Threat.Position);

			int32 Trespasses = 0;
			// The farmer runs after them for a while.
			for (int32 Step = 0; Step < 400; ++Step)
			{
				const auto Way = (Herd.GetCentre() - Threat.Position).GetSafeNormal();
				Threat.Position += Way * 500.0 * Frame;
				Herd.Advance(Ground, Frame, Threat);
				for (const auto& Member : Herd.GetMembers())
				{
					Trespasses += FaunaGround::CanStand(Ground, TileOf(Grid, Member.Position), EFaunaFooting::Land) ? 0 : 1;
				}
			}
			TestEqual(TEXT("Steps into closed ground"), Trespasses, 0);
			Run(Herd, Ground, 4.f);
			TestTrue(TEXT("They got away"), Nearest(Herd, Threat.Position) > Before);
		});

		It("leaves a cornered one frozen rather than through the wall", [this]()
		{
			auto Grid = MakeMap();
			SetTiles(Grid, FIntPoint(46, 46), FIntPoint(50, 50), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			SetTiles(Grid, FIntPoint(48, 48), FIntPoint(48, 48), FTileMutation().SetFlag(ETileFlags::Occupied, false));
			const FFaunaGround Ground{ Grid, Nothing };
			auto One = MakeGroup(Ground, TEXT("Rabbit"), 1, FIntPoint(48, 48));
			Run(One, Ground, 3.f, ThreatWestOf(One, 300.0, EFarmerPace::Walking));
			TestEq(*this, TEXT("Still on its tile"), TileOf(Grid, One.GetMembers()[0].Position), FIntPoint(48, 48));
		});

		It("puts songbirds in the air and down again further off", [this]()
		{
			const auto Grid = MakeMap();
			const FFaunaGround Ground{ Grid, Nothing };
			auto Flock = MakeGroup(Ground, TEXT("Songbird"), 6, FIntPoint(48, 48));
			const auto Threat = ThreatWestOf(Flock, 150.0, EFarmerPace::Walking);

			Run(Flock, Ground, 1.2f, Threat);
			auto Highest = 0.f;
			for (const auto& Member : Flock.GetMembers()) Highest = FMath::Max(Highest, Member.Altitude);
			TestTrue(TEXT("Up"), Highest > 100.f);
			Run(Flock, Ground, 12.f, Threat);
			TestFalse(TEXT("All down"), AnyIn(Flock, EFaunaState::Fly));
			for (const auto& Member : Flock.GetMembers()) TestEqual(TEXT("On the ground"), Member.Altitude, 0.f);
			TestTrue(TEXT("Well away"), Nearest(Flock, Threat.Position) > 800.0);
		});

		It("sends a frog into the water and lets it up once quiet", [this]()
		{
			auto Grid = MakeMap();
			AddPond(Grid, FIntPoint(49, 44), FIntPoint(56, 52));
			const FFaunaGround Ground{ Grid, Nothing };
			auto Frog = MakeGroup(Ground, TEXT("Frog"), 1, FIntPoint(48, 48));
			const auto Shore = Frog.GetMembers()[0].Position;

			Run(Frog, Ground, 2.f, ThreatWestOf(Frog, 100.0, EFarmerPace::Walking));
			TestTrue(TEXT("Gone under"), AnyIn(Frog, EFaunaState::Under));
			Run(Frog, Ground, 25.f);
			TestFalse(TEXT("Up again"), AnyIn(Frog, EFaunaState::Under));
			TestTrue(TEXT("Back where it sat, or hopped along the shore"), FVector2D::Distance(Frog.GetMembers()[0].Position, Shore) < 600.0);
		});

		It("lets ducks paddle off on the water, and fly when pressed", [this]()
		{
			auto Grid = MakeMap();
			AddPond(Grid, FIntPoint(30, 30), FIntPoint(70, 70));
			const FFaunaGround Ground{ Grid, Nothing };
			const auto& Duck = FaunaSpecies::GetAll()[FaunaSpecies::Find(TEXT("Duck"))];

			auto Paddling = MakeGroup(Ground, TEXT("Duck"), 3, FIntPoint(50, 50));
			Run(Paddling, Ground, 1.5f, ThreatWestOf(Paddling, Duck.RunScare * 0.9, EFarmerPace::Running));
			TestTrue(TEXT("Swimming off"), AnyIn(Paddling, EFaunaState::Flee));
			TestFalse(TEXT("Not flying"), AnyIn(Paddling, EFaunaState::Fly));

			auto Pressed = MakeGroup(Ground, TEXT("Duck"), 3, FIntPoint(50, 50));
			Run(Pressed, Ground, 1.5f, ThreatWestOf(Pressed, 100.0, EFarmerPace::Walking));
			TestTrue(TEXT("Flying"), AnyIn(Pressed, EFaunaState::Fly));
		});
	});

	Describe("Left alone", [this]()
	{
		It("they feed, look and wander out of step, on ground they may use", [this]()
		{
			auto Grid = MakeMap();
			SetTiles(Grid, FIntPoint(52, 44), FIntPoint(53, 52), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			const FFaunaGround Ground{ Grid, Nothing };
			auto Herd = MakeGroup(Ground, TEXT("Deer"), 5, FIntPoint(48, 48));

			TSet<int32> Seen;
			int32 MostAlike = 0;
			int32 Trespasses = 0;
			for (int32 Step = 0; Step < 1200; ++Step)
			{
				Herd.Advance(Ground, Frame, {});
				TMap<EFaunaState, int32> Doing;
				for (const auto& Member : Herd.GetMembers())
				{
					Seen.Add(static_cast<int32>(Member.State));
					++Doing.FindOrAdd(Member.State);
					Trespasses += FaunaGround::CanStand(Ground, TileOf(Grid, Member.Position), EFaunaFooting::Land) ? 0 : 1;
				}
				if (Doing.Num() == 1) ++MostAlike;
			}
			TestTrue(TEXT("Feeding, looking, walking and more"), Seen.Num() >= 3);
			TestEqual(TEXT("Steps into closed ground"), Trespasses, 0);
			TestTrue(TEXT("Rarely all doing the same"), MostAlike < 500);
			TestTrue(TEXT("Still together"), Nearest(Herd, Herd.GetCentre()) < 800.0);
		});

		It("two groups of a kind do not move alike", [this]()
		{
			const auto Grid = MakeMap();
			const FFaunaGround Ground{ Grid, Nothing };
			auto One = MakeGroup(Ground, TEXT("Rabbit"), 3, FIntPoint(48, 48), 1);
			auto Other = MakeGroup(Ground, TEXT("Rabbit"), 3, FIntPoint(48, 48), 2);
			auto Same = MakeGroup(Ground, TEXT("Rabbit"), 3, FIntPoint(48, 48), 1);
			Run(One, Ground, 20.f);
			Run(Other, Ground, 20.f);
			Run(Same, Ground, 20.f);
			TestTrue(TEXT("Another seed, another way"), !One.GetCentre().Equals(Other.GetCentre(), 1.0));
			TestTrue(TEXT("The same seed, the same way"), One.GetCentre().Equals(Same.GetCentre(), 0.01));
		});

		It("lie down when resting", [this]()
		{
			const auto Grid = MakeMap();
			const FFaunaGround Ground{ Grid, Nothing };
			auto Herd = MakeGroup(Ground, TEXT("Deer"), 4, FIntPoint(48, 48), Seed, EFaunaActivity::Resting);
			int32 Resting = 0;
			for (const auto& Member : Herd.GetMembers()) Resting += Member.State == EFaunaState::Rest ? 1 : 0;
			TestEqual(TEXT("All down at first"), Resting, 4);
		});

		It("move on one after another and arrive", [this]()
		{
			const auto Grid = MakeMap();
			const FFaunaGround Ground{ Grid, Nothing };
			auto Herd = MakeGroup(Ground, TEXT("Deer"), 4, FIntPoint(30, 48));
			Herd.MoveTo(Ground, FIntPoint(44, 48));
			Herd.Advance(Ground, Frame, {});
			int32 Walking = 0;
			for (const auto& Member : Herd.GetMembers()) Walking += Member.State == EFaunaState::Walk ? 1 : 0;
			TestTrue(TEXT("Not all at once"), Walking < 4);

			Run(Herd, Ground, 60.f);
			const auto There = FVector2D(Grid.GetLayout().TileCenter(FIntPoint(44, 48)));
			TestTrue(TEXT("Arrived"), FVector2D::Distance(Herd.GetCentre(), There) < 700.0);
		});

		It("make off when their hours end", [this]()
		{
			const auto Grid = MakeMap();
			const FFaunaGround Ground{ Grid, Nothing };
			auto Herd = MakeGroup(Ground, TEXT("Deer"), 4, FIntPoint(48, 48));
			const auto Farmer = ThreatWestOf(Herd, 2000.0, EFarmerPace::Still).Position;
			const double Before = Nearest(Herd, Farmer);
			Herd.Leave(Ground, Farmer);
			Run(Herd, Ground, 20.f);
			TestTrue(TEXT("Marked as leaving"), Herd.IsLeaving());
			TestTrue(TEXT("Further off"), Nearest(Herd, Farmer) > Before + 500.0);
		});
	});
}

#endif
