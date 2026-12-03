#include "SeeThroughSetup.h"

#include "MaterialSetupUtils.h"
#include "OcclusionRules.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionShadowReplace.h"
#include "Materials/MaterialParameterCollection.h"

namespace SeeThroughSetupPrivate
{
	const TCHAR* NodeDescription = TEXT("CFG See Through");

	FString MakeCode(float InMinRise)
	{
		return FString::Printf(TEXT("const float MinRise = %.1f;\n%s"), InMinRise, OcclusionRules::ShaderCode);
	}

	TArray<FName> GetNames()
	{
		return { OcclusionRules::CameraParameter, OcclusionRules::PawnParameter, OcclusionRules::CursorParameter, OcclusionRules::ShapeParameter };
	}
}

bool SeeThroughSetup::AddParameters(UMaterialParameterCollection& InWorld)
{
	bool bChanged = MaterialSetup::AddVectors(InWorld, SeeThroughSetupPrivate::GetNames());
	bChanged |= MaterialSetup::KeepReservedLast(InWorld);
	return bChanged;
}

bool SeeThroughSetup::SetUpMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld, float InMinRise)
{
	using namespace SeeThroughSetupPrivate;
	using namespace MaterialSetup;

	const FString Code = MakeCode(InMinRise);
	InMaterial.PreEditChange(nullptr);

	if (UMaterialExpressionCustom* Existing = FindCustom(InMaterial, NodeDescription))
	{
		const bool bChanged = Existing->Code != Code || InMaterial.BlendMode != BLEND_Masked;
		if (bChanged)
		{
			Existing->Code = Code;
			Existing->PostEditChange();
			InMaterial.BlendMode = BLEND_Masked;
		}
		InMaterial.PostEditChange();
		UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: see-through %s"), *InMaterial.GetName(), bChanged ? TEXT("code updated") : TEXT("up to date"));
		return bChanged;
	}

	constexpr int32 X = -700;
	constexpr int32 Y = 1400;

	auto* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionCustom::StaticClass(), X, Y));
	Custom->Desc = NodeDescription;
	Custom->Code = Code;
	Custom->OutputType = CMOT_Float1;
	Custom->Inputs.Reset();
	AddCustomInput(*Custom, TEXT("P"), *AddWorldPosition(InMaterial, X - 350, Y));
	AddCustomInput(*Custom, TEXT("Camera"), *AddCollectionParameter(InMaterial, InWorld, OcclusionRules::CameraParameter, X - 350, Y + 100));
	AddCustomInput(*Custom, TEXT("Pawn"), *AddCollectionParameter(InMaterial, InWorld, OcclusionRules::PawnParameter, X - 350, Y + 180));
	AddCustomInput(*Custom, TEXT("Cursor"), *AddCollectionParameter(InMaterial, InWorld, OcclusionRules::CursorParameter, X - 350, Y + 260));
	AddCustomInput(*Custom, TEXT("Shape"), *AddCollectionParameter(InMaterial, InWorld, OcclusionRules::ShapeParameter, X - 350, Y + 340));

	// Whatever cut the material out before (leaf cards) still does, in the main pass and in shadows.
	UMaterialEditorOnlyData* Data = InMaterial.GetEditorOnlyData();
	UMaterialExpression* OldMask = Data->OpacityMask.Expression;
	const int32 OldOutput = Data->OpacityMask.OutputIndex;

	auto* Switch = CastChecked<UMaterialExpressionShadowReplace>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionShadowReplace::StaticClass(), X + 450, Y));
	if (OldMask)
	{
		auto* Multiply = CastChecked<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionMultiply::StaticClass(), X + 250, Y));
		Multiply->A.Connect(OldOutput, OldMask);
		Multiply->B.Connect(0, Custom);
		Switch->Default.Connect(0, Multiply);
		Switch->Shadow.Connect(OldOutput, OldMask);
	}
	else
	{
		// Trees and banks keep casting their whole shadow while they are faded.
		auto* One = CastChecked<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionConstant::StaticClass(), X + 250, Y + 120));
		One->R = 1.f;
		Switch->Default.Connect(0, Custom);
		Switch->Shadow.Connect(0, One);
	}
	UMaterialEditingLibrary::ConnectMaterialProperty(Switch, TEXT(""), MP_OpacityMask);
	InMaterial.BlendMode = BLEND_Masked;

	Custom->PostEditChange();
	InMaterial.PostEditChange();
	UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: see-through mask added%s"), *InMaterial.GetName(), OldMask ? TEXT(" (kept its own mask)") : TEXT(""));
	return true;
}
