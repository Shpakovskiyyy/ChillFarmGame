#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "CraftBook.h"
#include "FarmInventory.h"
#include "FarmTool.h"
#include "ShopHours.h"
#include "TileInfo.h"

#include "FarmStation.generated.h"

struct FStreamableHandle;

class UAnimalSubsystem;
class UBridgeSubsystem;
class UMarketSubsystem;
class UMineSubsystem;
class UCropType;
class UDayCycleSubsystem;
class UFarmerComponent;
class UItemType;
class UShippingSubsystem;
class UVillageLifeSubsystem;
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
	// Repairs the hoe and upgrades the tools for money, and crafts things out of carried goods.
	Workbench,
	// Keeps savings and lends money.
	Bank,
	// Hens, their feed and eggs. Until it is built, a sign where it can be (HenhouseStation).
	Henhouse,
	// The village's orders, donations and festival tickets (VillageStation).
	Noticeboard,
	// Someone who lives in the village: talk and gifts. Not seen itself, it only takes the clicks (AVillage).
	Villager,
	// Cows, sheep, their milk and wool. A sign until it is built, like the henhouse (BarnStation).
	Barn,
	// The sign at an old bridge (BridgeStation).
	Bridge,
	// The mine's (MineStation).
	MineEntrance,
	MineLadder,
	MineRock,
	MineClay,
	// The village's market (MarketStation).
	Market,
};


// What one choice at a station does.
enum class EStationVerb : uint8
{
	ShipAll,
	Ship,
	Buy,
	Sleep,
	// Sleeps for an hour and a half of the same day.
	Nap,
	Repair,
	Upgrade,
	UpgradeBackpack,
	Craft,
	Deposit,
	Withdraw,
	Borrow,
	Repay,
	// The henhouse's.
	BuildHenhouse,
	TakeEggs,
	BuyFeed,
	BuyHen,
	BuyIncubator,
	PlaceEgg,
	UpgradeHenhouse,
	// The barn's. It sells feed too.
	BuildBarn,
	TakeMilk,
	ShearSheep,
	BuyCow,
	BuySheep,
	// The village's.
	Talk,
	Give,
	// Brings or answers what a story asks for. Slot is which answer.
	Story,
	// Takes an offer of the happening that is running (UVillageLifeSubsystem). Slot is which one.
	Happening,
	FillOrder,
	Donate,
	BuyTicket,
	// Hands over what the farmer carries of this season's collection.
	Collect,
	// The bridge's.
	RepairBridge,
	// The mine's.
	EnterMine,
	LeaveMine,
	StrikeRock,
	DigMineClay,
	// The market's.
	LookAtMarket,
	RentStall,
	BidAtAuction,
};


// One choice at a station, ready to be shown on the wheel and done.
struct FStationOption
{
	EStationVerb Verb = EStationVerb::Sleep;
	const UCropType* Crop = nullptr;
	// What Ship ships: the crop above, or goods.
	FItemKey Item;
	// What Craft makes.
	FCraftRecipe Recipe;
	int32 Count = 0;
	// What Upgrade makes better.
	EFarmTool Tool = EFarmTool::Hand;
	// Which order FillOrder fills, or which season's collection Collect gives to.
	int32 Slot = 0;
	// Total money it costs (Buy, Repair, Upgrade), brings (Ship, ShipAll) or moves (the bank's).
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

	// When the shop is open. Unset: always.
	TOptional<FShopHours> Hours;

	// For the henhouse and the barn.
	UAnimalSubsystem* Animals = nullptr;

	// For the village's noticeboard and people, and who of them.
	UVillageLifeSubsystem* Village = nullptr;
	int32 Villager = INDEX_NONE;

	// For a bridge's sign, and which bridge.
	UBridgeSubsystem* Bridges = nullptr;
	int32 Bridge = INDEX_NONE;

	// For the mine, and which of its rocks.
	UMineSubsystem* Mine = nullptr;
	int32 Rock = INDEX_NONE;

