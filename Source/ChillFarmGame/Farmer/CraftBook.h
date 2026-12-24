#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"

#include "FarmTool.h"

#include "CraftBook.generated.h"

class UItemType;
struct FTileResource;


// So many of one item.
USTRUCT(BlueprintType)
struct FCraftNeed
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe")
	TObjectPtr<UItemType> Item = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe", meta = (ClampMin = "1"))
	int32 Count = 1;
};


// What the workbench makes out of what. Needs for the same item add up.
USTRUCT(BlueprintType)
struct FCraftRecipe
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe")
	TObjectPtr<UItemType> Output = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe", meta = (ClampMin = "1"))
	int32 OutputCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recipe")
	TArray<FCraftNeed> Needs;
};


// What a resource gives and how hard it is to break.
USTRUCT(BlueprintType)
struct FGatherRule
{
	GENERATED_BODY()

	// UResourceTypeData::GetResourceId.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gathering")
	FName Resource;

	// The axe or the pickaxe.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gathering")
	EFarmTool Tool = EFarmTool::Axe;

	// Hits it takes with the first tool (ChopHits).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gathering", meta = (ClampMin = "1"))
	int32 Toughness = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gathering")
	FCraftNeed Gives;
};


// Every item that is not from a crop, every recipe of the workbench and what trees and rocks give.
//
// The class default object is a working book with the first recipes of Docs/CraftingPlan.md, so the game can be
// played before there is an asset, like UCropType's placeholder crop. Its items are subobjects of it, and saves
// point at them by path like at any asset. An asset set in the project settings replaces it (UCraftSettings).
UCLASS(BlueprintType)
class CHILLFARMGAME_API UCraftBook : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UCraftBook();

	virtual void PostInitProperties() override;

	// The book the game uses. Never null.
	static const UCraftBook& Get();

	// nullptr when there is none.
	const UItemType* FindItem(FName InId) const;
	const FGatherRule* FindGatherRule(FName InResource) const;

	// A grown tree: something the axe fells, and not one that is still growing back. nullptr is none.
	bool IsTree(const FTileResource* InResource) const;

#if WITH_EDITOR
	// Missing items and two items with the same id.
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

public:
	inline static const FName WoodId = TEXT("Wood");
	inline static const FName StoneId = TEXT("Stone");
	inline static const FName HoneyId = TEXT("Honey");
	inline static const FName CompostId = TEXT("Compost");
	inline static const FName RottenCropId = TEXT("RottenCrop");
	inline static const FName BerriesId = TEXT("Berries");
	inline static const FName HerbsId = TEXT("Herbs");
	inline static const FName MushroomId = TEXT("Mushroom");
	inline static const FName SapId = TEXT("Sap");
	inline static const FName CrabId = TEXT("Crab");
	inline static const FName AppleId = TEXT("Apple");
	inline static const FName FlourId = TEXT("Flour");
	inline static const FName BreadId = TEXT("Bread");
	inline static const FName ClayId = TEXT("Clay");
	inline static const FName MilkId = TEXT("Milk");
	inline static const FName ButterId = TEXT("Butter");
	inline static const FName WoolId = TEXT("Wool");
	inline static const FName ClothId = TEXT("Cloth");

	// The raw goods after 4 hours in the smoke (1) or 12 (2).
	static FName GetSmokedId(FName InRaw, int32 InLevel);
	static FName GetDriedId(FName InRaw);
	// Aged this many weeks in a cask: 0 is fresh from the press.
	static FName GetCiderId(int32 InWeeks);
	// 1 to 3 (CheeseAging::Grade).
	static FName GetCheeseId(int32 InGrade);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crafting")
	TArray<TObjectPtr<UItemType>> Items;

	// In the order the workbench shows them.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crafting")
	TArray<FCraftRecipe> Recipes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crafting")
	TArray<FGatherRule> GatherRules;

private:
	void FillDefaults();
};


// Which craft book the game uses (Project Settings > Game > Crafting).
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Crafting"))
class CHILLFARMGAME_API UCraftSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

public:
	// Empty: the book in code.
	UPROPERTY(Config, EditAnywhere, Category = "Crafting")
	TSoftObjectPtr<UCraftBook> Book;
};
