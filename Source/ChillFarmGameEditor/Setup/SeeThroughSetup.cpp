#include "SeeThroughSetup.h"

#include "MaterialSetupUtils.h"
#include "OcclusionRules.h"
#include "TreePadSetup.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionBounds.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionShadowReplace.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialParameterCollection.h"

namespace SeeThroughSetupPrivate
{
	using namespace MaterialSetup;

	const TCHAR* ConeDescription = TEXT("CFG See Through");
	const TCHAR* PadOpacityDescription = TEXT("CFG Tree Pad Opacity");
	const TCHAR* TreeMaskDescription = TEXT("CFG Tree Fade Mask");
	const TCHAR* LeafToneDescription = TEXT("CFG Leaf Rim Tone");

	constexpr float TerrainMinRise = 60.f;
	constexpr int32 X = -700;
	constexpr int32 Y = 1400;
	constexpr int32 MaskInputColumnOffsetX = 350;

	FString MakePadCode()
	{
		using namespace TreePadSetup;

		return FString::Printf(TEXT(R"HLSL(
float Z = round(ZRadius.x - %d.0);
float LocalRadius = round(-ZRadius.y - %d.0);
if (Camera.w <= 0.0 || all(XY == ZRadius)) return 0.0;
const bool Wood = LocalRadius == 0.0 && Z == 0.0 && all(round(XY) == 0.0);
if (!Wood && !(abs(Z) <= %d.0 && LocalRadius > 0.0 && LocalRadius <= %d.0))
{
	return 0.0;
}
// The vertex material parameters supply the instance transform, or the primitive's for a plain mesh.
FDFMatrix Instance = GetInstanceToWorldDF(Parameters);
// Is the tree rooted on the camera's side of the farmer and of the cursor?
float3 Origin = Instance.M[3].xyz + (Instance.PostTranslation - Camera.xyz);
float2 ToPawn = Pawn.xy - Camera.xy;
float2 ToCursor = Cursor.xy - Camera.xy;
float Flags = %d.0 + (dot(Origin.xy - ToPawn, -ToPawn) > 0.0 ? %d.0 : 0.0) + (dot(Origin.xy - ToCursor, -ToCursor) > 0.0 ? %d.0 : 0.0);
float HalfWidth = 0.5 * (HalfSize.x + HalfSize.y) * length(Instance.M[0].xyz);
Flags += %d.0 * clamp(round(HalfWidth / %.1f), 0.0, %d.0);
// The rim's leaves lie on a plane fixed to the tree, so they stay put on it as the view moves.
float3 ScreenRight = float3(-PadView.y, PadView.x, 0.0) / max(length(PadView.xy), 0.001);
float3 Middle = Origin + float3(0.0, 0.0, %.1f);
float PlaneDepth = dot(Middle, PadView.xyz);
float2 PlaneMiddle = float2(dot(Middle, ScreenRight), dot(Middle, cross(PadView.xyz, ScreenRight)));
if (!Wood) Flags += %d.0;
return float4(PlaneDepth, Flags + 0.5, PlaneMiddle);
)HLSL"), CenterZMarker, RadiusMarker, CenterZLimit, RadiusLimit, OcclusionRules::TreeFlag,
			OcclusionRules::FrontOfPawnFlag, OcclusionRules::FrontOfCursorFlag, OcclusionRules::TreeWidthFlag,
			OcclusionRules::TreeWidthStep, OcclusionRules::MaxTreeWidthSteps, OcclusionRules::LeafPlaneHeight,
			OcclusionRules::CrownFlag);
	}

	FString MakeLeafConstants()
	{
		return FString::Printf(TEXT(R"HLSL(const float LeafCellSize = %.9g;
const float LeafLetGo = %.9g;
const float LeafReach = %.9g;
const float LeafGrow = %.9g;
const float LeafTurn = %.9g;
const float LeafAspect = %.9g;
const float SprigTurn = %.9g;
const float SprigWidth = %.9g;
const float SprigTiers = %.9g;
const float SprigNotch = %.9g;
const float LeafHalveBias = %.9g;
const float MaxLeafHalvings = %.9g;
const float MinLeafPlaneDepth = %.9g;
)HLSL"), OcclusionRules::LeafCellSize, OcclusionRules::LeafLetGo, OcclusionRules::LeafReach,
			OcclusionRules::LeafGrow, OcclusionRules::LeafTurn, OcclusionRules::LeafAspect,
			OcclusionRules::SprigTurn, OcclusionRules::SprigWidth, OcclusionRules::SprigTiers, OcclusionRules::SprigNotch,
			OcclusionRules::LeafHalveBias, OcclusionRules::MaxLeafHalvings, OcclusionRules::MinLeafPlaneDepth);
	}

