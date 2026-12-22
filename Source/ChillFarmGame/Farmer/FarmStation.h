#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "FarmInventory.h"
#include "FarmTool.h"
#include "TileInfo.h"

#include "FarmStation.generated.h"

struct FStreamableHandle;

class UAnimalSubsystem;
class UCropType;
class UDayCycleSubsystem;
class UFarmerComponent;
class UItemType;
class UShippingSubsystem;
class UWeatherSubsystem;
class UStaticMeshComponent;


// The fixed places of the farm the player uses rather than farms on.
UENUM(BlueprintType)
enum class EFarmStationKind : uint8
{
	// Produce put in is sold overnight.
	ShippingBin,
	// Sells seeds for money.
	SeedStall,
	// Ends the day.
	Bed,
	// Repairs the hoe and upgrades the tools for money.
	Workbench,
	// Hens, their feed and eggs. Until it is built, a sign where it can be (HenhouseStation).
	Henhouse,
};


// What one choice at a station does.
enum class EStationVerb : uint8
{
	ShipAll,
	Ship,
	Buy,
	Sleep,
	Repair,
	Upgrade,
	// The henhouse's.
	BuildHenhouse,
	TakeEggs,
	BuyFeed,
	BuyHen,
	BuyIncubator,
	PlaceEgg,
};


// One choice at a station, ready to be shown on the wheel and done.
struct FStationOption
{
	EStationVerb Verb = EStationVerb::Sleep;
	const UCropType* Crop = nullptr;
	// Goods to ship, instead of the crop.
	const UItemType* Item = nullptr;
	// What Ship takes: produce, or another kind that can be shipped.
	EItemKind Kind = EItemKind::Produce;
	int32 Count = 0;
	// What Upgrade makes better.
	EFarmTool Tool = EFarmTool::Hand;
	// Total money it costs (Buy, Repair, Upgrade) or brings (Ship, ShipAll).
	int32 Money = 0;

	FText Label;
	FText Detail;
	FText Description;
	bool bEnabled = true;
};


// What a station works with.
struct FStationContext
{
	UFarmerComponent* Farmer = nullptr;
	UShippingSubsystem* Shipping = nullptr;
	UDayCycleSubsystem* DayCycle = nullptr;

	// For the bed's forecast; none in a world without weather.
	const UWeatherSubsystem* Weather = nullptr;

	// For the henhouse.
	UAnimalSubsystem* Animals = nullptr;
};


// The stations' rules, apart from the actor so they are tested without a world.
namespace FarmStations
{
	CHILLFARMGAME_API FText GetName(EFarmStationKind InKind);

	// The wheel's choices. The first one is what a tap does.
	CHILLFARMGAME_API TArray<FStationOption> GetOptions(EFarmStationKind InKind, TConstArrayView<const UCropType*> InStallSeeds, const FStationContext& InContext);

	// The info panel above the wheel.
	CHILLFARMGAME_API FTileDescription Describe(EFarmStationKind InKind, const FStationContext& InContext);

	// Does the choice. False when it cannot be done any more (not enough money or items).
	CHILLFARMGAME_API bool Do(const FStationOption& InOption, const FStationContext& InContext);
}


// A station standing on a tile: the shipping bin, the seed stall, the bed or the workbench.
//
// Placed by the game mode around the farm (see AChillFarmGameGameMode::SpawnStations) or by hand in a
// level. The player taps the use button on it for its first choice or holds it for the wheel, like on
// a tile. The look is built from engine shapes until there is art.
UCLASS()
class CHILLFARMGAME_API AFarmStation : public AActor
{
	GENERATED_BODY()

public:
	AFarmStation();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	EFarmStationKind GetKind() const { return Kind; }
	void SetKind(EFarmStationKind InKind);

	// What the seed stall sells. Empty: the placeholder crop.
	TArray<const UCropType*> GetStallSeeds() const;

	FStationContext MakeContext(UFarmerComponent* InFarmer) const;

protected:
	void BuildLook();

	bool IsHenhouseBuilt() const;
	void UpdateHenhouse();

	// The henhouse is drawn as the house, not as the sign.
	bool bShowsHenhouse = false;

	// The seed stall loads the art of the crops it sells in the background, so the first crop the
	// player plants doesn't wait for its meshes.
	TSharedPtr<FStreamableHandle> SeedArtHandle;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Station")
	EFarmStationKind Kind = EFarmStationKind::ShippingBin;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Station", meta = (EditCondition = "Kind == EFarmStationKind::SeedStall"))
	TArray<TObjectPtr<UCropType>> StallSeeds;

	// Stands on the top of the tile; the shapes are placed relative to it.
	UPROPERTY(VisibleAnywhere, Category = "Station")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Station")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Station")
	TObjectPtr<UStaticMeshComponent> Top;
};
