#pragma once

#include "Engine/EngineTypes.h"

// The project's own collision channels (Config/DefaultEngine.ini, DefaultChannelResponses).
namespace CFGCollision
{
	// "Ground": a trace channel only the ground blocks (the terrain chunks and the tile pieces, see
	// ATileVisualGrid). Everything else ignores it by default, so a click on a faded tree or rock lands
	// on the ground behind it (D39).
	inline constexpr ECollisionChannel Ground = ECC_GameTraceChannel1;
}
