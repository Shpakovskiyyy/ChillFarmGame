#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PathWearVisuals.generated.h"

class UInstancedStaticMeshComponent;
class UPathWearSubsystem;


// Shows the trodden tiles as thin brown patches on the grass until the ground material can do it. One per world,
// spawned by UPathWearSubsystem. No collision: the ground under them is what is clicked and walked on.
UCLASS(NotPlaceable, Transient)
class APathWearVisuals : public AActor
{
	GENERATED_BODY()

public:
	APathWearVisuals();

	void Bind(UPathWearSubsystem& InPathWear);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Redraw();

private:
	UPROPERTY(VisibleAnywhere, Category = "Paths")
	TObjectPtr<UInstancedStaticMeshComponent> Patches;

	TWeakObjectPtr<UPathWearSubsystem> PathWear;
};
