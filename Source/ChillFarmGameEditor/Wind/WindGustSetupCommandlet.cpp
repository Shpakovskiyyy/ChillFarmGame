#include "WindGustSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "SkyController.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialParameterCollection.h"


namespace WindGustSetupPrivate
{
	using namespace MaterialSetup;

	const TCHAR* SkyCollectionPath = TEXT("/Game/ChillFarmGame/Rendering/MPC_Sky.MPC_Sky");
	const TCHAR* MaterialPath = TEXT("/Game/ChillFarmGame/Rendering/M_WindGust.M_WindGust");

	// UV0: x distance along the line in cm, y across it (1 is the stroke's own edge). UV1.x: share of the
	// length. Custom primitive data as UWindGustComponent writes it. 35 is FWindGustTuning::SoftTip.
	const TCHAR* BrushCode = TEXT(R"HLSL(
float4 Line = GetPrimitiveData(Parameters).CustomPrimitiveData[0];
float4 Brush = GetPrimitiveData(Parameters).CustomPrimitiveData[1];
float Head = Line.x;
float Opacity = Line.z;
float Rough = Line.w;
float Split = Brush.x;
float Phase = Brush.z;

float S = Along.x;
float Side = Along.y;
float Fade = smoothstep(0.0, 1.0, Line.y);
float Cover = smoothstep(0.0, 1.0, saturate((Head - S) / 35.0));
float Narrow = (1.0 - 0.78 * Fade) * sqrt(Cover);

// Value noise fixed to the line, so the bristles never crawl.
#define HASH(N) frac(sin((N) * 12.9898 + Phase * 7.31) * 43758.5453)
#define NOISE(X) lerp(HASH(floor(X)), HASH(floor(X) + 1.0), smoothstep(0.0, 1.0, frac(X)))

float Wave = Side > 0.0 ? 0.45 * sin(S * 0.122 + Phase) : 0.43 * sin(S * 0.19 - Phase);
float EdgeNoise = NOISE(S / 9.0 + (Side > 0.0 ? 0.0 : 57.0)) - 0.5;
float Edge = Narrow * (1.0 + Rough * (Wave + 0.9 * EdgeNoise));
float Soft = max(fwidth(Side), 0.01);
float Inside = 1.0 - smoothstep(Edge - Soft, Edge + Soft, abs(Side));

float Pigment = VAlpha * (1.0 - Rough * lerp(0.03, 0.41, NOISE(S / 14.0 + 31.0)));

float Ripple = sin(S * 0.062 + Phase);
float Dry = smoothstep(0.0, 1.0, saturate((Share.x - Split) / 0.16)) * (0.43 + 0.57 * Ripple * Ripple);
float Across = Side / max(Narrow, 0.001);
float Channel = smoothstep(0.21 - 0.28 * Dry - Soft, 0.21 - 0.28 * Dry + Soft, Across)
    * (1.0 - smoothstep(0.21 + 0.15 * Dry - Soft, 0.21 + 0.15 * Dry + Soft, Across));
float Alpha = Opacity * (1.0 - Fade) * Cover * Pigment * Inside * (1.0 - 0.93 * Channel * step(0.16, Dry) * Dry);

#undef HASH
#undef NOISE

// The square root keeps the lines readable at night instead of nearly black.
return float4(VColor * sqrt(saturate(LitTint.rgb)), saturate(Alpha));
)HLSL");

	UMaterial* LoadOrCreateMaterial()
	{
		if (auto* Existing = LoadObject<UMaterial>(nullptr, MaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet)) return Existing;

		const FSoftObjectPath Path(MaterialPath);
		auto* Package = CreatePackage(*Path.GetLongPackageName());
		auto* Material = NewObject<UMaterial>(Package, FName(*Path.GetAssetName()), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Material);
		return Material;
	}

	template <typename T>
	T* AddNode(UMaterial& InMaterial, int32 InX, int32 InY)
	{
		return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, T::StaticClass(), InX, InY));
	}

	UMaterialExpressionComponentMask* AddMask(UMaterial& InMaterial, UMaterialExpression& InFrom, bool bInColor, int32 InY)
	{
		auto* Mask = AddNode<UMaterialExpressionComponentMask>(InMaterial, -300, InY);
		Mask->R = Mask->G = Mask->B = bInColor;
		Mask->A = !bInColor;
		Mask->Input.Connect(0, &InFrom);
		return Mask;
	}

	void Build(UMaterial& InMaterial, UMaterialParameterCollection& InSky)
	{
		InMaterial.PreEditChange(nullptr);
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(&InMaterial);

		InMaterial.BlendMode = BLEND_Translucent;
		InMaterial.SetShadingModel(MSM_Unlit);
		InMaterial.TwoSided = true;

		auto* UV0 = AddNode<UMaterialExpressionTextureCoordinate>(InMaterial, -900, 0);
		auto* UV1 = AddNode<UMaterialExpressionTextureCoordinate>(InMaterial, -900, 100);
		UV1->CoordinateIndex = 1;
		auto* Color = AddNode<UMaterialExpressionVertexColor>(InMaterial, -900, 200);
		auto* LitTint = AddCollectionParameter(InMaterial, InSky, SkyParameters::LitTint, -900, 360);

		auto* Custom = AddNode<UMaterialExpressionCustom>(InMaterial, -600, 0);
		Custom->Desc = TEXT("CFG Wind Gust Brush");
		Custom->Code = BrushCode;
		Custom->OutputType = CMOT_Float4;
		Custom->Inputs.Reset();
		AddCustomInput(*Custom, TEXT("Along"), *UV0);
		AddCustomInput(*Custom, TEXT("Share"), *UV1);
		AddCustomInput(*Custom, TEXT("VColor"), *Color);
		// The vertex colour's outputs are RGB, R, G, B, A.
		AddCustomInput(*Custom, TEXT("VAlpha"), *Color, 4);
		AddCustomInput(*Custom, TEXT("LitTint"), *LitTint);
		Custom->PostEditChange();

		auto* Rgb = AddMask(InMaterial, *Custom, true, 0);
		auto* Alpha = AddMask(InMaterial, *Custom, false, 160);

		// The colour is meant as seen: undo the sky's exposure, which changes through the day.
		auto* Exposed = AddNode<UMaterialExpressionEyeAdaptationInverse>(InMaterial, -150, 0);
		Exposed->LightValueInput.Connect(0, Rgb);

		UMaterialEditingLibrary::ConnectMaterialProperty(Exposed, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Alpha, TEXT(""), MP_Opacity);
		InMaterial.PostEditChange();
	}
}


UWindGustSetupCommandlet::UWindGustSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UWindGustSetupCommandlet::Main(const FString& Params)
{
	using namespace WindGustSetupPrivate;

	auto* Sky = Load<UMaterialParameterCollection>(SkyCollectionPath);
	if (!Sky) return 1;

	auto* Brush = LoadOrCreateMaterial();
	Build(*Brush, *Sky);

	const auto bCompiles = CheckCompiles(*Brush);
	TArray<UPackage*> Packages = { Brush->GetPackage() };
	if (!MaterialSetup::SavePackages(Packages)) return 1;
	return bCompiles ? 0 : 1;
}
