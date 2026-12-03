#pragma once

#include "CoreMinimal.h"


namespace PuddleSetupPrivate
{
	// The puddle Custom node's HLSL (defined in PuddleSetupCommandlet.cpp). Shared by the tile material
	// (capacity and dry sides from per-instance custom data) and the terrain (from UV1), so both draw
	// the same puddles.
	extern const TCHAR* const PuddleCode;
}
