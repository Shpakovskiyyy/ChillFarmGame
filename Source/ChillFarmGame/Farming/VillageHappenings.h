#pragma once

#include "CoreMinimal.h"

#include "HappeningMemory.h"
#include "VillagePeople.h"

#include "VillageHappenings.generated.h"

enum class EVillagerSky : uint8;


// Something a happening leaves behind for the rest of the day, while nobody has to act it out. Saved by name.
UENUM()
enum class EVillageMark : uint8
{
	None,
	// On the farmer's back. Only the player may notice: nothing on the screen or in the journal ever names it.
	Note,
	// A villager has them until somebody frightens them.
	Hiccups,
	// The farmer carries a villager's purse.
	Purse,
};

USTRUCT()
struct FVillageMark
{
	GENERATED_BODY()

	UPROPERTY()
	EVillageMark Kind = EVillageMark::None;

	// Whose it is, or who did it.
	UPROPERTY()
	int32 Who = INDEX_NONE;

	// It is over when the day is.
	UPROPERTY()
	int32 Day = 0;
};

// A happening that is over.
USTRUCT()
struct FVillageHappeningRecord
{
	GENERATED_BODY()

	UPROPERTY()
	FName Happening;

	// None when it came to nothing. Nobody remembers those.
	UPROPERTY()
	FName Ending;

	UPROPERTY()
	int32 Day = 0;

	// Which of its themes it was about, so that the next time is about another one.
	UPROPERTY()
	int32 Theme = 0;

	// The villagers in it, in role order.
	UPROPERTY()
	TArray<int32> Cast;

	// The ids of the lines that were said.
	UPROPERTY()
	TArray<FName> Said;
};

// What a save keeps of the happenings: what is over, and the marks of today. A scene that is running is not in it and
// ends on a load, like the villagers' walks and chats, which are not saved either.
USTRUCT()
struct CHILLFARMGAME_API FVillageHappeningsSave
{
	GENERATED_BODY()

	// The newest last.
	UPROPERTY()
	TArray<FVillageHappeningRecord> Records;

	UPROPERTY()
	TArray<FVillageMark> Marks;

	// Null when there is no such mark today.
	const FVillageMark* FindMark(EVillageMark InKind, int32 InDay) const;
	void SetMark(EVillageMark InKind, int32 InWho, int32 InDay);
	void ClearMark(EVillageMark InKind);

	void Record(FVillageHappeningRecord InRecord);
	// Gives the newest record of a happening another ending: the mark it left has come to something.
	void Amend(FName InHappening, FName InEnding);

	// Marks do not outlive the night.
	void RunNight() { Marks.Reset(); }
};


// What a villager does with their feet during a step.
enum class EHappeningMove : uint8
{
	// About their own business, as if nothing were happening.
	OwnWay,
	Stay,
	ToFarmer,
	BehindFarmer,
	// On past the farmer, to the other side.
	PastFarmer,
	AwayFromFarmer,
	// Beside another role (Target).
	ToRole,
	ToWell,
	ToProp,
	ToHome,
	// The same, but they stop while the farmer is not near.
	HomeWithFarmer,
};

enum class EHappeningLook : uint8
{
	// At what they went to, otherwise at the farmer.
	Auto,
	Farmer,
	Well,
	Prop,
};

// Something small that lies on the ground during a happening.
enum class EHappeningProp : uint8
{
	None,
	Hat,
	Purse,
	Flower,
};

enum class EHappeningWhen : uint8
{
	// Everything the step has to say was said.
	Said,
	// Role is where it was sent. Everybody, without a role.
	Arrived,
	Waited,
	// Within Distance of Role, or of the well without a role.
	FarmerNear,
	FarmerFar,
	// Near, and has not moved for Seconds.
	FarmerStill,
	// Has taken a step since this step began.
	FarmerMoves,
	// Near, and at a run.
	FarmerRushes,
	// Walked over the prop.
	FarmerOnProp,
};

enum class EHappeningEffect : uint8
{
	SetMark,
	ClearMark,
	// A stumble that costs nothing.
	KickFarmer,
	// A small movement of the villager's body.
	Nudge,
	DropProp,
	// The wind takes it a bit further, away from Role.
	BlowProp,
	TakeProp,
	Hearts,
	Coins,
	// Tells the player something.
	Tell,
	// Another ending for the happening that left the mark.
	Amend,
};

// Who can play a role. The one with the most points does. Nobody is ruled out for not being the type, unless the
// role asks for more points than they have: a village is small.
struct FHappeningRole
{
	// A point each.
	TArray<EVillagerTrait> Likes;
	// Two points off each.
	TArray<EVillagerTrait> Dislikes;
	TOptional<EVillagerSecret> Secret;
	// To the first role, for two points.
	TOptional<EVillagerTie> Tie;
	// Good friends of the farmer get a point for every two hearts.
	bool bFriend = false;
	// The one the mark is about, and nobody else.
	bool bMarked = false;
	// Anybody but the one the mark is about.
	bool bNotMarked = false;
	int32 LeastPoints = -100;
};

