#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SnowRules.h"
#include "SnowTrailComponent.generated.h"

class ACharacter;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTextureRenderTarget2D;
struct FStreamableHandle;


// Stamps the first farmer's footprints into a moving window of snow. The sky updates it after movement
// and publishes its world position to MPC_World. Both masks and material overrides are transient.
UCLASS()
class CHILLFARMGAME_API USnowTrailComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USnowTrailComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// xy is the centre in cm, z the inverse window size, w whether there are marks to sample.
	FLinearColor UpdateTrail(float InDeltaSeconds, float InCover, bool bInSnowing);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snow")
	TSoftObjectPtr<UMaterialInterface> UpdateMaterial;

private:
	static inline constexpr int32 TrailMaskCount = 2;

	bool InitializeMasks();
	void BindTerrain(bool bInRestore) const;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Terrain;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Masks[TrailMaskCount];

	// One material per destination keeps its source texture fixed.
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Updates[TrailMaskCount];

	TSharedPtr<FStreamableHandle> UpdateMaterialHandle;
	TWeakObjectPtr<const ACharacter> PreviousFarmer;
	FVector2D PreviousPosition = FVector2D::ZeroVector;
	FIntPoint CenterTexel = FIntPoint::ZeroValue;
	SnowRules::FStride Stride;
	int32 CurrentMask = 0;
	float RemainingSnowSeconds = 0.f;
	bool bWasGrounded = false;
};
