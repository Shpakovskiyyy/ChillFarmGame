#pragma once

#include "CoreMinimal.h"
#include "RegionData.h"

struct FTileGridLayout;


// The compact layout is also sampled by terrain meshes. Only generation stores weights per tile.
namespace RegionRules
{
	inline constexpr uint32 LayoutSalt = 0xD431EAAEu;

	// Each side of the divide has an ordered list of regions, starting at zero along
	// the range. Store the warped borders by row and column, independent of tile count.
	struct FBand
	{
		ERegionId Id;
		float Start;
	};

	struct FTileBlend;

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
		FTileBlend Weights(int32 X, int32 Y) const;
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

	struct CHILLFARMGAME_API FLayout
	{
		FLayout();

		FField Field;
		TArray<FRegionSettings> Profiles;

		// In grid coordinates, including samples on the far edge of the last tile.
		FTileBlend Sample(const FIntPoint& Tile) const;
		const FRegionSettings& Profile(ERegionId Id) const { return Profiles[static_cast<int32>(Id)]; }

		template <typename T>
		float Blend(const FTileBlend& Pair, T FRegionSettings::*Setting) const
		{
			if (Pair.Blend == 0.f) return static_cast<float>(Profile(Pair.Primary).*Setting);
			float Value = 0.f;
			for (int32 I = 0; I < Profiles.Num(); ++I) Value += Pair.Weights[I] * (Profiles[I].*Setting);
			return Value;
		}
	};

	struct CHILLFARMGAME_API FMap : FLayout
	{
		TArray<FTileBlend> Tiles;

		bool IsEnabled() const { return !Tiles.IsEmpty(); }
		ERegionId Primary(int32 Index) const { return Tiles.IsEmpty() ? ERegionId::Meadow : Tiles[Index].Primary; }
		const FRegionSettings& At(int32 Index) const { return Profile(Primary(Index)); }

		// Finish the taper on the dry side so channels never divert a wet valley.
		float MesaWeight(int32 Index) const
		{
			return FMath::SmoothStep(0.5f, 1.f, Blend(Index, &FRegionSettings::bMesas));
		}

		template <typename T>
		float Blend(int32 Index, T FRegionSettings::*Setting) const
		{
			if (Tiles.IsEmpty()) return static_cast<float>(Profiles[0].*Setting);
			return FLayout::Blend(Tiles[Index], Setting);
		}
	};

	CHILLFARMGAME_API TArray<FRegionSettings> BuiltInProfiles();

	// At the built-in elevation scale. Keep the wash below the rest of the floor
	// in the continuous field, even though both round down to the same level.
	inline constexpr float LandformNoisePerLevel = 0.1f;
	inline constexpr float WashDepthLevels = 0.25f;

	CHILLFARMGAME_API float MesaLevels(FVector2f Point, uint32 Seed, float Spacing, float Width,
		float Height, float Detail);

	CHILLFARMGAME_API float HillLevels(FVector2D Point, float Height, float Shelf, float Grain);

	CHILLFARMGAME_API FField MakeField(const FTileGridLayout& InLayout, FRandomStream Stream,
		TConstArrayView<FRegionSettings> Profiles);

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