struct FHappeningAct
{
	int32 Role = 0;
	EHappeningMove Move = EHappeningMove::Stay;
	int32 Target = INDEX_NONE;
	bool bRun = false;
	EHappeningLook Look = EHappeningLook::Auto;
};

// Somebody says a line of this name (FHappeningLine::Cue).
struct FHappeningCue
{
	int32 Role = 0;
	const TCHAR* Line = TEXT("");
};

struct FHappeningEffect
{
	EHappeningEffect Kind = EHappeningEffect::Nudge;
	int32 Role = 0;
	EVillageMark Mark = EVillageMark::None;
	EHappeningProp Prop = EHappeningProp::None;
	int32 Amount = 0;
	FText Text;
	// Amend: which happening, and what has come of it.
	const TCHAR* Happening = nullptr;
	const TCHAR* Ending = nullptr;
};

// A choice on the wheel of the villager who plays Role. The label may use names, like a line.
struct FHappeningOffer
{
	int32 Role = 0;
	FText Label;
	FText Description;
	const TCHAR* Next = TEXT("");
};

struct FHappeningExit
{
	EHappeningWhen When = EHappeningWhen::Said;
	int32 Role = INDEX_NONE;
	double Distance = 0.0;
	float Seconds = 0.f;
	// The next step. Without one the happening is over, and Ending is what became of it.
	const TCHAR* Next = nullptr;
	const TCHAR* Ending = nullptr;
};

struct FHappeningStep
{
	const TCHAR* Id = TEXT("");
	// Done once, as the step begins.
	TArray<FHappeningEffect> Effects;
	// Whoever has no act here goes on with the last one.
	TArray<FHappeningAct> Acts;
	// One after the other.
	TArray<FHappeningCue> Cues;
	TArray<FHappeningOffer> Offers;
	// The first one that is true.
	TArray<FHappeningExit> Exits;
	// When no exit comes true for so long, the happening comes to nothing.
	float Seconds = 30.f;
	// Goes on without the farmer. Otherwise it comes to nothing when they leave.
	bool bWithoutFarmer = false;
};

// A scene in the village: who plays it, when it can begin, and how it goes. Data only (VillageHappeningBook.cpp).
//
// A happening with a Mark is a small scene around that mark and can come several times in a day. All the others are
// rare: at most one a day, with days between them.
struct CHILLFARMGAME_API FHappening
{
	// Saved: never change the id of one that was in a build, nor the names of its endings.
	const TCHAR* Id = TEXT("");

	float FromHour = 9.5f;
	float ToHour = 19.f;
	// Any, when empty.
	TArray<EVillagerSky> Skies;
	// Not in the first days on the farm.
	int32 LeastDay = 3;
	int32 RestDays = 14;
	// How far from the well the farmer is.
	double LeastToWell = 0.0;
	double MostToWell = 6000.0;
	// How far from the farmer those are who play a role.
	double LeastReach = 0.0;
	double MostReach = 2500.0;
	// For so long the farmer has to be in one spot: who walks on cannot be walked up to.
	float LeastStill = 0.f;
	// So long after the farmer came to the village, or after the last scene.
	float LeastQuiet = 20.f;

	EVillageMark Mark = EVillageMark::None;
	// For those with a mark.
	int32 MostPerDay = 1;
	// Only after so many others around the same mark today.
	int32 AfterOthers = 0;
	// Whether it can happen at all on a day, 0..1.
	float ChancePerDay = 1.f;
	// The same villager does not lead it twice on one day.
	bool bOncePerPerson = false;

	// Begins only when the farmer takes this offer, on the wheel of whoever plays the first role. The label may use names.
	FText Offer;
	FText OfferDescription;
	// What the farmer has to have for that.
	int32 OfferCoins = 0;

	// How many things it can be about.
	int32 Themes = 1;
	// The prop lies there until the night.
	bool bPropStays = false;

	TArray<FHappeningRole> Roles;
	// The first one is where it begins.
	TArray<FHappeningStep> Steps;

	const FHappeningStep* FindStep(const TCHAR* InId) const;
};

// Something said in a happening. What is not set does not matter; what is set has to be true of who says it.
// The text may use {Me} and {First}, {Second} and {Third}, the ones who play the roles.
struct CHILLFARMGAME_API FHappeningLine
{
	// Saved: never change the id of a line that was in a build.
	const TCHAR* Id = TEXT("");
	const TCHAR* Happening = TEXT("");
	const TCHAR* Cue = TEXT("");
	FText Text;
	int32 Theme = INDEX_NONE;
	TOptional<EVillagerTrait> Trait;
	TOptional<EVillagerPast> Past;
};


// A villager, as far as a happening is concerned.
struct FHappeningVillager
{
	FVector2D Place = FVector2D::ZeroVector;
	bool bOutside = false;
	// Not in a talk or a doorway.
	bool bFree = false;
	// Is where the running happening sent them.
	bool bThere = false;
	int32 Hearts = 0;
};

