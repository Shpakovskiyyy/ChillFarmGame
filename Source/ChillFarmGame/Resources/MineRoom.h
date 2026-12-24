#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "MineRoom.generated.h"

class AFarmStation;
class UStaticMeshComponent;


// The room of the mine while someone is in it: floor, walls and lamps from engine shapes until there is art, and a
// station for the ladder, the clay and every rock. UMineSubsystem spawns and destroys it.
UCLASS()
class CHILLFARMGAME_API AMineRoom : public AActor
{
	GENERATED_BODY()

public:
	AMineRoom();

	// The actor stands on the floor at the ladder.
	void Build(double InTileSize);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void AddSlab(const FVector& InCentre, const FVector& InSize, const FLinearColor& InColor);
	// A wall nobody sees: it only stops the farmer.
	void AddBlocker(const FVector& InCentre, const FVector& InSize);
	void AddLamp(const FVector& InLocation);
	void Update();

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<AFarmStation>> Rocks;

	// The ladder and the clay.
	UPROPERTY(Transient)
	TArray<TObjectPtr<AFarmStation>> Others;
};
