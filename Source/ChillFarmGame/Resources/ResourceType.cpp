#include "ResourceType.h"

#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "ResourceType"


FName UResourceTypeData::GetResourceId() const
{
	return Id.IsNone() ? GetFName() : Id;
}

float UResourceTypeData::GetDensity(EBiomeType InBiome) const
{
	const float* Value = Density.Find(InBiome);
	return Value ? FMath::Clamp(*Value, 0.f, 1.f) : 0.f;
}

#if WITH_EDITOR
EDataValidationResult UResourceTypeData::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	if (MinFertility > MaxFertility || MinMoisture > MaxMoisture)
	{
		Context.AddError(LOCTEXT("EmptyRange", "The fertility or moisture range is empty: the minimum is above the maximum."));
		Result = EDataValidationResult::Invalid;
	}
	if (MaxWaterDistance > 0 && MaxWaterDistance < MinWaterDistance)
	{
		Context.AddError(LOCTEXT("EmptyWaterRange", "Max water distance is below the minimum: it can never be placed."));
		Result = EDataValidationResult::Invalid;
	}
	if (AllowedTiles.IsEmpty())
	{
		Context.AddError(LOCTEXT("NoTiles", "No allowed tiles: it can never be placed."));
		Result = EDataValidationResult::Invalid;
	}
	if (ScaleRange.X > ScaleRange.Y)
	{
		Context.AddError(LOCTEXT("BadScale", "The scale range's minimum is above its maximum."));
		Result = EDataValidationResult::Invalid;
	}
	if (Meshes.Num() > MAX_uint8 + 1)
	{
		Context.AddError(LOCTEXT("TooManyMeshes", "A resource type can have at most 256 meshes."));
		Result = EDataValidationResult::Invalid;
	}
	return Result;
}

EDataValidationResult UResourceSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	TSet<FName> Ids;
	for (int32 Index = 0; Index < Types.Num(); ++Index)
	{
		const UResourceTypeData* Type = Types[Index];
		if (!Type)
		{
			Context.AddError(FText::Format(LOCTEXT("EmptySlot", "Slot {0} is empty."), FText::AsNumber(Index)));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		bool bDuplicate = false;
		Ids.Add(Type->GetResourceId(), &bDuplicate);
		if (bDuplicate)
		{
			Context.AddError(FText::Format(LOCTEXT("DuplicateId", "Two types have the id '{0}': saves could not tell them apart."), FText::FromName(Type->GetResourceId())));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
