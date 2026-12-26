#include "FaunaSpecies.h"

#include "FaunaGroupSim.h"


namespace FaunaSpeciesTable
{
	constexpr uint8 Bit(EBiomeType InBiome) { return 1 << static_cast<uint8>(InBiome); }
	constexpr uint8 Bit(EFarmSeason InSeason) { return 1 << static_cast<uint8>(InSeason); }

	constexpr uint8 Meadows = Bit(EBiomeType::Plains);
	constexpr uint8 Woods = Bit(EBiomeType::Forest);
	constexpr uint8 Heights = Bit(EBiomeType::Mountains);
	constexpr uint8 DryCountry = Bit(EBiomeType::Desert);
	constexpr uint8 Waters = Bit(EBiomeType::Water);

	constexpr uint8 AllYear = Bit(EFarmSeason::Spring) | Bit(EFarmSeason::Summer) | Bit(EFarmSeason::Autumn) | Bit(EFarmSeason::Winter);
	constexpr uint8 NotInWinter = Bit(EFarmSeason::Spring) | Bit(EFarmSeason::Summer) | Bit(EFarmSeason::Autumn);

	const TArray<FName> HeadAndLegs = { TEXT("Head"), TEXT("Leg0"), TEXT("Leg1"), TEXT("Leg2"), TEXT("Leg3") };
	const TArray<FName> HeadOnly = { TEXT("Head") };
	const TArray<FName> HeadAndWings = { TEXT("Head"), TEXT("Wing0"), TEXT("Wing1") };
	const TArray<FName> WingsOnly = { TEXT("Wing0"), TEXT("Wing1") };

	FFaunaSpecies Deer()
	{
		FFaunaSpecies Species;
		Species.Id = TEXT("Deer");
		Species.Kind = EFaunaKind::Walker;
		Species.Biomes = Meadows | Woods | Heights;
		Species.Seasons = AllYear;
		Species.MaxLevel = 32;
		Species.Chance = 0.09f;
		Species.MinCount = 3;
		Species.MaxCount = 6;
		Species.YoungShare = 0.35f;
		Species.Out[0] = { 6.f, 26.f };
		Species.Feeding[0] = { 6.f, 10.5f };
		Species.Feeding[1] = { 16.f, 22.5f };
		Species.KeepAwayTiles = 14;
		Species.SpreadTiles = 4;
		Species.RangeTiles = 14;
		Species.FleeTiles = 20;
		Species.NoticeDistance = 1200.f;
		Species.WalkScare = 650.f;
		Species.RunScare = 1050.f;
		Species.WalkSpeed = 90.f;
		Species.FleeSpeed = 1100.f;
		// Head down it browses the bushes; its neck does not reach the grass.
		FFaunaModel Stag;
		Stag.Name = TEXT("Stag");
		Stag.Who = EFaunaWho::First;
		Stag.Parts = HeadAndLegs;
		Stag.FeedPitch = 90.f;
		Stag.RestDrop = 48.f;
		Stag.Coat = { { -0.006f, 0.016f }, { -0.16f, 0.06f }, { -0.24f, 0.08f }, { 0.f, 1.f } };

		FFaunaModel Fawn;
		Fawn.Name = TEXT("Fawn");
		Fawn.Who = EFaunaWho::Young;
		Fawn.Parts = HeadAndLegs;
		Fawn.FeedPitch = 90.f;
		Fawn.RestDrop = 25.f;
		Fawn.Scale = 1.f / FFaunaGroupSim::YoungSize;
		Fawn.Coat = { { -0.005f, 0.014f }, { -0.1f, 0.06f }, { -0.12f, 0.08f }, { 0.f, 0.5f }, {}, { 0.3f, 0.75f } };

		FFaunaModel Doe;
		Doe.Name = TEXT("Doe");
		Doe.Parts = HeadAndLegs;
		Doe.FeedPitch = 90.f;
		Doe.RestDrop = 46.f;
		Doe.Coat = { { -0.006f, 0.016f }, { -0.16f, 0.06f }, { -0.2f, 0.1f }, { 0.f, 0.9f } };

		Species.Models = { Stag, Fawn, Doe };
		return Species;
	}

