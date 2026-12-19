#include "MenuSceneRules.h"

int32 MenuSceneRules::PickScene(int32 InCount, int32 InSeed, int32 InLastIndex)
{
	if (InCount <= 0) return INDEX_NONE;
	if (InCount == 1) return 0;

	FRandomStream Stream(InSeed);
	if (InLastIndex < 0 || InLastIndex >= InCount) return Stream.RandRange(0, InCount - 1);

	// Draw from the other scenes, then step over the last one.
	const auto Pick = Stream.RandRange(0, InCount - 2);
	return Pick >= InLastIndex ? Pick + 1 : Pick;
}