	FString MakeOpeningCode(float InMinRise, bool bInKeepBelowFeet)
	{
		return FString::Printf(TEXT(
			"const float MinRise = %.1f;\nconst bool KeepBelowFeet = %s;\nconst float ScallopCount = %d.0;\nconst float ScallopSway = %.9g;\n%s"),
			InMinRise, bInKeepBelowFeet ? TEXT("true") : TEXT("false"), OcclusionRules::ScallopCount, OcclusionRules::ScallopSway, *(MakeLeafConstants() + OcclusionRules::OpeningShaderCode));
	}

	FString MakeTreeMaskCode()
	{
		return FString::Printf(TEXT(R"HLSL(
Tone = 1.0;
int Flags = (int)floor(PadOpacity.y);
// Rocks, bushes and other props carry no pad data and stay whole.
if ((Flags & %d) == 0) return 1.0;
// ComputeTreeOpening: a small tree gets a smaller opening, and smaller leaves with it.
float TreeOpening = max(%.1f, %.9g * %.1f * (Flags / %d));
Pawn.w = min(WoodShape.x, TreeOpening);
Cursor.w = min(WoodShape.y, TreeOpening);
LeafShape.x *= max(%.9g, Pawn.w / max(WoodShape.x, 1.0));
// A tree rooted in front of the target is cut right through, whatever the depth.
float2 Margin = float2((Flags & %d) != 0 ? -100000.0 : Shape.y, (Flags & %d) != 0 ? -100000.0 : Shape.y);
const bool Crown = (Flags & %d) != 0;
float3 View = PadView.xyz;
float PlaneDepth = PadOpacity.x;
float2 PlaneMiddle = PadOpacity.zw;
%sif (Cut) return 0.0;
Tone = LeafTone;
return 1.0;
)HLSL"), OcclusionRules::TreeFlag, OcclusionRules::MinTreeOpening, OcclusionRules::TreeOpeningShare,
			OcclusionRules::TreeWidthStep, OcclusionRules::TreeWidthFlag, OcclusionRules::MinLeafLengthScale,
			OcclusionRules::FrontOfPawnFlag, OcclusionRules::FrontOfCursorFlag, OcclusionRules::CrownFlag, *MakeOpeningCode(OcclusionRules::TreeMinRise, false));
	}

