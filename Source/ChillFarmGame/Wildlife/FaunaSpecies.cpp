#include "FaunaSpecies.h"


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

	// A leg at each corner of the body.
	void AddLegs(TArray<FFaunaPart>& InOutParts, double InAhead, double InBehind, double InAside, double InHip, double InThick, const FLinearColor& InColor)
	{
		for (const double X : { InAhead, InBehind })
		{
			for (const double Y : { -InAside, InAside })
			{
				InOutParts.Add({ EFaunaJoint::Leg, EFaunaShape::Rod, FVector(X, Y, InHip), FVector(InThick, InThick, InHip), InColor });
			}
		}
	}

	// The same part on both sides.
	void AddPair(TArray<FFaunaPart>& InOutParts, FFaunaPart InPart)
	{
		InOutParts.Add(InPart);
		InPart.Offset.Y = -InPart.Offset.Y;
		InOutParts.Add(InPart);
	}

	FFaunaSpecies Deer()
	{
		const auto Coat = FLinearColor(0.36f, 0.17f, 0.06f);
		const auto Dark = FLinearColor(0.14f, 0.07f, 0.03f);
		const auto Pale = FLinearColor(0.8f, 0.72f, 0.55f);
		const auto Antler = FLinearColor(0.55f, 0.45f, 0.3f);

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
		Species.Neck = FVector(42.0, 0.0, 98.0);
		Species.RestDrop = 52.f;
		Species.Parts = {
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(0.0, 0.0, 90.0), FVector(112.0, 46.0, 54.0), Coat },
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(-50.0, 0.0, 96.0), FVector(22.0, 34.0, 30.0), Pale },
			{ EFaunaJoint::Head, EFaunaShape::Rod, FVector(10.0, 0.0, 18.0), FVector(17.0, 17.0, 52.0), Coat, -30.f },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(29.0, 0.0, 44.0), FVector(36.0, 22.0, 24.0), Coat },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(45.0, 0.0, 40.0), FVector(12.0, 12.0, 11.0), Dark },
		};
		AddPair(Species.Parts, { EFaunaJoint::Head, EFaunaShape::Cone, FVector(21.0, 12.0, 60.0), FVector(8.0, 8.0, 20.0), Dark });
		AddPair(Species.Parts, { EFaunaJoint::Head, EFaunaShape::Rod, FVector(24.0, 9.0, 74.0), FVector(5.0, 5.0, 40.0), Antler, -15.f, EFaunaWho::First });
		AddPair(Species.Parts, { EFaunaJoint::Head, EFaunaShape::Rod, FVector(33.0, 15.0, 82.0), FVector(4.0, 4.0, 22.0), Antler, 40.f, EFaunaWho::First });
		AddLegs(Species.Parts, 34.0, -34.0, 14.0, 72.0, 10.0, Dark);
		return Species;
	}

	FFaunaSpecies Rabbit()
	{
		const auto Coat = FLinearColor(0.42f, 0.31f, 0.2f);
		const auto White = FLinearColor(0.9f, 0.88f, 0.82f);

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
		Species.Neck = FVector(13.0, 0.0, 20.0);
		Species.RestDrop = 5.f;
		Species.DrawScale = 1.7f;
		Species.Parts = {
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(0.0, 0.0, 15.0), FVector(36.0, 24.0, 26.0), Coat },
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(-19.0, 0.0, 19.0), FVector(14.0, 15.0, 14.0), White },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(7.0, 0.0, 8.0), FVector(19.0, 16.0, 17.0), Coat },
		};
		AddPair(Species.Parts, { EFaunaJoint::Head, EFaunaShape::Ball, FVector(3.0, 5.0, 24.0), FVector(5.0, 7.0, 24.0), Coat, 15.f });
		return Species;
	}

	FFaunaSpecies Fox()
	{
		const auto Coat = FLinearColor(0.72f, 0.19f, 0.02f);
		const auto Black = FLinearColor(0.03f, 0.02f, 0.02f);
		const auto White = FLinearColor(0.9f, 0.86f, 0.76f);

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
		Species.Neck = FVector(28.0, 0.0, 40.0);
		Species.RestDrop = 22.f;
		Species.DrawScale = 1.3f;
		Species.Parts = {
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(0.0, 0.0, 37.0), FVector(68.0, 24.0, 28.0), Coat },
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(-49.0, 0.0, 38.0), FVector(46.0, 15.0, 16.0), Coat, 10.f },
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(-72.0, 0.0, 42.0), FVector(15.0, 12.0, 12.0), White },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(9.0, 0.0, 9.0), FVector(23.0, 21.0, 19.0), Coat },
			{ EFaunaJoint::Head, EFaunaShape::Cone, FVector(24.0, 0.0, 6.0), FVector(11.0, 11.0, 18.0), White, -90.f },
		};
		AddPair(Species.Parts, { EFaunaJoint::Head, EFaunaShape::Cone, FVector(5.0, 8.0, 23.0), FVector(8.0, 8.0, 15.0), Black });
		AddLegs(Species.Parts, 21.0, -21.0, 8.0, 28.0, 7.0, Black);
		return Species;
	}

	FFaunaSpecies Duck()
	{
		const auto Grey = FLinearColor(0.34f, 0.34f, 0.36f);
		const auto Brown = FLinearColor(0.22f, 0.13f, 0.05f);
		const auto Green = FLinearColor(0.01f, 0.2f, 0.07f);
		const auto Bill = FLinearColor(0.85f, 0.5f, 0.02f);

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
		Species.Neck = FVector(14.0, 0.0, 14.0);
		Species.DrawScale = 1.3f;
		Species.Parts = {
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(0.0, 0.0, 8.0), FVector(44.0, 26.0, 20.0), Grey, 0.f, EFaunaWho::Even },
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(0.0, 0.0, 8.0), FVector(42.0, 25.0, 19.0), Brown, 0.f, EFaunaWho::Odd },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(6.0, 0.0, 11.0), FVector(16.0, 14.0, 15.0), Green, 0.f, EFaunaWho::Even },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(6.0, 0.0, 11.0), FVector(15.0, 13.0, 14.0), Brown, 0.f, EFaunaWho::Odd },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(17.0, 0.0, 9.0), FVector(11.0, 8.0, 4.0), Bill },
		};
		AddPair(Species.Parts, { EFaunaJoint::Wing, EFaunaShape::Ball, FVector(0.0, 9.0, 14.0), FVector(28.0, 30.0, 4.0), Brown });
		return Species;
	}

	FFaunaSpecies Songbird()
	{
		const auto Yellow = FLinearColor(0.85f, 0.62f, 0.02f);
		const auto Olive = FLinearColor(0.12f, 0.13f, 0.02f);
		const auto Dark = FLinearColor(0.03f, 0.03f, 0.03f);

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
		Species.Neck = FVector(7.0, 0.0, 14.0);
		Species.DrawScale = 1.4f;
		Species.Parts = {
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(0.0, 0.0, 11.0), FVector(22.0, 14.0, 15.0), Yellow },
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(-14.0, 0.0, 14.0), FVector(14.0, 6.0, 4.0), Dark, 20.f },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(3.0, 0.0, 5.0), FVector(12.0, 11.0, 11.0), Yellow },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(10.0, 0.0, 5.0), FVector(6.0, 4.0, 3.0), Dark },
		};
		AddPair(Species.Parts, { EFaunaJoint::Wing, EFaunaShape::Ball, FVector(0.0, 5.0, 15.0), FVector(13.0, 18.0, 3.0), Olive });
		return Species;
	}

	FFaunaSpecies Frog()
	{
		const auto Green = FLinearColor(0.35f, 0.8f, 0.02f);
		const auto Pale = FLinearColor(0.9f, 0.9f, 0.3f);
		const auto Black = FLinearColor(0.01f, 0.01f, 0.01f);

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
		Species.Neck = FVector(7.0, 0.0, 9.0);
		Species.RestDrop = 2.f;
		Species.DrawScale = 2.2f;
		Species.Parts = {
			{ EFaunaJoint::Body, EFaunaShape::Ball, FVector(0.0, 0.0, 7.0), FVector(22.0, 19.0, 12.0), Green, 15.f },
			{ EFaunaJoint::Head, EFaunaShape::Ball, FVector(4.0, 0.0, 0.0), FVector(12.0, 15.0, 8.0), Pale },
		};
		AddPair(Species.Parts, { EFaunaJoint::Head, EFaunaShape::Ball, FVector(5.0, 6.0, 5.0), FVector(5.0, 5.0, 5.0), Black });
		AddPair(Species.Parts, { EFaunaJoint::Body, EFaunaShape::Ball, FVector(-6.0, 11.0, 4.0), FVector(16.0, 7.0, 7.0), Green });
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
