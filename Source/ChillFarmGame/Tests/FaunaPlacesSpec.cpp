// Where the wild animals are: the species table, the ground they may use, and the groups a seed, a day and an
// hour give.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FaunaPlaces.h"

using namespace TileTestUtils;

namespace FaunaPlacesSpecPrivate
{
	inline constexpr int32 MapSize = 96;
	inline constexpr int32 WorldSeed = 4242;

	void SetTiles(FTileGrid& InOutGrid, const FIntPoint& InFirst, const FIntPoint& InLast, const FTileMutation& InMutation)
	{
		for (int32 Y = InFirst.Y; Y <= InLast.Y; ++Y)
		{
			for (int32 X = InFirst.X; X <= InLast.X; ++X) InOutGrid.ApplyMutation(FIntPoint(X, Y), InMutation);
		}
	}

	FTileGrid MakeMap(EBiomeType InBiome = EBiomeType::Plains)
	{
		FTileGrid Grid(MakeLayout(MapSize, MapSize));
		SetTiles(Grid, FIntPoint(0, 0), FIntPoint(MapSize - 1, MapSize - 1), FTileMutation().SetType(ETileType::Grass).SetBiome(InBiome));
		return Grid;
	}

	void AddPond(FTileGrid& InOutGrid, const FIntPoint& InFirst, const FIntPoint& InLast)
	{
		SetTiles(InOutGrid, InFirst, InLast, FTileMutation().SetType(ETileType::Water).SetBiome(EBiomeType::Water));
	}

	bool Nothing(const FIntPoint&) { return false; }

	const FFaunaSpecies& Kind(const TCHAR* InName)
	{
		return FaunaSpecies::GetAll()[FaunaSpecies::Find(InName)];
	}

	// Every group of every species over the whole map.
	TArray<FFaunaGroupPlan> GetAllGroups(const FFaunaGround& InGround, int32 InSeed, int32 InDay)
	{
		TArray<FFaunaGroupPlan> Plans;
		const int32 Cells = MapSize / FaunaPlaces::CellTiles;
		for (int32 Species = 0; Species < FaunaSpecies::GetAll().Num(); ++Species)
		{
			for (int32 Y = 0; Y < Cells; ++Y)
			{
				for (int32 X = 0; X < Cells; ++X)
				{
					const auto Plan = FaunaPlaces::GetGroup(InGround, InSeed, InDay, FFaunaKey{ Species, FIntPoint(X, Y) });
					if (Plan) Plans.Add(*Plan);
				}
			}
		}
		return Plans;
	}

	FString Join(const TArray<FFaunaGroupPlan>& InPlans)
	{
		FString Text;
		for (const auto& Plan : InPlans)
		{
			Text += FString::Printf(TEXT("%d@%d,%d x%d #%u; "), Plan.Key.Species, Plan.Home.X, Plan.Home.Y, Plan.Count, Plan.Seed);
		}
		return Text;
	}
}

BEGIN_DEFINE_SPEC(FFaunaPlacesSpec, "ChillFarmGame.Fauna.Places", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FFaunaPlacesSpec)

