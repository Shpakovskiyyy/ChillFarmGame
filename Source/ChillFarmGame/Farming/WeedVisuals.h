#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "WeedVisuals.generated.h"

class UFarmlandRevertSubsystem;
class UHierarchicalInstancedStaticMeshComponent;


// Shows the weeds on neglected fields: a few low plants on farmland, a tangle of taller ones once the field is dirt.
// One per world, spawned by UFarmlandRevertSubsystem. No collision: the ground under them is what is clicked and
// walked on.
UCLASS(NotPlaceable, Transient)
class AWeedVisuals : public AActor
{
	GENERATED_BODY()

public:
	AWeedVisuals();

	void Bind(UFarmlandRevertSubsystem& InWeeds);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void CreateModels();
	void Redraw();

private:
	// One per model, in the order of WeedVisualsPrivate::Kinds: in flower, then leafy. nullptr for a missing model.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Models;

	TWeakObjectPtr<UFarmlandRevertSubsystem> Weeds;
};