	UMaterialExpressionCustom* AddCustom(UMaterial& InMaterial, const TCHAR* InDescription, int32 InX, int32 InY)
	{
		auto* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionCustom::StaticClass(), InX, InY));
		Custom->Desc = InDescription;
		Custom->OutputType = CMOT_Float1;
		Custom->Inputs.Reset();
		return Custom;
	}

	UMaterialExpressionTextureCoordinate* AddTexCoord(UMaterial& InMaterial, int32 InChannel, int32 InX, int32 InY)
	{
		auto* Node = CastChecked<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionTextureCoordinate::StaticClass(), InX, InY));
		Node->CoordinateIndex = InChannel;
		return Node;
	}

	void AddTargets(UMaterial& InMaterial, UMaterialParameterCollection& InWorld, UMaterialExpressionCustom& InCustom,
		int32 InX, int32 InY)
	{
		constexpr int32 PawnRowOffsetY = 80;
		constexpr int32 CursorRowOffsetY = 160;

		AddCustomInput(InCustom, TEXT("Camera"),
			*AddCollectionParameter(InMaterial, InWorld, OcclusionRules::CameraParameter, InX, InY));
		AddCustomInput(InCustom, TEXT("Pawn"),
			*AddCollectionParameter(InMaterial, InWorld, OcclusionRules::PawnParameter, InX, InY + PawnRowOffsetY));
		AddCustomInput(InCustom, TEXT("Cursor"),
			*AddCollectionParameter(InMaterial, InWorld, OcclusionRules::CursorParameter, InX, InY + CursorRowOffsetY));
	}

	void AddConeInputs(UMaterial& InMaterial, UMaterialParameterCollection& InWorld,
		UMaterialExpressionCustom& InCustom, int32 InX, int32 InY)
	{
		constexpr int32 ConeTargetOffsetY = 100;
		constexpr int32 ConeShapeOffsetY = 340;

		AddCustomInput(InCustom, TEXT("P"), *AddWorldPosition(InMaterial, InX, InY));
		AddTargets(InMaterial, InWorld, InCustom, InX, InY + ConeTargetOffsetY);
		AddCustomInput(InCustom, TEXT("Shape"),
			*AddCollectionParameter(InMaterial, InWorld, OcclusionRules::ShapeParameter, InX, InY + ConeShapeOffsetY));
	}

	// Each material instance picks its rim. Plain unless told otherwise, so an unlisted tree cannot look odd.
	UMaterialExpressionScalarParameter* AddRimStyle(UMaterial& InMaterial, int32 InX, int32 InY)
	{
		auto* Style = CastChecked<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionScalarParameter::StaticClass(), InX, InY));
		Style->ParameterName = OcclusionRules::RimStyleParameter;
		Style->DefaultValue = static_cast<float>(OcclusionRules::ERimStyle::Plain);
		Style->Group = TEXT("See Through");
		Style->UpdateParameterGuid(true, true);
		return Style;
	}

	UMaterialExpression* FindLeafTone(UMaterial& InMaterial)
	{
		for (const auto& Expression : InMaterial.GetExpressions()) if (Expression && Expression->Desc == LeafToneDescription) return Expression;
		return nullptr;
	}

	// The mask node also gives the rim leaves' tone; the crown's colour is multiplied by it.
	void ConnectLeafTone(UMaterial& InMaterial, UMaterialExpressionCustom& InMask)
	{
		if (InMask.AdditionalOutputs.IsEmpty())
		{
			auto& Output = InMask.AdditionalOutputs.AddDefaulted_GetRef();
			Output.OutputName = TEXT("Tone");
			Output.OutputType = CMOT_Float1;
			InMask.RebuildOutputs();
		}
		if (FindLeafTone(InMaterial)) return;

		auto& BaseColor = InMaterial.GetEditorOnlyData()->BaseColor;
		if (!BaseColor.Expression) return;
		constexpr int32 LeafToneOffsetX = 350;
		constexpr int32 ToneOutputIndex = 1;
		auto* Multiply = CastChecked<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionMultiply::StaticClass(),
			BaseColor.Expression->MaterialExpressionEditorX + LeafToneOffsetX, BaseColor.Expression->MaterialExpressionEditorY));
		Multiply->Desc = LeafToneDescription;
		Multiply->A.Connect(BaseColor.OutputIndex, BaseColor.Expression);
		Multiply->B.Connect(ToneOutputIndex, &InMask);
		UMaterialEditingLibrary::ConnectMaterialProperty(Multiply, TEXT(""), MP_BaseColor);
	}

	void ConnectMask(UMaterial& InMaterial, UMaterialExpressionCustom& InMask, int32 InX, int32 InY)
	{
		constexpr int32 ShadowSwitchOffsetX = 450;
		constexpr int32 ShadowSwitchInputOffsetX = 250;
		constexpr int32 FullShadowNodeOffsetY = 120;

		// Whatever cut the material out before (leaf cards) still does, in the main pass and in shadows.
		auto* Data = InMaterial.GetEditorOnlyData();
		auto* OldMask = Data->OpacityMask.Expression;
		const int32 OldOutput = Data->OpacityMask.OutputIndex;

		auto* Switch = CastChecked<UMaterialExpressionShadowReplace>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionShadowReplace::StaticClass(), InX + ShadowSwitchOffsetX, InY));
		if (OldMask)
		{
			auto* Multiply = CastChecked<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(
				&InMaterial, UMaterialExpressionMultiply::StaticClass(), InX + ShadowSwitchInputOffsetX, InY));
			Multiply->A.Connect(OldOutput, OldMask);
			Multiply->B.Connect(0, &InMask);
			Switch->Default.Connect(0, Multiply);
			Switch->Shadow.Connect(OldOutput, OldMask);
		}
		else
		{
			// Keep the whole shadow while the main pass fades.
			auto* One = CastChecked<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(
				&InMaterial, UMaterialExpressionConstant::StaticClass(),
				InX + ShadowSwitchInputOffsetX, InY + FullShadowNodeOffsetY));
			One->R = 1.f;
			Switch->Default.Connect(0, &InMask);
			Switch->Shadow.Connect(0, One);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Switch, TEXT(""), MP_OpacityMask);
		InMaterial.BlendMode = BLEND_Masked;
	}
}

