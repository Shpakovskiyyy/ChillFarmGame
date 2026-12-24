#include "CropBook.h"

#include "CropType.h"

#define LOCTEXT_NAMESPACE "CropBook"


namespace CropBookPrivate
{
	const FColor Leaf(70, 130, 55, 255);
	const FColor Seed(110, 80, 50, 255);

	enum class EShape : uint8 { Sphere, Cone, Cylinder };

	TSoftObjectPtr<UStaticMesh> GetMesh(EShape InShape)
	{
		switch (InShape)
		{
			case EShape::Cone:     return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cone.Cone")));
			case EShape::Cylinder: return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
			default:               return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		}
	}

	// Made by AssetTools/tools/blender_crops.py and imported by ue_import_crops.py.
	TSoftObjectPtr<UStaticMesh> GetModel(const FString& InName)
	{
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(TEXT("/Game/ChillFarmGame/Crops/SM_%s.SM_%s"), *InName, *InName)));
	}

	// A seed, a sprout, a young plant and the ripe crop. The shapes and colors stand in for models that are not there.
	void SetLook(UCropType& InOutCrop, const FIntVector& InDays, EShape InShape, const FVector& InScale, const FColor& InColor)
	{
		InOutCrop.Stages.Reset();
		const auto Name = InOutCrop.GetName();
		auto AddStage = [&InOutCrop](int32 InStageDays, const FString& InModel, EShape InStageShape, const FVector& InStageScale, const FColor& InStageColor)
		{
			auto& Stage = InOutCrop.Stages.AddDefaulted_GetRef();
			Stage.Days = InStageDays;
			Stage.Model = GetModel(InModel);
			Stage.Mesh = GetMesh(InStageShape);
			Stage.Scale = InStageScale;
			Stage.Color = InStageColor;
		};
		AddStage(InDays.X, TEXT("Seeds"), EShape::Sphere, FVector(0.12, 0.12, 0.06), Seed);
		AddStage(InDays.Y, Name + TEXT("_Sprout"), EShape::Cone, FVector(0.15, 0.15, 0.2), Leaf);
		AddStage(InDays.Z, Name + TEXT("_Young"), EShape::Cone, FVector(0.3, 0.3, 0.6 * InScale.Z + 0.1), Leaf);
		AddStage(1, Name, InShape, InScale, InColor);
	}
}


