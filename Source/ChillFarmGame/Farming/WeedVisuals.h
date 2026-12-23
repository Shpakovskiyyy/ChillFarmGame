#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "WeedVisuals.generated.h"

class UFarmlandRevertSubsystem;
class UInstancedStaticMeshComponent;


// Shows the weeds on neglected fields with tinted engine shapes until there is art: a few low rosettes on farmland,
// a taller tangle once the field is dirt. One per world, spawned by UFarmlandRevertSubsystem. No collision: the
// ground under them is what is clicked and walked on.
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
	void Redraw();

private:
	UPROPERTY(VisibleAnywhere, Category = "Weeds")
	TObjectPtr<UInstancedStaticMeshComponent> Leaves;

	TWeakObjectPtr<UFarmlandRevertSubsystem> Weeds;
};