bool SeeThroughSetup::AddParameters(UMaterialParameterCollection& InWorld)
{
	const FName Names[] = { OcclusionRules::CameraParameter, OcclusionRules::PawnParameter,
		OcclusionRules::CursorParameter, OcclusionRules::ShapeParameter,
		OcclusionRules::PadViewParameter,
		OcclusionRules::TreeOpeningParameter, OcclusionRules::LeafShapeParameter };
	auto bChanged = MaterialSetup::AddVectors(InWorld, Names);
	bChanged |= MaterialSetup::KeepReservedLast(InWorld);
	return bChanged;
}

bool SeeThroughSetup::SetUpTerrainMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld)
{
	using namespace SeeThroughSetupPrivate;

	const auto Code = FString(TEXT("const float2 Margin = Shape.yy;\nconst bool Crown = false;\n"
		"const float RimStyle = 0.0;\nconst float4 LeafShape = 0.0;\nconst float3 View = float3(1.0, 0.0, 0.0);\nconst float PlaneDepth = 1.0;\nconst float2 PlaneMiddle = 0.0;\n")) + MakeOpeningCode(TerrainMinRise, true) + TEXT("return Cut ? 0.0 : 1.0;\n");
	auto* Custom = FindCustom(InMaterial, ConeDescription);
	if (Custom && Custom->Code == Code && InMaterial.BlendMode == BLEND_Masked) return false;

	InMaterial.PreEditChange(nullptr);
	if (!Custom)
	{
		Custom = AddCustom(InMaterial, ConeDescription, X, Y);
		AddConeInputs(InMaterial, InWorld, *Custom, X - MaskInputColumnOffsetX, Y);
		ConnectMask(InMaterial, *Custom, X, Y);
	}

	Custom->Code = Code;
	Custom->PostEditChange();
	InMaterial.BlendMode = BLEND_Masked;
	InMaterial.PostEditChange();
	UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: terrain see-through updated"), *InMaterial.GetName());
	return true;
}