UCropBook::UCropBook()
{
	using namespace CropBookPrivate;
	if (!HasAnyFlags(RF_ClassDefaultObject)) return;

	auto Add = [this](FName InId, const FText& InName, int32 InSellPrice, int32 InSeedPrice, ECropDemand InDemand, const TArray<EFarmSeason>& InSeasons)
	{
		auto* Crop = CreateDefaultSubobject<UCropType>(InId);
		Crop->DisplayName = InName;
		Crop->SellPrice = InSellPrice;
		Crop->SeedPrice = InSeedPrice;
		Crop->Demand = InDemand;
		Crop->Seasons = InSeasons;
		Crops.Add(Crop);
		return Crop;
	};

	auto* Carrot = Add(TEXT("Carrot"), LOCTEXT("Carrot", "Carrot"), 25, 10, ECropDemand::Light, { EFarmSeason::Spring, EFarmSeason::Autumn });
	SetLook(*Carrot, FIntVector(1, 1, 2), EShape::Cone, FVector(0.25, 0.25, 0.4), FColor(235, 125, 35, 255));

	auto* Potato = Add(TEXT("Potato"), LOCTEXT("Potato", "Potato"), 40, 16, ECropDemand::Light, { EFarmSeason::Spring });
	SetLook(*Potato, FIntVector(2, 2, 2), EShape::Sphere, FVector(0.4, 0.3, 0.25), FColor(190, 150, 95, 255));

	auto* Pea = Add(TEXT("Pea"), LOCTEXT("Pea", "Peas"), 14, 12, ECropDemand::Restoring, { EFarmSeason::Spring });
	SetLook(*Pea, FIntVector(1, 2, 2), EShape::Cylinder, FVector(0.2, 0.2, 0.6), FColor(125, 190, 75, 255));
	Pea->HarvestYield = 2;

	auto* Cabbage = Add(TEXT("Cabbage"), LOCTEXT("Cabbage", "Cabbage"), 55, 20, ECropDemand::Hungry, { EFarmSeason::Spring, EFarmSeason::Autumn });
	SetLook(*Cabbage, FIntVector(2, 2, 3), EShape::Sphere, FVector(0.55, 0.55, 0.4), FColor(150, 205, 120, 255));

	auto* Tomato = Add(TEXT("Tomato"), LOCTEXT("Tomato", "Tomato"), 22, 30, ECropDemand::Hungry, { EFarmSeason::Summer });
	SetLook(*Tomato, FIntVector(2, 2, 3), EShape::Sphere, FVector(0.4, 0.4, 0.55), FColor(215, 50, 40, 255));
	Tomato->RegrowStage = 2;

	auto* Corn = Add(TEXT("Corn"), LOCTEXT("Corn", "Corn"), 62, 22, ECropDemand::Hungry, { EFarmSeason::Summer });
	SetLook(*Corn, FIntVector(2, 3, 3), EShape::Cylinder, FVector(0.22, 0.22, 1.5), FColor(240, 200, 60, 255));
	Corn->bTall = true;

	auto* Bean = Add(TEXT("Bean"), LOCTEXT("Bean", "Beans"), 14, 12, ECropDemand::Restoring, { EFarmSeason::Summer, EFarmSeason::Autumn });
	SetLook(*Bean, FIntVector(1, 2, 2), EShape::Cylinder, FVector(0.2, 0.2, 0.6), FColor(60, 150, 90, 255));
	Bean->HarvestYield = 2;

	auto* Pumpkin = Add(TEXT("Pumpkin"), LOCTEXT("Pumpkin", "Pumpkin"), 75, 28, ECropDemand::Hungry, { EFarmSeason::Autumn });
	SetLook(*Pumpkin, FIntVector(2, 3, 4), EShape::Sphere, FVector(0.7, 0.7, 0.5), FColor(230, 115, 25, 255));

	// The frost spares crops that grow in winter.
	auto* Kale = Add(TEXT("Kale"), LOCTEXT("Kale", "Kale"), 30, 12, ECropDemand::Light, { EFarmSeason::Autumn, EFarmSeason::Winter });
	SetLook(*Kale, FIntVector(1, 2, 2), EShape::Cone, FVector(0.5, 0.5, 0.5), FColor(45, 100, 75, 255));

	auto* Leek = Add(TEXT("Leek"), LOCTEXT("Leek", "Leek"), 45, 18, ECropDemand::Light, { EFarmSeason::Winter });
	SetLook(*Leek, FIntVector(2, 2, 3), EShape::Cylinder, FVector(0.15, 0.15, 0.6), FColor(205, 225, 170, 255));

	// As long as a whole week, so nobody orders it at the noticeboard.
	auto* Wheat = Add(TEXT("Wheat"), LOCTEXT("Wheat", "Wheat"), 18, 12, ECropDemand::Light, { EFarmSeason::Summer, EFarmSeason::Autumn });
	SetLook(*Wheat, FIntVector(2, 2, 3), EShape::Cone, FVector(0.35, 0.35, 0.8), FColor(225, 190, 95, 255));
	Wheat->HarvestYield = 3;
	Wheat->bGrain = true;

	// One for each season.
	for (auto* Crop : { Carrot, Tomato, Pumpkin, Kale })
	{
		Crop->bCanBeGiant = true;
		Crop->GiantModel = GetModel(TEXT("Giant") + Crop->GetName());
	}

	// Grain and tall leaves move most; plants tied to poles and heavy ones on the ground hardly do.
	Carrot->WindResponse = 0.6f;
	Potato->WindResponse = 0.4f;
	Pea->WindResponse = 0.3f;
	Cabbage->WindResponse = 0.15f;
	Tomato->WindResponse = 0.3f;
	Corn->WindResponse = 0.7f;
	Bean->WindResponse = 0.5f;
	Pumpkin->WindResponse = 0.25f;
	Kale->WindResponse = 0.35f;
	Leek->WindResponse = 0.5f;
	Wheat->WindResponse = 1.f;

	Companions = {
		{ TEXT("Carrot"), TEXT("Pea") },
		{ TEXT("Potato"), TEXT("Cabbage") },
		{ TEXT("Corn"), TEXT("Bean") },
		{ TEXT("Tomato"), TEXT("Bean") },
		{ TEXT("Pumpkin"), TEXT("Bean") },
		{ TEXT("Kale"), TEXT("Leek") },
	};
}

const UCropType* UCropBook::FindCrop(FName InId) const
{
	for (const UCropType* Crop : Crops) if (Crop && Crop->GetCropId() == InId) return Crop;
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