	UMarketSubsystem* Market = nullptr;

	// Where the station stands.
	FVector Place = FVector::ZeroVector;

	// How good a friend the seller is. 0 at the farm's own stall.
	int32 SellerHearts = 0;
};


// The stations' rules, apart from the actor so they are tested without a world.
namespace FarmStations
{
	CHILLFARMGAME_API FText GetName(EFarmStationKind InKind);

	// The tiles a kind takes on the farm, as wide and as deep as its model at full size.
	CHILLFARMGAME_API FIntPoint GetLotSize(EFarmStationKind InKind);

	// The wheel's choices. The first one is what a tap does.
	CHILLFARMGAME_API TArray<FStationOption> GetOptions(EFarmStationKind InKind, TConstArrayView<const UCropType*> InStallSeeds, const FStationContext& InContext);

	// The info panel above the wheel.
	CHILLFARMGAME_API FTileDescription Describe(EFarmStationKind InKind, const FStationContext& InContext);

	// Does the choice. False when it cannot be done any more (not enough money or items).
	CHILLFARMGAME_API bool Do(const FStationOption& InOption, const FStationContext& InContext);
}


// A station standing on a tile: the shipping bin, the seed stall, the bed, the workbench or the bank.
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

	// Makes it a village's seed stall, which keeps these hours and is walked around. Before it finishes spawning.
	// Friends get their seeds cheaper, in the village whose people can be befriended.
	void SetVillageStall(const FShopHours& InHours, bool bInFriendly = false);

	// Makes it the clickable shape around a villager. Before it finishes spawning.
	void SetVillager(int32 InVillager);

	// Makes it the sign of a bridge. Before it finishes spawning.
	void SetBridge(int32 InBridge);

	// Makes it a rock of the mine. Before it finishes spawning.
	void SetMineRock(int32 InRock);

	bool IsOpen() const;

	// How many tiles InTile is away from the station, whose own tile is InStationTile. A big one is as near as its nearest side.
	int32 GetTileDistance(const FIntPoint& InStationTile, const FIntPoint& InTile) const;

	// What the seed stall sells over the year; the season decides what is there today. Empty: the placeholder crop.
	TArray<const UCropType*> GetStallSeeds() const;

	FStationContext MakeContext(UFarmerComponent* InFarmer) const;

protected:
	void BuildLook();

	// For the henhouse and the barn.
	bool IsAnimalHouseBuilt() const;
	int32 GetHenhouseTier() const;
	void UpdateAnimalHouse();
	// Out of the way of a house that has just been built over them.
	void MoveFarmerOffLot() const;

	// The henhouse or the barn is drawn as the house, not as the sign.
	bool bShowsAnimalHouse = false;
	int32 ShownHenhouseTier = 0;

	// The seed stall loads the art of the crops it sells in the background, so the first crop the
	// player plants doesn't wait for its meshes.
	TSharedPtr<FStreamableHandle> SeedArtHandle;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Station")
	EFarmStationKind Kind = EFarmStationKind::ShippingBin;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Station", meta = (EditCondition = "Kind == EFarmStationKind::SeedStall"))
	TArray<TObjectPtr<UCropType>> StallSeeds;

	// Off for the farm's own stall, which never closes. A village shop keeps hours.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Station", meta = (EditCondition = "Kind == EFarmStationKind::SeedStall"))
	bool bKeepsHours = false;

	// Never closed on weekday 6: that is the sale day (ShopSale).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Station", meta = (EditCondition = "Kind == EFarmStationKind::SeedStall && bKeepsHours"))
	FShopHours Hours;

	bool bFriendlySeller = false;
	int32 Villager = INDEX_NONE;
	int32 Bridge = INDEX_NONE;
	int32 MineRock = INDEX_NONE;

	// Stands on the top of the tile; the shapes are placed relative to it.
	UPROPERTY(VisibleAnywhere, Category = "Station")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Station")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Station")
	TObjectPtr<UStaticMeshComponent> Top;
};