void FFaunaPlacesSpec::Define()
{
	using namespace FaunaPlacesSpecPrivate;

	Describe("The species", [this]()
	{
		It("are the six asked for, each with a look and with running feared from further than walking", [this]()
		{
			for (const auto* Name : { TEXT("Deer"), TEXT("Rabbit"), TEXT("Fox"), TEXT("Duck"), TEXT("Songbird"), TEXT("Frog") })
			{
				TestTrue(FString::Printf(TEXT("%s is in the table"), Name), FaunaSpecies::Find(Name) != INDEX_NONE);
			}
			for (const auto& Species : FaunaSpecies::GetAll())
			{
				const auto Name = Species.Id.ToString();
				TestTrue(Name + TEXT(" has a look"), !Species.Models.IsEmpty());
				TestTrue(Name + TEXT(" fears running more than walking"), Species.RunScare > Species.WalkScare);
				TestTrue(Name + TEXT(" notices before it runs from a walker"), Species.NoticeDistance > Species.WalkScare);
				TestTrue(Name + TEXT(" group sizes"), Species.MinCount >= 1 && Species.MaxCount >= Species.MinCount);
			}
		});
	});

	Describe("The ground", [this]()
	{
		It("is closed by farmland, trees and buildings, and cuts no corner", [this]()
		{
			auto Grid = MakeMap();
			Grid.ApplyMutation(FIntPoint(5, 5), FTileMutation().SetType(ETileType::Farmland));
			Grid.ApplyMutation(FIntPoint(6, 6), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			const auto Built = [](const FIntPoint& InTile) { return InTile == FIntPoint(8, 8); };
			const FFaunaGround Ground{ Grid, Built };

			TestTrue(TEXT("Farmland"), FaunaGround::IsBlocked(Ground, FIntPoint(5, 5)));
			TestTrue(TEXT("A tree"), FaunaGround::IsBlocked(Ground, FIntPoint(6, 6)));
			TestTrue(TEXT("A building"), FaunaGround::IsBlocked(Ground, FIntPoint(8, 8)));
			TestTrue(TEXT("Off the map"), FaunaGround::IsBlocked(Ground, FIntPoint(-1, 0)));
			TestFalse(TEXT("Grass"), FaunaGround::IsBlocked(Ground, FIntPoint(2, 2)));
			TestTrue(TEXT("A tree is cover"), FaunaGround::HasCover(Ground, FIntPoint(7, 7)));
			TestFalse(TEXT("A building is not"), FaunaGround::HasCover(Ground, FIntPoint(9, 9)));
			TestFalse(TEXT("Past a tree's corner"), FaunaGround::CanStep(Ground, FIntPoint(5, 6), FIntPoint(6, 7), EFaunaFooting::Land));
			TestTrue(TEXT("Open slant"), FaunaGround::CanStep(Ground, FIntPoint(1, 1), FIntPoint(2, 2), EFaunaFooting::Land));
			TestFalse(TEXT("Into water"), FaunaGround::CanStand(Ground, FIntPoint(2, 2), EFaunaFooting::Water));
		});

		It("does not let a walker up a cliff or over water", [this]()
		{
			auto Grid = MakeMap();
			SetTiles(Grid, FIntPoint(10, 0), FIntPoint(10, MapSize - 1), FTileMutation().SetHeight(2));
			AddPond(Grid, FIntPoint(20, 0), FIntPoint(20, MapSize - 1));
			const FFaunaGround Ground{ Grid, Nothing };

			FFaunaField Field;
			Field.Build(Ground, FIntPoint(15, 15), 8, EFaunaFooting::Land);
			TestFalse(TEXT("The top of the cliff"), Field.Reaches(FIntPoint(10, 15)));
			TestFalse(TEXT("Beyond the water"), Field.Reaches(FIntPoint(22, 15)));
			TestTrue(TEXT("Open land between"), Field.Reaches(FIntPoint(18, 18)));
		});

		It("gives a way round what stands there", [this]()
		{
			auto Grid = MakeMap();
			SetTiles(Grid, FIntPoint(10, 5), FIntPoint(10, 15), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			const FFaunaGround Ground{ Grid, Nothing };

			FFaunaField Field;
			Field.Build(Ground, FIntPoint(8, 10), 10, EFaunaFooting::Land);
			const auto Path = Field.PathTo(FIntPoint(12, 10));
			if (!TestTrue(TEXT("There is a way"), Path.Num() > 0)) return;
			TestEq(*this, TEXT("It ends there"), Path.Last(), FIntPoint(12, 10));
			for (const auto& Tile : Path) TestFalse(TEXT("Never through the trees"), FaunaGround::IsBlocked(Ground, Tile));
		});
	});

	Describe("A home", [this]()
	{
		It("needs the right biome and height, and no people near", [this]()
		{
			auto Grid = MakeMap();
			Grid.ApplyMutation(FIntPoint(30, 30), FTileMutation().SetType(ETileType::Farmland));
			Grid.ApplyMutation(FIntPoint(60, 60), FTileMutation().SetHeight(40));
			const auto Built = [](const FIntPoint& InTile) { return InTile == FIntPoint(80, 80); };
			const FFaunaGround Ground{ Grid, Built };
			const auto& Deer = Kind(TEXT("Deer"));

			TestTrue(TEXT("Open meadow"), FaunaPlaces::Suits(Ground, Deer, FIntPoint(60, 30)));
			TestFalse(TEXT("Beside a field"), FaunaPlaces::Suits(Ground, Deer, FIntPoint(30 + Deer.KeepAwayTiles, 30)));
			TestTrue(TEXT("Past the field"), FaunaPlaces::Suits(Ground, Deer, FIntPoint(31 + Deer.KeepAwayTiles, 30)));
			TestFalse(TEXT("Beside a house"), FaunaPlaces::Suits(Ground, Deer, FIntPoint(75, 75)));
			TestFalse(TEXT("Too high"), FaunaPlaces::Suits(Ground, Deer, FIntPoint(60, 60)));

			const auto Desert = MakeMap(EBiomeType::Desert);
			const FFaunaGround Dry{ Desert, Nothing };
			TestFalse(TEXT("No deer in the badlands"), FaunaPlaces::Suits(Dry, Deer, FIntPoint(40, 40)));
			TestTrue(TEXT("Rabbits there"), FaunaPlaces::Suits(Dry, Kind(TEXT("Rabbit")), FIntPoint(40, 40)));
			TestTrue(TEXT("Foxes there"), FaunaPlaces::Suits(Dry, Kind(TEXT("Fox")), FIntPoint(40, 40)));
		});

		It("puts ducks on a pond and frogs at its shore", [this]()
		{
			auto Grid = MakeMap();
			AddPond(Grid, FIntPoint(40, 40), FIntPoint(47, 47));
			AddPond(Grid, FIntPoint(70, 40), FIntPoint(70, 47));
			const FFaunaGround Ground{ Grid, Nothing };
			const auto& Duck = Kind(TEXT("Duck"));
			const auto& Frog = Kind(TEXT("Frog"));

			TestTrue(TEXT("Duck on the pond"), FaunaPlaces::Suits(Ground, Duck, FIntPoint(43, 43)));
			TestFalse(TEXT("Duck on land"), FaunaPlaces::Suits(Ground, Duck, FIntPoint(30, 30)));
			TestFalse(TEXT("Duck on a ditch"), FaunaPlaces::Suits(Ground, Duck, FIntPoint(70, 43)));
			TestTrue(TEXT("Frog at the shore"), FaunaPlaces::Suits(Ground, Frog, FIntPoint(39, 43)));
			TestFalse(TEXT("Frog away from water"), FaunaPlaces::Suits(Ground, Frog, FIntPoint(36, 43)));
			TestFalse(TEXT("Frog in the pond"), FaunaPlaces::Suits(Ground, Frog, FIntPoint(43, 43)));
			Grid.ApplyMutation(FIntPoint(39, 43), FTileMutation().SetHeight(2));
			TestFalse(TEXT("No frog on a cliff over the pond"), FaunaPlaces::Suits(Ground, Frog, FIntPoint(39, 43)));
		});
	});

	Describe("The groups", [this]()
	{
		It("are the same for the same seed and day, and others on another", [this]()
		{
			auto Grid = MakeMap();
			AddPond(Grid, FIntPoint(40, 40), FIntPoint(52, 52));
			const FFaunaGround Ground{ Grid, Nothing };

			const auto Today = Join(GetAllGroups(Ground, WorldSeed, 3));
			TestTrue(TEXT("There are some"), !Today.IsEmpty());
			TestEqual(TEXT("Asked again"), Join(GetAllGroups(Ground, WorldSeed, 3)), Today);
			TestNotEqual(TEXT("Another day"), Join(GetAllGroups(Ground, WorldSeed, 4)), Today);
			TestNotEqual(TEXT("Another seed"), Join(GetAllGroups(Ground, WorldSeed + 1, 3)), Today);
		});

		It("live on ground that suits them, in the numbers their species has", [this]()
		{
			auto Grid = MakeMap();
			AddPond(Grid, FIntPoint(10, 10), FIntPoint(20, 20));
			AddPond(Grid, FIntPoint(70, 70), FIntPoint(80, 80));
			const FFaunaGround Ground{ Grid, Nothing };

			int32 Count = 0;
			for (int32 Day = 1; Day <= 8; ++Day)
			{
				for (const auto& Plan : GetAllGroups(Ground, WorldSeed, Day))
				{
					const auto& Species = FaunaSpecies::GetAll()[Plan.Key.Species];
					++Count;
					TestTrue(TEXT("The home suits them"), FaunaPlaces::Suits(Ground, Species, Plan.Home));
					TestTrue(TEXT("Group size"), Plan.Count >= Species.MinCount && Plan.Count <= Species.MaxCount);
				}
			}
			TestTrue(TEXT("Groups were checked"), Count > 10);
		});

		It("move through the day to places they can get to", [this]()
		{
			auto Grid = MakeMap();
			SetTiles(Grid, FIntPoint(48, 0), FIntPoint(48, MapSize - 1), FTileMutation().SetHeight(3));
			const FFaunaGround Ground{ Grid, Nothing };

			FFaunaGroupPlan Plan;
			Plan.Key = FFaunaKey{ FaunaSpecies::Find(TEXT("Deer")), FIntPoint(1, 1) };
			Plan.Home = FIntPoint(40, 40);
			Plan.Seed = 77;
			TestEq(*this, TEXT("At home at dawn"), FaunaPlaces::GetSpot(Ground, Plan, 2, 0), Plan.Home);
			int32 Moves = 0;
			for (int32 Leg = 1; Leg <= 6; ++Leg)
			{
				const auto Spot = FaunaPlaces::GetSpot(Ground, Plan, 2, Leg);
				Moves += Spot != Plan.Home ? 1 : 0;
				TestTrue(TEXT("This side of the cliff"), Spot.X < 48);
				TestEq(*this, TEXT("The same when asked again"), FaunaPlaces::GetSpot(Ground, Plan, 2, Leg), Spot);
			}
			TestTrue(TEXT("It does move"), Moves > 3);

			int32 Last = 0;
			for (float Hour = FarmCalendar::DayStartHour; Hour < FarmCalendar::DayEndHour; Hour += 0.25f)
			{
				const int32 Leg = FaunaPlaces::GetLeg(Plan.Seed, 2, Hour);
				TestTrue(TEXT("Stretches only go forward, one at a time"), Leg == Last || Leg == Last + 1);
				Last = Leg;
			}
			TestTrue(TEXT("Several stretches in a day"), Last >= 5);
		});

		It("take cover beside a tree, and ducks by the bank", [this]()
		{
			auto Grid = MakeMap();
			Grid.ApplyMutation(FIntPoint(26, 20), FTileMutation().SetFlag(ETileFlags::Occupied, true));
			AddPond(Grid, FIntPoint(50, 50), FIntPoint(62, 62));
			const FFaunaGround Ground{ Grid, Nothing };

			const auto Cover = FaunaPlaces::GetCover(Ground, Kind(TEXT("Deer")), FIntPoint(20, 20));
			TestTrue(TEXT("Beside the tree"), FaunaGround::HasCover(Ground, Cover));
			const auto AtTree = FVector2D(Grid.GetLayout().TileCenter(FIntPoint(26, 20)));
			TestEqual(TEXT("Not with the farmer at the tree"), FaunaPlaces::GetCover(Ground, Kind(TEXT("Deer")), FIntPoint(20, 20), AtTree), FIntPoint(20, 20));
			const auto Bank = FaunaPlaces::GetCover(Ground, Kind(TEXT("Duck")), FIntPoint(56, 56));
			TestTrue(TEXT("On the water"), Grid.GetTile(Bank).IsWater());
			TestTrue(TEXT("Against the bank"), FaunaGround::CountWater(Ground, Bank, 1) < 9);
		});
	});

	Describe("The hours", [this]()
	{
		It("keep foxes in at noon and have deer lie down then", [this]()
		{
			for (uint32 Seed = 1; Seed <= 20; ++Seed)
			{
				const FFaunaMoment Noon{ 1, 13.f, false, false };
				const FFaunaMoment Dawn{ 1, 7.5f, false, false };
				TestTrue(TEXT("Deer rest at noon"), FaunaPlaces::GetActivity(Kind(TEXT("Deer")), Seed, Noon) == EFaunaActivity::Resting);
				TestTrue(TEXT("Deer feed in the morning"), FaunaPlaces::GetActivity(Kind(TEXT("Deer")), Seed, Dawn) == EFaunaActivity::Busy);
				TestTrue(TEXT("No fox at noon"), FaunaPlaces::GetActivity(Kind(TEXT("Fox")), Seed, Noon) == EFaunaActivity::Away);
				TestTrue(TEXT("Fox at dawn"), FaunaPlaces::GetActivity(Kind(TEXT("Fox")), Seed, Dawn) == EFaunaActivity::Busy);
			}
		});

		It("keep songbirds and frogs to the hours of the ones already heard", [this]()
		{
			const auto At = [](const TCHAR* InName, int32 InDay, float InHour, bool bInRaining)
			{
				return FaunaPlaces::GetActivity(Kind(InName), 5, FFaunaMoment{ InDay, InHour, bInRaining, false }) != EFaunaActivity::Away;
			};
			const int32 Winter = FarmCalendar::DaysPerSeason * 3 + 1;
			TestTrue(TEXT("Songbirds by day"), At(TEXT("Songbird"), 1, 10.f, false));
			TestFalse(TEXT("Not in rain"), At(TEXT("Songbird"), 1, 10.f, true));
			TestFalse(TEXT("Not in winter"), At(TEXT("Songbird"), Winter, 10.f, false));
			TestTrue(TEXT("Frogs in an evening's rain"), At(TEXT("Frog"), 1, 21.f, true));
			TestFalse(TEXT("No frogs at noon"), At(TEXT("Frog"), 1, 12.f, false));
			TestFalse(TEXT("No ducks in winter"), At(TEXT("Duck"), Winter, 10.f, false));
			TestTrue(TEXT("Deer in winter"), At(TEXT("Deer"), Winter, 8.f, false));
		});
	});
}

#endif
