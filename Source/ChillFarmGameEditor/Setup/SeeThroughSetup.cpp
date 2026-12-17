#include "SeeThroughSetup.h"

#include "MaterialSetupUtils.h"
#include "OcclusionRules.h"
#include "TreePadSetup.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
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
if (Camera.w <= 0.0 || all(XY == ZRadius)) return float3(1.0, 0.0, 0.0);
// Zero centre and radius with both markers selects the per-pixel wood cone.
if (LocalRadius == 0.0 && Z == 0.0 && all(round(XY) == 0.0)) return float3(-1.0, 0.0, 0.0);
if (!(abs(Z) <= %d.0 && LocalRadius > 0.0 && LocalRadius <= %d.0))
{
	return float3(1.0, 0.0, 0.0);
}
// The vertex material parameters supply the instance transform, or the primitive's for a plain mesh.
FDFMatrix Instance = GetInstanceToWorldDF(Parameters);
// The origin is shared by every vertex and pad of this tree. Keep the seed small enough to round in the pixel shader.
uint3 Origin = asuint((int3)round(Instance.M[3].xyz + Instance.PostTranslation));
uint Seed = (Origin.x * 0x9E3779B9u) ^ (Origin.y * 0x85EBCA6Bu) ^ (Origin.z * 0xC2B2AE35u);
Seed ^= Seed >> 16;
Seed *= 0x7FEB352Du;
Seed ^= Seed >> 15;
Seed &= 0xFFFFu;
float3 A = Instance.M[0].xyz;
float3 B = Instance.M[1].xyz;
float3 C = Instance.M[2].xyz;
float Radius = LocalRadius * sqrt(max(dot(A, A), max(dot(B, B), dot(C, C))));
float3 LocalCenter = float3(round(XY), Z);
float3 V = mul(float4(LocalCenter, 1.0), Instance.M).xyz + (Instance.PostTranslation - Camera.xyz);
%s)HLSL"), CenterZMarker, RadiusMarker, CenterZLimit, RadiusLimit, OcclusionRules::PadShaderCode);
	}

	FString MakeTreeMaskCode()
	{
		return FString::Printf(TEXT(R"HLSL(
float FadeOpacity = PadOpacity.x;
if (FadeOpacity < -0.5)
{
	Pawn.w = WoodShape.x;
	Cursor.w = WoodShape.y;
	Shape.y = WoodShape.w;
	Shape.w = clamp(WoodShape.z, 0.01, 1.0);
	const float MinRise = %.1f;
%s	if (Opacity >= 0.999) return 1.0;
	FadeOpacity = Opacity;
}
else if (FadeOpacity >= 0.0 && FadeOpacity < 1.0)
{
	const int LeafSlotCount = %d;
	const float LeafSlotJitter = %.9g;
	const float LeafMinRadius = %.9g;
	const float LeafMaxRadius = %.9g;
	const float LeafHalfLengthCap = %.9g;
	const float LeafMinSizeScale = %.9g;
	const float LeafTurnSpread = %.9g;
	const float LeafMinAspect = %.9g;
	const float LeafMaxAspect = %.9g;
%s}
float Opacity = FadeOpacity;
if (Opacity >= 1.0) return 1.0;
if (Opacity <= 0.0) return 0.0;
%s)HLSL"), OcclusionRules::TreeWoodMinRise, OcclusionRules::ConeOpacityShaderCode,
			OcclusionRules::LeafSlotCount, OcclusionRules::LeafSlotJitter, OcclusionRules::LeafMinRadius,
			OcclusionRules::LeafMaxRadius, OcclusionRules::LeafHalfLengthCap, OcclusionRules::LeafMinSizeScale,
			OcclusionRules::LeafTurnSpread, OcclusionRules::LeafMinAspect, OcclusionRules::LeafMaxAspect,
			OcclusionRules::LeafShaderCode, OcclusionRules::DitherShaderCode);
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
		OcclusionRules::PadViewParameter, OcclusionRules::PadShapeParameter,
		OcclusionRules::WoodShapeParameter, OcclusionRules::LeafShapeParameter };
	auto bChanged = MaterialSetup::AddVectors(InWorld, Names);
	bChanged |= MaterialSetup::KeepReservedLast(InWorld);
	return bChanged;
}

bool SeeThroughSetup::SetUpTerrainMaterial(UMaterial& InMaterial, UMaterialParameterCollection& InWorld)
{
	using namespace SeeThroughSetupPrivate;

	const auto Code = FString::Printf(TEXT("const float MinRise = %.1f;\n%sif (Opacity >= 0.999) return 1.0;%s"),
		TerrainMinRise, OcclusionRules::ConeOpacityShaderCode, OcclusionRules::DitherShaderCode);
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
		{ TEXT("WoodShape"), OcclusionRules::WoodShapeParameter },
		{ TEXT("PadView"), OcclusionRules::PadViewParameter },
		{ TEXT("PadShape"), OcclusionRules::PadShapeParameter },
		{ TEXT("LeafShape"), OcclusionRules::LeafShapeParameter }
	};
	const auto HasInput = [&Mask](FName InName)
	{
		return Mask && Mask->Inputs.ContainsByPredicate([InName](const FCustomInput& InInput)
		{
			return InInput.InputName == InName;
		});
	};
	auto bHasMaskInputs = true;
	for (const auto& Input : MaskInputs) bHasMaskInputs &= HasInput(Input.Key);
	if (Opacity && Opacity->Code == Code && Opacity->OutputType == CMOT_Float3 && Mask && Mask->Code == MaskCode
		&& bHasMaskInputs && InMaterial.BlendMode == BLEND_Masked)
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
		constexpr int32 PadShapeOffsetY = 480;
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
		AddCustomInput(*Opacity, TEXT("PadShape"),
			*AddCollectionParameter(InMaterial, InWorld, OcclusionRules::PadShapeParameter,
				PadX - PadInputColumnOffsetX, Y + PadShapeOffsetY));
	}
	Opacity->Code = Code;
	Opacity->OutputType = CMOT_Float3;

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
	Mask->Code = MaskCode;
	Opacity->PostEditChange();
	Mask->PostEditChange();
	InMaterial.BlendMode = BLEND_Masked;
	InMaterial.PostEditChange();
	UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: tree wood fade and leaf garland updated"), *InMaterial.GetName());
	return true;
}