bool SeeThroughSetup::SetUpTreeMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld)
{
	using namespace SeeThroughSetupPrivate;

	const auto Code = MakePadCode();
	const auto MaskCode = MakeTreeMaskCode();
	auto* Opacity = FindCustom(InMaterial, PadOpacityDescription);
	auto* Mask = FindCustom(InMaterial, TreeMaskDescription);
	const TPair<FName, FName> MaskInputs[] = {
		{ TEXT("WoodShape"), OcclusionRules::TreeOpeningParameter },
		{ TEXT("PadView"), OcclusionRules::PadViewParameter },
		{ TEXT("LeafShape"), OcclusionRules::LeafShapeParameter }
	};
	const auto NodeHasInput = [](const UMaterialExpressionCustom* InNode, FName InName)
	{
		return InNode && InNode->Inputs.ContainsByPredicate([InName](const FCustomInput& InInput)
		{
			return InInput.InputName == InName;
		});
	};
	const auto HasInput = [&Mask, &NodeHasInput](FName InName) { return NodeHasInput(Mask, InName); };
	const FName HalfSizeInput(TEXT("HalfSize"));
	const FName OldPadShapeInput(TEXT("PadShape")); // Parted whole pads in the shoulder view, until 2026-12-22.
	auto bHasMaskInputs = HasInput(OcclusionRules::RimStyleParameter);
	for (const auto& Input : MaskInputs) bHasMaskInputs &= HasInput(Input.Key);
	if (Opacity && Opacity->Code == Code && Opacity->OutputType == CMOT_Float4 && Mask && Mask->Code == MaskCode
		&& bHasMaskInputs && NodeHasInput(Opacity, HalfSizeInput)
		&& !NodeHasInput(Opacity, OldPadShapeInput) && FindLeafTone(InMaterial) && InMaterial.BlendMode == BLEND_Masked)
	{
		return false;
	}

	InMaterial.PreEditChange(nullptr);
	if (!Opacity)
	{
		constexpr int32 PadOpacityOffsetX = 650;
		constexpr int32 PadInputColumnOffsetX = 400;
		constexpr int32 PadZRadiusOffsetY = 80;
		constexpr int32 PadTargetOffsetY = 160;
		constexpr int32 PadViewOffsetY = 400;
		constexpr int32 PadX = X - PadOpacityOffsetX;
		Opacity = AddCustom(InMaterial, PadOpacityDescription, PadX, Y);
		AddCustomInput(*Opacity, TEXT("XY"),
			*AddTexCoord(InMaterial, TreePadSetup::CenterXYChannel, PadX - PadInputColumnOffsetX, Y));
		AddCustomInput(*Opacity, TEXT("ZRadius"),
			*AddTexCoord(InMaterial, TreePadSetup::CenterZRadiusChannel,
				PadX - PadInputColumnOffsetX, Y + PadZRadiusOffsetY));
		AddTargets(InMaterial, InWorld, *Opacity, PadX - PadInputColumnOffsetX, Y + PadTargetOffsetY);
		AddCustomInput(*Opacity, TEXT("PadView"),
			*AddCollectionParameter(InMaterial, InWorld, OcclusionRules::PadViewParameter,
				PadX - PadInputColumnOffsetX, Y + PadViewOffsetY));
	}
	for (int32 Index = Opacity->Inputs.Num() - 1; Index >= 0; --Index)
	{
		if (Opacity->Inputs[Index].InputName != OldPadShapeInput) continue;
		auto* Old = Opacity->Inputs[Index].Input.Expression;
		Opacity->Inputs.RemoveAt(Index);
		if (Old) UMaterialEditingLibrary::DeleteMaterialExpression(&InMaterial, Old);
	}
	if (!NodeHasInput(Opacity, HalfSizeInput))
	{
		constexpr int32 HalfSizeOffsetX = 400;
		constexpr int32 HalfSizeOffsetY = 560;
		AddCustomInput(*Opacity, HalfSizeInput, *AddInstanceBounds(InMaterial,
			Opacity->MaterialExpressionEditorX - HalfSizeOffsetX, Opacity->MaterialExpressionEditorY + HalfSizeOffsetY));
	}
	Opacity->Code = Code;
	Opacity->OutputType = CMOT_Float4;

	if (!Mask)
	{
		Mask = FindCustom(InMaterial, ConeDescription);
		if (Mask)
		{
			// Keep the D39 cone inputs and its connections to the original mask and shadow switch.
			Mask->Desc = TreeMaskDescription;
		}
		else
		{
			constexpr int32 TreeConeOffsetY = 600;
			Mask = AddCustom(InMaterial, TreeMaskDescription, X, Y);
			AddConeInputs(InMaterial, InWorld, *Mask, X - MaskInputColumnOffsetX, Y + TreeConeOffsetY);
			ConnectMask(InMaterial, *Mask, X, Y);
		}
		constexpr int32 PadInterpolatorOffsetX = 250;
		auto* Interpolator = CastChecked<UMaterialExpressionVertexInterpolator>(
			UMaterialEditingLibrary::CreateMaterialExpression(
				&InMaterial, UMaterialExpressionVertexInterpolator::StaticClass(), X - PadInterpolatorOffsetX, Y));
		Interpolator->Input.Connect(0, Opacity);
		AddCustomInput(*Mask, TEXT("PadOpacity"), *Interpolator);
	}
	// Keep the saved input pins, interpolator and mask connections. Append only the new inputs.
	constexpr int32 NewMaskInputsOffsetY = 1020;
	constexpr int32 NewMaskInputSpacingY = 80;
	auto InputY = Y + NewMaskInputsOffsetY;
	for (const auto& Input : MaskInputs)
	{
		if (!HasInput(Input.Key))
		{
			AddCustomInput(*Mask, Input.Key,
				*AddCollectionParameter(InMaterial, InWorld, Input.Value, X - MaskInputColumnOffsetX, InputY));
		}
		InputY += NewMaskInputSpacingY;
	}
	if (!HasInput(OcclusionRules::RimStyleParameter))
	{
		AddCustomInput(*Mask, OcclusionRules::RimStyleParameter, *AddRimStyle(InMaterial, X - MaskInputColumnOffsetX, InputY));
	}
	Mask->Code = MaskCode;
	ConnectLeafTone(InMaterial, *Mask);
	Opacity->PostEditChange();
	Mask->PostEditChange();
	InMaterial.BlendMode = BLEND_Masked;
	InMaterial.PostEditChange();
	UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: tree see-through updated"), *InMaterial.GetName());
	return true;
}
