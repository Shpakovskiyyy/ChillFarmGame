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
	// end. Butterfly: spring and summer, 8..18, dry. Firefly: summer, 20..26, dry. Bird: not
	// winter, 6..19, dry. Frog: not winter, 19..26, rain or dry.
	CHILLFARMGAME_API bool IsActive(ECreature InCreature, EFarmSeason InSeason, float InHour, bool bInRaining);
}
