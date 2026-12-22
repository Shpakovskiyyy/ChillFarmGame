#include "FarmSaveMigration.h"

#include "FarmSaveGame.h"
#include "ResourceRules.h"
#include "TileFarming.h"


namespace FarmSaveMigration
{
	ETileCarry CarryTile(const FSavedTile& InSaved, const FTileData& InGenerated, FTileData& OutTile)
	{
		constexpr uint8 OccupiedBit = static_cast<uint8>(ETileFlags::Occupied);
		constexpr uint8 WateredBit = static_cast<uint8>(ETileFlags::Watered);
		const auto& Saved = InSaved.Tile;
		const auto bKnown = InSaved.Generated.IsGenerated();
		const auto bSameGround = bKnown && InSaved.Generated == InGenerated;

		OutTile = InGenerated;

		// A station's tile. Nothing to carry: the station is placed again wherever home is now.
		if (Saved.HasFlag(ETileFlags::Occupied)) return ETileCarry::Dropped;

		if (bSameGround)
		{
			OutTile = Saved;
			return ETileCarry::Kept;
		}

		// In generation only resources occupy tiles. The player's tile had none, so it has none now.
		auto Cleared = InGenerated;
		Cleared.Flags &= static_cast<uint8>(~OccupiedBit);

		const auto bField = Saved.Type == ETileType::Farmland;
		if (!TileFarming::CanTill(Cleared))
		{
			// Sand and rock cannot be farmed, but a resource cleared there stays cleared.
			if (bField || !ResourceRules::CanStandOn(Cleared)) return ETileCarry::Dropped;
			OutTile = Cleared;
			return ETileCarry::Redone;
		}

		// Older saves do not say what the tile was before. Farmland is always the player's work; any other
		// surface may just be the old ground, so it is left to the new map.
		const auto bSurfaceChanged = bKnown ? Saved.Type != InSaved.Generated.Type : bField;
		OutTile = Cleared;
		if (bSurfaceChanged) OutTile.Type = Saved.Type;
		if (bField)
		{
			// Preserve the legacy bit for old saves. Only the level determines wetness.
			OutTile.Flags |= static_cast<uint8>(Saved.Flags & WateredBit);
			OutTile.Water = Saved.Water;
		}
		return ETileCarry::Redone;
	}
}
