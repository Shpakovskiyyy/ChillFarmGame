#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"

#include "BackNoteComponent.generated.h"

class ACharacter;


// A sheet of paper on the farmer's back that says "Kick me" (VillageHappeningBook.cpp).
//
// It is only there to be seen: the farmer does not know, and nothing in the game may tell. It sits on the backpack, or
// on the body of a farmer without one, and finds its place from the mesh, so it needs nothing from the character asset.
UCLASS()
class CHILLFARMGAME_API UBackNoteComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	// Puts the note on a character or takes it off. Does nothing when it is that way already.
	static void Show(ACharacter& InCharacter, bool bInShown);

private:
	void Stick(ACharacter& InCharacter);
	void Place(const ACharacter& InCharacter);

	// In world seconds. Until then it looks for its place.
	double SettledAt = 0.0;
};
