#pragma once

#include "CoreMinimal.h"
#include "FarmCalendar.h"

// Which wildlife is out right now. Like the weather and the storm, it is decided by the season and
// the clock only, so nothing is saved and a load gives the same answer.
enum class ECreature : uint8
{
	Butterfly,
	Firefly,
	Bird,
	Frog,
};

namespace WildlifeRules
{
	// Whether one creature is out at a given hour: each range includes its start and excludes its
	// end. Butterfly: spring and summer, its own start and end hours, dry. Firefly: summer, its
	// own start and end hours, dry. Bird: not winter, its own start and end hours, dry. Frog: not
	// winter, its own start and end hours, rain or dry.
	CHILLFARMGAME_API bool IsActive(ECreature InCreature, EFarmSeason InSeason, float InHour, bool bInRaining);
}