// What is true at the moment.
struct CHILLFARMGAME_API FHappeningView
{
	int32 Day = 1;
	float Hour = 12.f;
	EVillagerSky Sky = static_cast<EVillagerSky>(0);
	// Unset when there is no farmer near the village.
	TOptional<FVector2D> Farmer;
	// In a menu, a wheel, a talk, or with the rod out.
	bool bBusy = false;
	bool bRunning = false;
	// How long the farmer has been in one spot.
	float StillSeconds = 0.f;
	// Since the farmer came to the village, or since the last scene.
	float QuietSeconds = 0.f;
	FVector2D Well = FVector2D::ZeroVector;
	// Where it lies. Unset while the wind has it.
	TOptional<FVector2D> Prop;
	TArray<FHappeningVillager> Villagers;
	// Whether somebody has a short way to the farmer: a river may be between them. Not set is yes.
	TFunction<bool(int32)> CanWalkUp;
};

// Why something cannot happen now.
enum class EHappeningBlock : uint8
{
	None,
	FarmerAway,
	FarmerBusy,
	NoMark,
	HasMark,
	WaitsForFarmer, // begins with an offer that the farmer takes
	TooSoon,     // in the first days on the farm
	NotToday,    // the village had one lately, or this is a quiet day
	Resting,     // this one was there lately
	Enough,      // often enough for a day
	AfterOthers,
	WrongHour,
	WrongSky,
	WrongPlace,
	NotStill,
	JustNow,
	NobodyFits,
};

// Small scenes in the village (D130). Rules over the book, the people, what was saved and what is true now. How a scene
// runs is FHappeningRun's, and UVillageStage acts it out.
namespace VillageHappenings
{
	inline constexpr int32 GapDays = 2;
	// After so many quiet days the next one comes for sure.
	inline constexpr int32 LongestGapDays = 5;
	inline constexpr float ChancePerDay = 0.5f;
	// How often one that comes to nothing is tried on a day.
	inline constexpr int32 TriesPerDay = 2;
	inline constexpr int32 RememberDays = 14;
	// Records are kept for longer, so that lines and themes change.
	inline constexpr int32 RecordDays = 84;

	inline constexpr int32 PurseCoins = 12;
	inline constexpr int32 PurseThanks = 25;
	// For a kindness that takes a moment, and for one that takes a walk. A talk is worth 2.
	inline constexpr int32 SmallThanks = 4;
	inline constexpr int32 BigThanks = 12;

	// All there are.
	CHILLFARMGAME_API TConstArrayView<FHappening> GetBook();
	CHILLFARMGAME_API const FHappening* Find(FName InId);
	// All lines there are (VillageHappeningLines.cpp).
	CHILLFARMGAME_API TConstArrayView<FHappeningLine> GetLines();

	// Whether anything rare may happen on this day.
	CHILLFARMGAME_API bool IsDay(const FVillageHappeningsSave& InSave, int32 InSeed, int32 InDay);

	// Who plays the roles. Empty when somebody is missing. InAnyway looks further and at anybody.
	CHILLFARMGAME_API TArray<int32> ChooseCast(const FHappening& InHappening, const FVillageCast& InFolk, const FVillageHappeningsSave& InSave,
		const FHappeningView& InView, int32 InSeed, bool bInAnyway = false);

	// None when it can happen, and then OutCast plays it. InAnyway only asks for what it cannot do without: a farmer
	// who is not busy, the mark and enough people.
	CHILLFARMGAME_API EHappeningBlock WhyNot(const FHappening& InHappening, const FVillageCast& InFolk, const FVillageHappeningsSave& InSave,
		const FHappeningView& InView, int32 InSeed, bool bInAnyway, TArray<int32>& OutCast);
	CHILLFARMGAME_API const TCHAR* Describe(EHappeningBlock InBlock);

	// One of those that can happen now: a scene around a mark before anything new, and what has not been seen yet
	// before the rest. Null when there is none.
	CHILLFARMGAME_API const FHappening* Choose(const FVillageCast& InFolk, const FVillageHappeningsSave& InSave, const FHappeningView& InView,
		int32 InSeed, TArray<int32>& OutCast);

	// The theme that was not there for the longest time.
	CHILLFARMGAME_API int32 PickTheme(const FHappening& InHappening, const FVillageHappeningsSave& InSave, int32 InSeed);

	// A line for a cue. Not one of InSaid, the newest last, unless nothing else fits; then the one said longest ago.
	CHILLFARMGAME_API const FHappeningLine* PickLine(TConstArrayView<FHappeningLine> InLines, FName InHappening, FName InCue, int32 InTheme,
		const FVillagerPerson& InPerson, TConstArrayView<FName> InSaid, int32 InSeed);
	// Every line said in the kept records, the newest last.
	CHILLFARMGAME_API TArray<FName> GetSaid(const FVillageHappeningsSave& InSave);
	CHILLFARMGAME_API FText Format(const FText& InText, const FVillageCast& InFolk, TConstArrayView<int32> InCast, int32 InSpeaker);

	// What a villager remembers from the days before today, the newest first.
	CHILLFARMGAME_API TArray<FHappeningMemory> GetMemories(const FVillageHappeningsSave& InSave, int32 InVillager, int32 InDay);
}
