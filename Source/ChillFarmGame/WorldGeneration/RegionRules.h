#pragma once

#include "CoreMinimal.h"
#include "RegionData.h"

struct FTileGridLayout;


// Generation-only region weights and pure terrain samplers. Distances are in tiles.
namespace RegionRules
{
	inline constexpr uint32 LayoutSalt = 0xD431EAAEu;
	inline constexpr int32 TreeLine = 29;
	inline constexpr int32 SnowLine = 48;

	// Each side of the divide has an ordered list of regions, starting at zero along
	// the range. Store the warped borders by row and column, independent of tile count.
	struct FBand
	{
		ERegionId Id;
		float Start;
	};

	struct CHILLFARMGAME_API FField
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		int32 Turn = 0;
		TArray<FBand> Valley;
		TArray<FBand> Upland;
		TArray<float> Divide;
		TArray<FVector2f> Offsets;

		// X runs downhill, Y along the range. Tile rotates both axes into grid coordinates.
		FIntPoint Tile(int32 X, int32 Y) const;
		void ForEachWeight(int32 X, int32 Y, TFunctionRef<void(ERegionId, float)> Visit) const;
	};

	// Dither categorical choices with the strongest pair. Keep every contribution for
	// continuous settings so the third region never drops out at a junction.
	struct FTileBlend
	{
		ERegionId Primary = ERegionId::Meadow;
		ERegionId Secondary = ERegionId::Meadow;
		float Blend = 0.f;
		float Weights[static_cast<int32>(ERegionId::Count)] = {};

		float Weight(ERegionId Id) const { return Weights[static_cast<int32>(Id)]; }
		bool operator==(const FTileBlend& Other) const = default;
	};

	struct CHILLFARMGAME_API FMap
	{
		FMap();

		FField Field;
		TArray<FRegionSettings> Profiles;
		TArray<FTileBlend> Tiles;

		bool IsEnabled() const { return !Tiles.IsEmpty(); }
		const FRegionSettings& Profile(ERegionId Id) const { return Profiles[static_cast<int32>(Id)]; }
		ERegionId Primary(int32 Index) const { return Tiles.IsEmpty() ? ERegionId::Meadow : Tiles[Index].Primary; }
		const FRegionSettings& At(int32 Index) const { return Profile(Primary(Index)); }

		template <typename T>
		float Blend(int32 Index, T FRegionSettings::*Setting) const
		{
			if (Tiles.IsEmpty() || Tiles[Index].Blend == 0.f) return static_cast<float>(At(Index).*Setting);
			float Value = 0.f;
			for (int32 I = 0; I < Profiles.Num(); ++I) Value += Tiles[Index].Weights[I] * (Profiles[I].*Setting);
			return Value;
		}
	};

	CHILLFARMGAME_API TArray<FRegionSettings> BuiltInProfiles();

	CHILLFARMGAME_API FMap Generate(const FTileGridLayout& InLayout, FRandomStream Stream,
		TArray<FRegionSettings> Profiles);

	struct FRidge
	{
		FVector2f Start;
		FVector2f Delta;
		float InverseLengthSquared;
		float Width;
		float Strength;

		float Relief(const FVector2f& Point) const;
	};

	struct FCrest
	{
		FVector2f Start;
		FVector2f Axis;
		float Length;
		float Peak;
		float Fall;
		float Grade;

		float Relief(const FVector2f& Point) const;
	};

	// Built once by Terrain Noise, independent of water and of the layout stream.
	struct CHILLFARMGAME_API FRelief
	{
		FRelief(const FField& Field, FRandomStream Stream, const FRegionReliefSettings& InSettings);
		float SampleAt(const FField& Field, int32 X, int32 Y) const;

	private:
		FRegionReliefSettings Settings;
		static inline constexpr int32 ReliefPhaseCount = 6;
		float Phase[ReliefPhaseCount];
		TArray<FRidge> Ridges;
		TArray<FCrest> Crests;
	};
}
