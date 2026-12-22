#include "CraftBook.h"

#include "PlaceableType.h"
#include "ResourceType.h"

#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "CraftBook"


UCraftBook::UCraftBook()
{
	// Only the class default object: an asset starts empty and is filled by hand.
	if (HasAnyFlags(RF_ClassDefaultObject)) FillDefaults();
}

void UCraftBook::PostInitProperties()
{
	Super::PostInitProperties();
	if (HasAnyFlags(RF_ClassDefaultObject)) return;

	// A new object copies the default one, whose items belong to it alone. Loading an asset fills these afterwards.
	Items.Reset();
	Recipes.Reset();
	GatherRules.Reset();
}

void UCraftBook::FillDefaults()
{
	auto Goods = [this](FName InId, const FText& InName, int32 InPrice, float InWeight, bool bInShipWithAll)
	{
		auto* Item = CreateDefaultSubobject<UItemType>(InId);
		Item->DisplayName = InName;
		Item->SellPrice = InPrice;
		Item->Weight = InWeight;
		Item->bShipWithAll = bInShipWithAll;
		Items.Add(Item);
		return Item;
	};
	auto Thing = [this](FName InId, const FText& InName, EPlaceableKind InKind, float InWeight, int32 InTier = 1)
	{
		auto* Item = CreateDefaultSubobject<UPlaceableType>(InId);
		Item->DisplayName = InName;
		Item->Kind = InKind;
		Item->Weight = InWeight;
		Item->Tier = InTier;
		Items.Add(Item);
		return Item;
	};
	auto Need = [](UItemType* InItem, int32 InCount)
	{
		FCraftNeed Result;
		Result.Item = InItem;
		Result.Count = InCount;
		return Result;
	};
	auto Recipe = [this](UItemType* InOutput, const TArray<FCraftNeed>& InNeeds)
	{
		auto& Added = Recipes.AddDefaulted_GetRef();
		Added.Output = InOutput;
		Added.Needs = InNeeds;
	};
	auto Gather = [this, &Need](FName InResource, EFarmTool InTool, UItemType* InItem, int32 InCount)
	{
		auto& Added = GatherRules.AddDefaulted_GetRef();
		Added.Resource = InResource;
		Added.Tool = InTool;
		Added.Gives = Need(InItem, InCount);
	};

	auto* Wood = Goods(WoodId, LOCTEXT("Wood", "Wood"), 2, 0.5f, false);
	auto* Stone = Goods(StoneId, LOCTEXT("Stone", "Stone"), 2, 0.5f, false);
	Goods(HoneyId, LOCTEXT("Honey", "Honey"), 15, 0.5f, true);
	auto* CompostGoods = Goods(CompostId, LOCTEXT("Compost", "Compost"), 0, 0.5f, false);
	Goods(RottenCropId, LOCTEXT("RottenCrop", "Rotten crop"), 0, 0.5f, false);
	Goods(BerriesId, LOCTEXT("Berries", "Berries"), 2, 0.1f, true);
	Goods(HerbsId, LOCTEXT("Herbs", "Wild herbs"), 8, 0.2f, true);
	Goods(MushroomId, LOCTEXT("Mushroom", "Mushroom"), 12, 0.2f, true);
	Goods(SapId, LOCTEXT("Sap", "Sap"), 4, 0.5f, true);
	Goods(CrabId, LOCTEXT("Crab", "Crab"), 14, 0.5f, true);
	auto* Apple = Goods(TEXT("Apple"), LOCTEXT("Apple", "Apple"), 25, 0.5f, true);
	auto* Pear = Goods(TEXT("Pear"), LOCTEXT("Pear", "Pear"), 25, 0.5f, true);

	auto* Fence = Thing(TEXT("Fence"), LOCTEXT("Fence", "Fence"), EPlaceableKind::Fence, 0.5f);
	auto* Gate = Thing(TEXT("Gate"), LOCTEXT("Gate", "Gate"), EPlaceableKind::Gate, 1.f);
	auto* Campfire = Thing(TEXT("Campfire"), LOCTEXT("Campfire", "Campfire"), EPlaceableKind::Campfire, 2.f);
	auto* Scarecrow = Thing(TEXT("Scarecrow"), LOCTEXT("Scarecrow", "Scarecrow"), EPlaceableKind::Scarecrow, 2.f);
	auto* Jar = Thing(TEXT("PreserveJar"), LOCTEXT("PreserveJar", "Preserve jar"), EPlaceableKind::PreserveJar, 2.f);
	auto* Barrel = Thing(TEXT("RainBarrel"), LOCTEXT("RainBarrel", "Rain barrel"), EPlaceableKind::RainBarrel, 5.f);
	auto* Hive = Thing(TEXT("Beehive"), LOCTEXT("Beehive", "Beehive"), EPlaceableKind::Beehive, 5.f);
	auto* Compost = Thing(TEXT("CompostBin"), LOCTEXT("CompostBin", "Compost bin"), EPlaceableKind::CompostBin, 5.f);
	auto* SeedMaker = Thing(TEXT("SeedMaker"), LOCTEXT("SeedMaker", "Seed maker"), EPlaceableKind::SeedMaker, 5.f);
	auto* SapTap = Thing(TEXT("SapTap"), LOCTEXT("SapTap", "Sap tap"), EPlaceableKind::SapTap, 2.f);
	auto* CrabPot = Thing(TEXT("CrabPot"), LOCTEXT("CrabPot", "Crab pot"), EPlaceableKind::CrabPot, 2.f);
	auto* AppleTree = Thing(TEXT("AppleTree"), LOCTEXT("AppleTree", "Apple tree"), EPlaceableKind::FruitTree, 2.f);
	AppleTree->Fruit = Apple;
	AppleTree->FruitSeasons = { EFarmSeason::Autumn };
	auto* PearTree = Thing(TEXT("PearTree"), LOCTEXT("PearTree", "Pear tree"), EPlaceableKind::FruitTree, 2.f);
	PearTree->Fruit = Pear;
	PearTree->FruitSeasons = { EFarmSeason::Summer };
	auto* Sprinkler1 = Thing(TEXT("Sprinkler1"), LOCTEXT("Sprinkler1", "Sprinkler"), EPlaceableKind::Sprinkler, 2.f, 1);
	auto* Sprinkler2 = Thing(TEXT("Sprinkler2"), LOCTEXT("Sprinkler2", "Good sprinkler"), EPlaceableKind::Sprinkler, 2.f, 2);
	auto* Sprinkler3 = Thing(TEXT("Sprinkler3"), LOCTEXT("Sprinkler3", "Great sprinkler"), EPlaceableKind::Sprinkler, 2.f, 3);

	Recipe(Fence, { Need(Wood, 1) });
	Recipe(Gate, { Need(Wood, 4) });
	Recipe(Campfire, { Need(Wood, 5), Need(Stone, 5) });
	Recipe(Scarecrow, { Need(Wood, 12) });
	Recipe(Jar, { Need(Wood, 10), Need(Stone, 10) });
	Recipe(Barrel, { Need(Wood, 20) });
	Recipe(Hive, { Need(Wood, 25) });
	Recipe(Compost, { Need(Wood, 15) });
	Recipe(SeedMaker, { Need(Wood, 15), Need(Stone, 10) });
	Recipe(SapTap, { Need(Wood, 10), Need(Stone, 5) });
	Recipe(CrabPot, { Need(Wood, 15), Need(Stone, 5) });
	Recipe(AppleTree, { Need(Wood, 10), Need(CompostGoods, 5) });
	Recipe(PearTree, { Need(Wood, 10), Need(CompostGoods, 5) });
	Recipe(Sprinkler1, { Need(Wood, 5), Need(Stone, 15) });
	Recipe(Sprinkler2, { Need(Sprinkler1, 1), Need(Stone, 25) });
	Recipe(Sprinkler3, { Need(Sprinkler2, 1), Need(Stone, 50) });

	Gather(TEXT("Oak"), EFarmTool::Axe, Wood, 8);
	Gather(TEXT("Pine"), EFarmTool::Axe, Wood, 8);
	Gather(TEXT("Rock"), EFarmTool::Pickaxe, Stone, 5);
}

