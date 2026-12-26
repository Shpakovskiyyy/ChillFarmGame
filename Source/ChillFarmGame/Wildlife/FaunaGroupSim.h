#pragma once

#include "CoreMinimal.h"

#include "FaunaPlaces.h"


// How one group of wild animals behaves: who grazes, who looks up, where they go and how they get away. Knows
// the ground through FFaunaGround and nothing of meshes or the world, and takes its chances from its own
// stream, so a spec can run it.

enum class EFaunaState : uint8
{
	Idle,
	Feed,
	Look,
	Walk,
	Rest,
	// Head up, facing the farmer.
	Alert,
	Flee,
	Fly,
	// A frog on its way into the water.
	Dive,
	// Gone under.
	Under,
};

enum class EFarmerPace : uint8
{
	Still,
	Walking,
	Running,
};

struct FFaunaThreat
{
	// World XY in centimetres.
	FVector2D Position = FVector2D::ZeroVector;
	EFarmerPace Pace = EFarmerPace::Walking;
};

struct FFaunaMember
{
	// World XY in centimetres, and how high above the ground.
	FVector2D Position = FVector2D::ZeroVector;
	float Altitude = 0.f;
	// Degrees.
	float Yaw = 0.f;
	EFaunaState State = EFaunaState::Idle;
	// Seconds left of what it is doing.
	float Timer = 0.f;
	// Seconds until it reacts to a scare, and until it follows the group's move. Below 0: nothing pending.
	float Startle = -1.f;
	float Stir = -1.f;
	float AlertCooldown = 0.f;
	// Its own size, and how quickly it goes about things.
	float Size = 1.f;
	float Tempo = 1.f;
	bool bYoung = false;
	// Centimetres moved, for the gait.
	float Stride = 0.f;
	// It found no way out and stands frozen for a moment.
	bool bCornered = false;

	// The way ahead, the next point first at PathNext.
	TArray<FVector2D> Path;
	int32 PathNext = 0;
	// Where a flyer comes down. Unset: it flies on.
	TOptional<FVector2D> Landing;

	bool IsOnTheWay() const { return PathNext < Path.Num(); }
	bool IsGettingAway() const { return State == EFaunaState::Flee || State == EFaunaState::Fly || State == EFaunaState::Dive; }
};

class CHILLFARMGAME_API FFaunaGroupSim
{
public:
	// Puts the group down around a tile.
	void Start(const FFaunaGround& InGround, int32 InSpecies, int32 InCount, const FIntPoint& InSpot, uint32 InSeed, EFaunaActivity InActivity);

	void Advance(const FFaunaGround& InGround, float InSeconds, const TOptional<FFaunaThreat>& InThreat);

	// The group moves on; its members set out one after another.
	void MoveTo(const FFaunaGround& InGround, const FIntPoint& InSpot);
	void SetActivity(EFaunaActivity InActivity) { Activity = InActivity; }
	// Sits out a storm around a tile, each in cover of its own where there is enough, until EndCover or a fright.
	void TakeCover(const FFaunaGround& InGround, const FIntPoint& InSpot);
	void EndCover() { bSheltering = false; }
	// As if the farmer ran up from there.
	void Scare(const FVector2D& InFrom);
	// Their hours are over: they make off, to be taken away once nobody sees them.
	void Leave(const FFaunaGround& InGround, const FVector2D& InAwayFrom);

public:
	int32 GetSpecies() const { return Species; }
	const FFaunaSpecies& GetKind() const;
	TConstArrayView<FFaunaMember> GetMembers() const { return Members; }
	FVector2D GetCentre() const;
	const FIntPoint& GetSpot() const { return Spot; }
	bool IsLeaving() const { return bLeaving; }
	bool IsSheltering() const { return bSheltering; }
	// How many times something frightened the group.
	int32 GetScares() const { return Scares; }
	// Whether any of them is running, flying or diving, or about to.
	bool IsAlarmed() const;

	// How near a farmer may come before the species flees. Someone standing still gets closer than someone
	// walking, someone running is feared from further off.
	static float GetScareDistance(const FFaunaSpecies& InSpecies, EFarmerPace InPace);

	// The alarm passes through the group at this speed, so the far ones start later.
	static inline constexpr float AlarmSpeed = 2500.f;
	static inline constexpr float StillShare = 0.6f;
	// A young one's size next to a grown one's.
	static inline constexpr float YoungSize = 0.62f;

private:
	// They set out for Spot one after another.
	void StirAll();
	void Notice(const FFaunaGround& InGround, const FFaunaThreat& InThreat);
	void Alarm(const FVector2D& InFrom, int32 InSpotter);
	void AdvanceMember(const FFaunaGround& InGround, FFaunaMember& InOutMember, float InSeconds, const TOptional<FFaunaThreat>& InThreat);
	void BeginEscape(const FFaunaGround& InGround, FFaunaMember& InOutMember);
	bool BeginRun(const FFaunaGround& InGround, FFaunaMember& InOutMember);
	void BeginDive(const FFaunaGround& InGround, FFaunaMember& InOutMember);
	void BeginFlight(const FFaunaGround& InGround, FFaunaMember& InOutMember);
	void Fly(FFaunaMember& InOutMember, float InSeconds);
	// Makes off at a walk, further from where it was sent away.
	void WalkOff(const FFaunaGround& InGround, FFaunaMember& InOutMember);
	// Follows the path. Returns whether it got to the end.
	bool Walk(const FFaunaGround& InGround, FFaunaMember& InOutMember, float InSpeed, float InSeconds) const;
	void Choose(const FFaunaGround& InGround, FFaunaMember& InOutMember);
	// Sets off to a tile near InNear. False when there is nowhere to go.
	bool WalkNear(const FFaunaGround& InGround, FFaunaMember& InOutMember, const FIntPoint& InNear, int32 InSpread);
	// Sets off to cover near Spot that no other member has. False when it is in the best place already.
	bool WalkToCover(const FFaunaGround& InGround, FFaunaMember& InOutMember);
	void SetPath(const FFaunaGround& InGround, FFaunaMember& InOutMember, TConstArrayView<FIntPoint> InTiles);
	FVector2D PointOn(const FFaunaGround& InGround, const FIntPoint& InTile);
	FIntPoint TileOf(const FFaunaGround& InGround, const FVector2D& InPosition) const;
	bool IsGoodStop(const FFaunaGround& InGround, const FIntPoint& InTile) const;
	// Whether a member on its way to cover keeps off a tile because of the farmer.
	bool IsByFarmer(const FFaunaGround& InGround, const FFaunaMember& InMember, const FIntPoint& InTile) const;

private:
	int32 Species = INDEX_NONE;
	TArray<FFaunaMember> Members;
	FRandomStream Random;
	// A way out has been searched for in this step.
	bool bSearched = false;
	FIntPoint Spot = FIntPoint::NoneValue;
	EFaunaActivity Activity = EFaunaActivity::Busy;
	bool bSheltering = false;
	bool bLeaving = false;
	int32 Scares = 0;
	// Where the last fright came from.
	FVector2D Fear = FVector2D::ZeroVector;
	// Where the farmer is now, when there is one about.
	TOptional<FVector2D> Farmer;
	// Where the group is making for, so it stays one: a tile to run to, or a spot to come down at.
	TOptional<FIntPoint> Refuge;
	TOptional<FIntPoint> Perch;
};
