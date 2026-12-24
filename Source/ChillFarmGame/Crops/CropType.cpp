#include "CropType.h"

#include "Engine/StaticMesh.h"
#include "Misc/DataValidation.h"
#include "Misc/PackageName.h"

#define LOCTEXT_NAMESPACE "CropType"


UCropType::UCropType()
{
	// Placeholder crop from engine shapes: a seed, a sprout, a young plant and the ripe crop.
	// Real crop assets replace all of this; it exists so the loop can be played without art.
	// Paths only: nothing is loaded until a crop is drawn (/Engine/BasicShapes is always cooked).
	const TSoftObjectPtr<UStaticMesh> Sphere(FSoftObjectPath(TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	const TSoftObjectPtr<UStaticMesh> Cone(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cone.Cone")));

	DisplayName = LOCTEXT("PlaceholderName", "Placeholder crop");

	auto AddStage = [this](int32 InDays, const TSoftObjectPtr<UStaticMesh>& InMesh, const FVector& InScale)
	{
		auto& Stage = Stages.AddDefaulted_GetRef();
		Stage.Days = InDays;
		Stage.Mesh = InMesh;
		Stage.Scale = InScale;
	};
	AddStage(1, Sphere, FVector(0.12, 0.12, 0.06));
	AddStage(1, Cone, FVector(0.15, 0.15, 0.2));
	AddStage(2, Cone, FVector(0.3, 0.3, 0.45));
	AddStage(1, Sphere, FVector(0.45, 0.45, 0.45));
}

bool UCropType::HasModel(const TSoftObjectPtr<UStaticMesh>& InModel)
{
	return !InModel.IsNull() && FPackageName::DoesPackageExist(InModel.GetLongPackageName());
}

void UCropType::GetAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	for (const auto& Stage : Stages)
	{
		if (HasModel(Stage.Model))
		{
			OutPaths.AddUnique(Stage.Model.ToSoftObjectPath());
			continue;
		}
		if (!Stage.Mesh.IsNull()) OutPaths.AddUnique(Stage.Mesh.ToSoftObjectPath());
		if (!Stage.Material.IsNull()) OutPaths.AddUnique(Stage.Material.ToSoftObjectPath());
	}
	if (HasModel(GiantModel)) OutPaths.AddUnique(GiantModel.ToSoftObjectPath());
}

bool UCropType::GrowsIn(EFarmSeason InSeason) const
{
	return Seasons.IsEmpty() || Seasons.Contains(InSeason);
}

int32 UCropType::GetDaysToRipe() const
{
	int32 Days = 0;
	for (int32 Index = 0; Index < GetLastStage(); ++Index) Days += FMath::Max(1, Stages[Index].Days);
	return Days;
}

#if WITH_EDITOR
EDataValidationResult UCropType::IsDataValid(FDataValidationContext& Context) const
{
	auto Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	if (Stages.Num() < 2)
	{
		Context.AddError(LOCTEXT("TooFewStages", "A crop needs at least two stages: one to grow in and the ripe one."));
		Result = EDataValidationResult::Invalid;
	}
	if (Stages.Num() > MAX_uint8)
	{
		Context.AddError(LOCTEXT("TooManyStages", "A crop can have at most 255 stages."));
		Result = EDataValidationResult::Invalid;
	}
	if (RegrowStage != INDEX_NONE && !Stages.IsValidIndex(RegrowStage))
	{
		Context.AddError(FText::Format(LOCTEXT("BadRegrowStage", "Regrow stage {0} does not exist."), FText::AsNumber(RegrowStage)));
		Result = EDataValidationResult::Invalid;
	}
	if (RegrowStage == GetLastStage() && RegrowStage != INDEX_NONE)
	{
		Context.AddError(LOCTEXT("RegrowRipe", "Regrow stage is the ripe stage: the crop could be harvested every day without growing."));
		Result = EDataValidationResult::Invalid;
	}
	for (int32 Index = 0; Index < Stages.Num(); ++Index)
	{
		if (Stages[Index].Mesh.IsNull() && Stages[Index].Model.IsNull())
		{
			Context.AddWarning(FText::Format(LOCTEXT("NoMesh", "Stage {0} has no mesh: the crop is invisible in it."), FText::AsNumber(Index)));
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
