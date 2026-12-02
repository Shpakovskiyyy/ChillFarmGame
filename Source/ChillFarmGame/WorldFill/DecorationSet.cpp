#include "DecorationSet.h"

#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "DecorationSet"


float FDecorationLayer::GetDensity(EBiomeType InBiome) const
{
	const float* Value = Density.Find(InBiome);
	return Value ? FMath::Max(*Value, 0.f) : 0.f;
}

#if WITH_EDITOR
EDataValidationResult UDecorationSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	TSet<FName> Ids;
	for (int32 Index = 0; Index < Layers.Num(); ++Index)
	{
		const FDecorationLayer& Layer = Layers[Index];
		const FText Name = Layer.Id.IsNone() ? FText::Format(LOCTEXT("Unnamed", "Layer {0}"), FText::AsNumber(Index)) : FText::FromName(Layer.Id);

		bool bDuplicate = false;
		Ids.Add(Layer.Id, &bDuplicate);
		if (Layer.Id.IsNone() || bDuplicate)
		{
			Context.AddError(FText::Format(LOCTEXT("BadId", "{0}: every layer needs an id of its own (it salts the scatter)."), Name));
			Result = EDataValidationResult::Invalid;
		}
		if (Layer.Meshes.IsEmpty())
		{
			Context.AddWarning(FText::Format(LOCTEXT("NoMeshes", "{0} has no meshes: nothing is drawn."), Name));
		}
		if (Layer.AllowedTiles.IsEmpty())
		{
			Context.AddError(FText::Format(LOCTEXT("NoTiles", "{0} has no allowed tiles: it can never be placed."), Name));
			Result = EDataValidationResult::Invalid;
		}
		if (Layer.MinFertility > Layer.MaxFertility || Layer.MinMoisture > Layer.MaxMoisture)
		{
			Context.AddError(FText::Format(LOCTEXT("EmptyRange", "{0}: the fertility or moisture range is empty."), Name));
			Result = EDataValidationResult::Invalid;
		}
		if (Layer.MaxWaterDistance > 0 && Layer.MaxWaterDistance < Layer.MinWaterDistance)
		{
			Context.AddError(FText::Format(LOCTEXT("EmptyWater", "{0}: max water distance is below the minimum."), Name));
			Result = EDataValidationResult::Invalid;
		}
		if (Layer.ScaleRange.X > Layer.ScaleRange.Y)
		{
			Context.AddError(FText::Format(LOCTEXT("BadScale", "{0}: the scale range's minimum is above its maximum."), Name));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