	FFaunaSpecies Rabbit()
	{
		FFaunaSpecies Species;
		Species.Id = TEXT("Rabbit");
		Species.Kind = EFaunaKind::Hopper;
		Species.Biomes = Meadows | Woods | DryCountry;
		Species.Seasons = AllYear;
		Species.MaxLevel = 20;
		Species.Chance = 0.16f;
		Species.MinCount = 1;
		Species.MaxCount = 4;
		Species.YoungShare = 0.25f;
		Species.Out[0] = { 6.f, 23.f };
		Species.Feeding[0] = { 6.f, 11.f };
		Species.Feeding[1] = { 15.5f, 23.f };
		Species.KeepAwayTiles = 6;
		Species.SpreadTiles = 3;
		Species.RangeTiles = 7;
		Species.FleeTiles = 10;
		Species.NoticeDistance = 700.f;
		Species.WalkScare = 320.f;
		Species.RunScare = 620.f;
		Species.WalkSpeed = 110.f;
		Species.FleeSpeed = 1050.f;
		Species.DrawScale = 1.2f;
		auto& Model = Species.Models.AddDefaulted_GetRef();
		Model.Name = TEXT("Rabbit");
		Model.Parts = HeadOnly;
		Model.RestDrop = 4.f;
		Model.Coat = { { 0.f, 0.035f }, { -0.3f, 0.3f }, { -0.25f, 0.25f }, { 0.f, 0.8f }, { -0.4f, 0.6f }, { -0.5f, 0.55f } };
		return Species;
	}

	FFaunaSpecies Fox()
	{
		FFaunaSpecies Species;
		Species.Id = TEXT("Fox");
		Species.Kind = EFaunaKind::Walker;
		Species.Biomes = Meadows | Woods | Heights | DryCountry;
		Species.Seasons = AllYear;
		Species.MaxLevel = 32;
		Species.Chance = 0.05f;
		Species.Out[0] = { 6.f, 9.f };
		Species.Out[1] = { 16.f, 26.f };
		Species.Feeding[0] = Species.Out[0];
		Species.Feeding[1] = Species.Out[1];
		Species.KeepAwayTiles = 9;
		Species.SpreadTiles = 6;
		Species.RangeTiles = 16;
		Species.FleeTiles = 18;
		Species.NoticeDistance = 1100.f;
		Species.WalkScare = 520.f;
		Species.RunScare = 900.f;
		Species.WalkSpeed = 150.f;
		Species.FleeSpeed = 1100.f;
		Species.DrawScale = 1.15f;
		auto& Model = Species.Models.AddDefaulted_GetRef();
		Model.Name = TEXT("Fox");
		Model.Parts = HeadAndLegs;
		Model.RestDrop = 16.f;
		Model.Coat = { { -0.01f, 0.02f }, { -0.14f, 0.08f }, { -0.2f, 0.1f }, { 0.f, 0.9f }, { 0.18f, 0.62f }, { 0.2f, 0.62f } };
		return Species;
	}

	FFaunaSpecies Duck()
	{
		FFaunaSpecies Species;
		Species.Id = TEXT("Duck");
		Species.Kind = EFaunaKind::Swimmer;
		Species.Water = EFaunaWater::OnWater;
		Species.Biomes = Meadows | Woods | Heights | DryCountry | Waters;
		Species.Seasons = NotInWinter;
		Species.Chance = 0.4f;
		Species.MinCount = 2;
		Species.MaxCount = 5;
		Species.Out[0] = { 6.f, 22.f };
		Species.Feeding[0] = { 6.f, 12.f };
		Species.Feeding[1] = { 14.f, 20.f };
		Species.KeepAwayTiles = 4;
		Species.SpreadTiles = 3;
		Species.RangeTiles = 9;
		Species.FleeTiles = 10;
		Species.NoticeDistance = 800.f;
		Species.WalkScare = 350.f;
		Species.RunScare = 700.f;
		Species.WalkSpeed = 55.f;
		Species.FleeSpeed = 230.f;
		FFaunaModel Drake;
		Drake.Name = TEXT("Drake");
		Drake.Who = EFaunaWho::Even;
		Drake.Parts = HeadAndWings;
		Drake.FeedPitch = 70.f;
		Drake.Coat = { { -0.01f, 0.01f }, { -0.25f, 0.15f }, { -0.15f, 0.1f }, { 0.f, 0.5f } };

		FFaunaModel Hen;
		Hen.Name = TEXT("DuckHen");
		Hen.Parts = HeadAndWings;
		Hen.FeedPitch = 70.f;
		Hen.Coat = { { -0.004f, 0.016f }, { -0.15f, 0.1f }, { -0.18f, 0.14f }, { 0.f, 0.8f } };

		Species.Models = { Drake, Hen };
		return Species;
	}

