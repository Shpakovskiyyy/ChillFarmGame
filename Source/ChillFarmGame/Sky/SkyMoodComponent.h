#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SkyMood.h"
#include "SkyMoodComponent.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;


// Shows the sky's mood (SkyMood) around the farmer: fireflies, falling leaves and butterflies in the air, smoke over the
// houses where somebody is home, and the morning fog. ASkyController calls Show each frame in play.
//
// Engine shapes until there is art. The fireflies have their own glowing material (M_MoodGlow, made by
// -run=MoodSetup), because the toon material darkens everything else at night.
// The ground's haze is the toon post process's, not the height fog's, so the fog moves HazeStart, HazeEnd and HazeMax
// on a copy of that material made for this play only.
//
// Nothing is saved and nothing can be clicked. CFG.Mood.Report says what is shown.
UCLASS()
class CHILLFARMGAME_API USkyMoodComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;

	void Show(const FSkyMood& InMood, float InDeltaSeconds);

	void Report() const;

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mood")
	TSoftObjectPtr<UMaterialInterface> GlowMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/ChillFarmGame/Rendering/M_MoodGlow.M_MoodGlow")));

private:
	enum class EMote : uint8 { Firefly, Leaf, Butterfly, Count };

	struct FMote
	{
		FVector Place = FVector::ZeroVector;
		float Age = 0.f;
		float Life = 0.f;
		float Phase = 0.f;
	};

	struct FChimney
	{
		FVector Top = FVector::ZeroVector;
		float Amount = 0.f;
	};

	UInstancedStaticMeshComponent* MakePart(const TCHAR* InMesh, UMaterialInterface* InMaterial);
	UMaterialInterface* MakeColor(const FLinearColor& InColor);
	void FindHaze();
	void ShowFog(float InFog);
	void ShowMotes(EMote InKind, int32 InWanted, const FVector& InFarmer, float InDeltaSeconds);
	void ShowSmoke();
	void FindChimneys(const FVector& InFarmer);
	FVector2D GetWind() const;

	// Whether something may fly that far around the place without meeting a building, a tree or a rock.
	bool IsFreeAround(const FVector& InPlace, double InWander) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Parts;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Smoke;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Hazes;

	// The haze as the level has it.
	float HazeStart = 0.f;
	float HazeEnd = 0.f;
	float HazeMax = 0.f;
	float ShownFog = 0.f;

	TArray<FMote> Motes[static_cast<int32>(EMote::Count)];
	TArray<FChimney> Chimneys;
	float ChimneySeconds = 0.f;
	float Seconds = 0.f;
};