const UCraftBook& UCraftBook::Get()
{
	const auto* Book = GetDefault<UCraftSettings>()->Book.LoadSynchronous();
	return Book ? *Book : *GetDefault<UCraftBook>();
}

const UItemType* UCraftBook::FindItem(FName InId) const
{
	for (const UItemType* Item : Items) if (Item && Item->GetItemId() == InId) return Item;
	return nullptr;
}

const FGatherRule* UCraftBook::FindGatherRule(FName InResource) const
{
	return GatherRules.FindByPredicate([InResource](const FGatherRule& InRule) { return InRule.Resource == InResource; });
}

bool UCraftBook::IsTree(const FTileResource* InResource) const
{
	if (!InResource || !InResource->Type || InResource->Growth < 1.f) return false;
	const auto* Rule = FindGatherRule(InResource->Type->GetResourceId());
	return Rule && Rule->Tool == EFarmTool::Axe;
}

#if WITH_EDITOR
EDataValidationResult UCraftBook::IsDataValid(FDataValidationContext& Context) const
{
	auto Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	auto Fail = [&Context, &Result](const FText& InReason)
	{
		Context.AddError(InReason);
		Result = EDataValidationResult::Invalid;
	};

	TSet<FName> Ids;
	for (const UItemType* Item : Items)
	{
		if (!Item)
		{
			Fail(LOCTEXT("EmptyItem", "An item slot is empty."));
			continue;
		}
		auto bTaken = false;
		Ids.Add(Item->GetItemId(), &bTaken);
		if (bTaken) Fail(FText::Format(LOCTEXT("SameId", "Two items have the id {0}: recipes would add them together."), FText::FromName(Item->GetItemId())));
	}
	for (const auto& Recipe : Recipes)
	{
		if (!Recipe.Output || Recipe.Needs.ContainsByPredicate([](const FCraftNeed& InNeed) { return !InNeed.Item; }))
		{
			Fail(LOCTEXT("EmptyRecipe", "A recipe has an empty item."));
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