	FFaunaSpecies Songbird()
	{
		FFaunaSpecies Species;
		Species.Id = TEXT("Songbird");
		Species.Kind = EFaunaKind::Flyer;
		Species.Biomes = Meadows | Woods;
		Species.Seasons = NotInWinter;
		Species.MaxLevel = 29;
		Species.Chance = 0.16f;
		Species.MinCount = 4;
		Species.MaxCount = 8;
		Species.SharedHours = ECreature::Bird;
		Species.KeepAwayTiles = 3;
		Species.SpreadTiles = 2;
		Species.RangeTiles = 8;
		Species.FleeTiles = 16;
		Species.NoticeDistance = 600.f;
		Species.WalkScare = 280.f;
		Species.RunScare = 560.f;
		Species.WalkSpeed = 70.f;
		Species.FleeSpeed = 620.f;
		Species.DrawScale = 1.3f;
		auto& Model = Species.Models.AddDefaulted_GetRef();
		Model.Name = TEXT("Songbird");
		Model.Parts = HeadOnly;
		Model.NameAloft = TEXT("SongbirdFlying");
		Model.PartsAloft = WingsOnly;
		Model.FeedPitch = 42.f;
		Model.Coat = { { -0.03f, 0.035f }, { -0.25f, 0.12f }, { -0.18f, 0.1f }, { 0.f, 1.f } };
		return Species;
	}

	FFaunaSpecies Frog()
	{
		FFaunaSpecies Species;
		Species.Id = TEXT("Frog");
		Species.Kind = EFaunaKind::Diver;
		Species.Water = EFaunaWater::Shore;
		Species.Biomes = Meadows | Woods | Waters;
		Species.Seasons = NotInWinter;
		Species.MaxLevel = 12;
		Species.Chance = 0.45f;
		Species.MinCount = 2;
		Species.MaxCount = 5;
		Species.SharedHours = ECreature::Frog;
		Species.KeepAwayTiles = 3;
		Species.SpreadTiles = 2;
		Species.RangeTiles = 4;
		Species.FleeTiles = 4;
		Species.NoticeDistance = 450.f;
		Species.WalkScare = 170.f;
		Species.RunScare = 340.f;
		Species.WalkSpeed = 90.f;
		Species.FleeSpeed = 320.f;
		Species.DrawScale = 1.5f;
		auto& Model = Species.Models.AddDefaulted_GetRef();
		Model.Name = TEXT("Frog");
		Model.RestDrop = 1.f;
		Model.Coat = { { -0.035f, 0.04f }, { -0.15f, 0.1f }, { -0.2f, 0.06f }, { 0.f, 0.6f }, { 0.25f, 0.8f } };
		return Species;
	}
}


namespace FaunaSpecies
{
	TConstArrayView<FFaunaSpecies> GetAll()
	{
		static const TArray<FFaunaSpecies> All = {
			FaunaSpeciesTable::Deer(),
			FaunaSpeciesTable::Rabbit(),
			FaunaSpeciesTable::Fox(),
			FaunaSpeciesTable::Duck(),
			FaunaSpeciesTable::Songbird(),
			FaunaSpeciesTable::Frog(),
		};
		return All;
	}

	int32 Find(FName InId)
	{
		const auto All = GetAll();
		for (int32 Index = 0; Index < All.Num(); ++Index) if (All[Index].Id == InId) return Index;
		return INDEX_NONE;
	}
}
