#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "FarmAnimal.generated.h"

class UStaticMeshComponent;


// A hen, a cow, a sheep or the farm dog walking about. It only shows what the world's FAnimalYard says; where it stands is
// not saved.
//
// Hens go from tile to tile near their henhouse, cows and sheep near the barn. They are inside in the evening, in rain
// and in winter. The dog follows the farmer near the farm, and everywhere once it is fond of them. Nothing collides
// with any of them but the cursor, so they never block the farmer and a tap can pet them. The look is built from engine shapes
// until there is art.
UCLASS()
class CHILLFARMGAME_API AFarmAnimal : public AActor
{
	GENERATED_BODY()

public:
	// The others have ids from 1 (FYardAnimal::Id).
	static inline constexpr int32 DogId = 0;

	AFarmAnimal();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Which animal it is. Called before BeginPlay.
	void SetAnimal(int32 InId) { Id = InId; }
	bool IsDog() const { return Id == DogId; }

	// Pets it and returns what to tell the player.
	FText Pet();

private:
	void BuildLook();
	void TickGrazer(float InDeltaSeconds);
	void TickDog(float InDeltaSeconds);

	bool IsIndoors() const;
	bool IsFreeTile(const FIntPoint& InTile) const;
	// Moves over the ground and looks where it goes. Returns whether it has arrived.
	bool WalkTo(const FVector2D& InTarget, float InSpeed, float InDeltaSeconds);
	void PlaceAt(const FVector2D& InLocation);
	void SetShown(bool bInShown);

private:
	UPROPERTY(VisibleAnywhere, Category = "Animal")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Animal")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Animal")
	TObjectPtr<UStaticMeshComponent> Head;

	int32 Id = DogId;

	// The tile a hen, cow or sheep stands on or walks to. NoneValue while it is inside.
	FIntPoint Tile = FIntPoint::NoneValue;
	float RestSeconds = 0.f;
	bool bShown = true;
	bool bFollowing = false;
};
