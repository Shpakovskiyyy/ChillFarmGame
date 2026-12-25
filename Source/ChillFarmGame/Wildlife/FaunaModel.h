#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"
#include "UObject/SoftObjectPath.h"


// What a wild animal is made of: a body and the parts that move, each a mesh of its own, and how far its coat
// may differ from the next one's.
//
// SM_<Name>_Body holds a socket for every other part, named as the part, where it turns. The tools that make them
// are AssetTools/tools/blender_cut_animals.py, blender_mark_animals.py and ue_import_wild_animals.py.

struct FFaunaRange
{
	float Min = 0.f;
	float Max = 0.f;

	float Pick(const FRandomStream& InRandom) const { return InRandom.FRandRange(Min, Max); }
};

// How different the animals of a model may be. The colours are added to the painted ones: Hue in turns of the
// colour wheel, the others as shares.
struct FFaunaCoat
{
	FFaunaRange Hue;
	FFaunaRange Saturation;
	FFaunaRange Value;
	// How dark the back is.
	FFaunaRange Back;
	// How far the dark markings reach (socks, ear tips, a frog's spots) and the pale ones (tail tip, paws, a
	// fawn's spots), 0 to 1. Below 0 counts as 0, so a range that starts there leaves some animals without.
	FFaunaRange Dark;
	FFaunaRange Pale;
};

// One animal's own coat, in the order M_ToonAnimal reads it from the custom primitive data.
struct FFaunaLook
{
	static inline constexpr int32 NumValues = 6;

	float Hue = 0.f;
	float Saturation = 0.f;
	float Value = 0.f;
	float Back = 0.f;
	float Dark = 0.f;
	float Pale = 0.f;

	TStaticArray<float, NumValues> ToValues() const;
};

// Which members of a group look like this.
enum class EFaunaWho : uint8
{
	All,
	// The first of the group only (the stag).
	First,
	Young,
	Even,
};

struct FFaunaModel
{
	// "Fox" is SM_Fox_Body, SM_Fox_Head and so on.
	FString Name;
	EFaunaWho Who = EFaunaWho::All;
	// The parts besides the body: Head, Leg0 to Leg3 (front left, front right, back left, back right), Wing0, Wing1.
	TArray<FName> Parts;
	// It has a model of its own in the air. Without one it keeps its body and only spreads its wings.
	FString NameAloft;
	TArray<FName> PartsAloft;

	// How far the head goes down to feed, in degrees.
	float FeedPitch = 30.f;
	// How far the body sinks when it lies down, in centimetres.
	float RestDrop = 0.f;
	// A fawn's model is as small as a fawn already, so it takes back what being young makes smaller.
	float Scale = 1.f;
	FFaunaCoat Coat;

	bool Suits(int32 InMember, bool bInYoung) const;
};

namespace FaunaModels
{
	inline const FName BodyPart = TEXT("Body");

	CHILLFARMGAME_API FSoftObjectPath GetMeshPath(const FString& InModel, FName InPart);
	// Every mesh of a model, on the ground and in the air.
	CHILLFARMGAME_API TArray<FSoftObjectPath> GetMeshPaths(const FFaunaModel& InModel);

	// The same seed gives the same coat, so an animal that comes back is the one that left.
	CHILLFARMGAME_API FFaunaLook MakeLook(const FFaunaCoat& InCoat, uint32 InSeed);
}
