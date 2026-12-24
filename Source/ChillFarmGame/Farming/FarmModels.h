#pragma once

#include "CoreMinimal.h"

class UStaticMesh;


// The finished models of the farm, by name. Their front faces +Y and their foot is at the origin. Whoever draws a thing
// falls back to engine shapes while its model has not been imported.
namespace FarmModels
{
	// The path of SM_<Name>, or null without such a model.
	const TCHAR* FindPath(FName InName);

	UStaticMesh* Find(FName InName);

	// Every name the game asks for.
	TConstArrayView<FName> GetNames();
}
