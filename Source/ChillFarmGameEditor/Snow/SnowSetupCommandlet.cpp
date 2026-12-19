#include "SnowSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "SkyController.h"
#include "SnowRules.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/TextureRenderTarget2D.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/App.h"
#include "RHIShaderPlatform.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGSnowSetup, Log, All);


namespace SnowSetupPrivate
{
	using namespace MaterialSetup;
	using namespace SnowRules;

	const TCHAR* TerrainPath = TEXT("/Game/ChillFarmGame/World/Materials/M_Terrain.M_Terrain");
	const TCHAR* ToonPropPath = TEXT("/Game/ChillFarmGame/World/Materials/M_ToonProp.M_ToonProp");

	// Marks the node so a second run can update its code in place.
	const TCHAR* SnowNodeDescription = TEXT("CFG Snow Cover");
	const TCHAR* TrailUpdateDescription = TEXT("CFG Snow Trail Update");

	// Snow.x is the cover from SnowRules. World position before sway keeps the pattern on moving
	// leaves. Noise gives the snow a hard, irregular edge and raises the slope cutoff in patches.
	const TCHAR* const SnowCode = TEXT(R"HLSL(
float Amount = saturate(Snow.x);
if (Amount <= 0.0 || NormalWS.z < 0.65) return Base;

float2 Q = P.xy / 95.0;
float2 I = floor(Q);
float2 F = Q - I;
float2 U = F * F * (3.0 - 2.0 * F);
float Corner[4];
for (uint C = 0u; C < 4u; ++C)
{
    float2 L = I + float2(C & 1u, C >> 1u);
    float3 H = frac(float3(L.x, L.y, L.x) * 0.1031);
    H += dot(H, H.yzx + 33.33);
    Corner[C] = frac((H.x + H.y) * H.z);
}
float Noise = lerp(lerp(Corner[0], Corner[1], U.x), lerp(Corner[2], Corner[3], U.x), U.y);

float MinUp = lerp(0.65, 0.78, Noise);
float Slope = saturate((1.0 - NormalWS.z) / (1.0 - MinUp));
float Threshold = lerp(Noise, 1.0, Slope);
if (NormalWS.z < MinUp || Amount < Threshold) return Base;
float3 SnowColor = float3(0.82, 0.88, 0.94);
)HLSL");

	const TCHAR* const TerrainTrailCode = TEXT(R"HLSL(
float2 TrailUV = (P.xy - TrailWindow.xy) * TrailWindow.z + 0.5;
if (TrailWindow.w > 0.0 && all(TrailUV >= 0.0) && all(TrailUV < 1.0))
{
    float2 Mask = Texture2DSampleLevel(TrailMask, TrailMaskSampler, TrailUV, 0).rg;
    float Rim = saturate(Mask.g - Mask.r);
    SnowColor = lerp(SnowColor, float3(0.97, 0.99, 1.0), Rim);
    SnowColor = lerp(SnowColor, float3(0.45, 0.58, 0.79), Mask.r);
}
)HLSL");

	// RG is the pressed print and the full brush, including the raised rim. A print is a sole and a heel. Integer loads preserve
	// the overlapping texels exactly when scrolling. The source and destination are different masks.
	const TCHAR* const TrailUpdateCode = TEXT(R"HLSL(
uint Width, Height;
TrailMask.GetDimensions(Width, Height);
int2 Size = int2(Width, Height);
int2 Texel = int2(UV * Size);
int2 OldTexel = Texel + int2(Update.xy);
float2 Mask = 0.0;
if (all(OldTexel >= 0) && all(OldTexel < Size))
{
    Mask = max(0.0, TrailMask.Load(int3(OldTexel, 0)).rg - Update.z);
}
if (Update.w > 0.0)
{
    float2 P = (Texel + 0.5) / Size;
    float2 D = P - Stroke.xy;
    float2 L = float2(dot(D, Stroke.zw), dot(D, float2(-Stroke.w, Stroke.z))) / Update.w;
    float Sole = length((L - float2(0.28, 0.0)) / float2(0.72, 0.5));
    float Heel = length((L + float2(0.64, 0.0)) / float2(0.36, 0.38));
    float Shape = min(Sole, Heel);
    float Core = 1.0 - smoothstep(0.85, 1.1, Shape);
    float Outer = 1.0 - smoothstep(1.25, 1.55, Shape);
    Mask = max(Mask, float2(Core, Outer));
}
return float3(Mask, 0.0);
)HLSL");

	template <typename T>
	T* LoadOrCreate(const TCHAR* InPath, TArray<UPackage*>& OutPackages)
	{
		if (auto* Existing = LoadObject<T>(nullptr, InPath, nullptr, LOAD_NoWarn | LOAD_Quiet)) return Existing;

		const FSoftObjectPath Path(InPath);
		auto* Package = CreatePackage(*Path.GetLongPackageName());
		auto* Asset = NewObject<T>(Package, FName(*Path.GetAssetName()), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Asset);
		OutPackages.AddUnique(Package);
		return Asset;
	}

	template <typename T>
	T* AddNode(UMaterial& InMaterial, int32 InX, int32 InY)
	{
		return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, T::StaticClass(), InX, InY));
	}

	UTextureRenderTarget2D* SetUpTrailMask(TArray<UPackage*>& OutPackages)
	{
		auto* Mask = LoadOrCreate<UTextureRenderTarget2D>(TrailMaskPath, OutPackages);
		const auto bSizeMatches = Mask->SizeX == TrailResolution && Mask->SizeY == TrailResolution;
		const auto bSamplingMatches = Mask->AddressX == TA_Clamp && Mask->AddressY == TA_Clamp && Mask->Filter == TF_Bilinear;
		if (bSizeMatches && bSamplingMatches && Mask->RenderTargetFormat == RTF_RG32f)
		{
			return Mask;
		}

		Mask->RenderTargetFormat = RTF_RG32f;
		Mask->AddressX = Mask->AddressY = TA_Clamp;
		Mask->Filter = TF_Bilinear;
		Mask->InitAutoFormat(TrailResolution, TrailResolution);
		OutPackages.AddUnique(Mask->GetPackage());
		return Mask;
	}

	UMaterialExpressionTextureObjectParameter* AddTrailMask(UMaterial& InMaterial,
		UTextureRenderTarget2D& InMask, int32 InX, int32 InY)
	{
		auto* Texture = AddNode<UMaterialExpressionTextureObjectParameter>(InMaterial, InX, InY);
		Texture->ParameterName = TrailMaskParameter;
		Texture->Texture = &InMask;
		Texture->SamplerType = SAMPLERTYPE_LinearColor;
		return Texture;
	}

	UMaterial* SetUpTrailUpdate(UTextureRenderTarget2D& InMask, TArray<UPackage*>& OutPackages)
	{
		auto* Material = LoadOrCreate<UMaterial>(TrailUpdateMaterialPath, OutPackages);
		auto* Custom = FindCustom(*Material, TrailUpdateDescription);
		if (Custom && Custom->Code == TrailUpdateCode) return Material;

		Material->PreEditChange(nullptr);
		if (!Custom)
		{
			constexpr int32 TrailUpdateNodeX = -220;
			constexpr int32 TrailUpdateInputColumnX = -560;
			constexpr int32 TrailMaskInputY = 120;
			constexpr int32 TrailStrokeInputY = 240;
			constexpr int32 TrailUpdateSettingsInputY = 360;
			constexpr int32 VectorParameterRgbaOutputIndex = 5;

			Material->BlendMode = BLEND_Opaque;
			Material->SetShadingModel(MSM_Unlit);
			Custom = AddNode<UMaterialExpressionCustom>(*Material, TrailUpdateNodeX, 0);
			Custom->Desc = TrailUpdateDescription;
			Custom->OutputType = CMOT_Float3;
			auto* Stroke = AddNode<UMaterialExpressionVectorParameter>(*Material,
				TrailUpdateInputColumnX, TrailStrokeInputY);
			Stroke->ParameterName = TrailStrokeParameter;
			auto* Update = AddNode<UMaterialExpressionVectorParameter>(*Material,
				TrailUpdateInputColumnX, TrailUpdateSettingsInputY);
			Update->ParameterName = TrailUpdateParameter;
			AddCustomInput(*Custom, TEXT("UV"),
				*AddNode<UMaterialExpressionTextureCoordinate>(*Material, TrailUpdateInputColumnX, 0));
			AddCustomInput(*Custom, TEXT("TrailMask"),
				*AddTrailMask(*Material, InMask, TrailUpdateInputColumnX, TrailMaskInputY));
			// Vector parameters output RGB on pin 0. Both values use the RGBA pin.
			AddCustomInput(*Custom, TEXT("Stroke"), *Stroke, VectorParameterRgbaOutputIndex);
			AddCustomInput(*Custom, TEXT("Update"), *Update, VectorParameterRgbaOutputIndex);
			UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_EmissiveColor);
		}
		Custom->Code = TrailUpdateCode;
		Custom->PostEditChange();
		Material->PostEditChange();
		OutPackages.AddUnique(Material->GetPackage());
		return Material;
	}

	// Wrap the existing base colour so puddles remain under the snow. Sway and see-through use
	// separate material inputs.
	bool SetUpSnow(UMaterial& InMaterial, UMaterialParameterCollection& InWorld, UTextureRenderTarget2D* InTrailMask)
	{
		FString Code(SnowCode);
		if (InTrailMask) Code += TerrainTrailCode;
		Code += TEXT("\nreturn SnowColor;\n");

		auto* Custom = FindCustom(InMaterial, SnowNodeDescription);
		if (Custom && Custom->Code == Code) return false;

		constexpr int32 SnowNodeOffsetX = 350;
		InMaterial.PreEditChange(nullptr);
		if (!Custom)
		{
			constexpr int32 SnowPositionOffsetY = 300;
			constexpr int32 SnowNormalOffsetY = 210;
			constexpr int32 SnowCoverOffsetY = 120;

			auto& BaseColor = InMaterial.GetEditorOnlyData()->BaseColor;
			const int32 X = BaseColor.Expression->MaterialExpressionEditorX;
			const int32 Y = BaseColor.Expression->MaterialExpressionEditorY;
			Custom = AddNode<UMaterialExpressionCustom>(InMaterial, X + SnowNodeOffsetX, Y);
			Custom->Desc = SnowNodeDescription;
			Custom->OutputType = CMOT_Float3;
			Custom->Inputs.Reset();

			auto& Base = Custom->Inputs.AddDefaulted_GetRef();
			Base.InputName = TEXT("Base");
			Base.Input = BaseColor;
			AddCustomInput(*Custom, TEXT("P"), *AddWorldPosition(InMaterial, X, Y - SnowPositionOffsetY));
			auto* Normal = AddNode<UMaterialExpressionPixelNormalWS>(InMaterial, X, Y - SnowNormalOffsetY);
			AddCustomInput(*Custom, TEXT("NormalWS"), *Normal);
			AddCustomInput(*Custom, WorldParameters::Snow,
				*AddCollectionParameter(InMaterial, InWorld, WorldParameters::Snow, X, Y - SnowCoverOffsetY));
			UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_BaseColor);
		}
		const auto HasTrailMask = [](const FCustomInput& InInput) { return InInput.InputName == TEXT("TrailMask"); };
		if (InTrailMask && !Custom->Inputs.ContainsByPredicate(HasTrailMask))
		{
			constexpr int32 SnowTrailMaskOffsetY = 120;
			constexpr int32 SnowTrailWindowOffsetY = 260;

			const int32 X = Custom->MaterialExpressionEditorX - SnowNodeOffsetX;
			const int32 Y = Custom->MaterialExpressionEditorY;
			AddCustomInput(*Custom, TEXT("TrailMask"),
				*AddTrailMask(InMaterial, *InTrailMask, X, Y + SnowTrailMaskOffsetY));
			AddCustomInput(*Custom, TEXT("TrailWindow"),
				*AddCollectionParameter(InMaterial, InWorld, WorldParameters::SnowTrailWindow,
					X, Y + SnowTrailWindowOffsetY));
		}
		Custom->Code = MoveTemp(Code);
		Custom->PostEditChange();
		InMaterial.PostEditChange();
		UE_LOG(LogCFGSnowSetup, Display, TEXT("%s: snow cover added"), *InMaterial.GetName());
		return true;
	}

	bool CheckSnowCompiles(UMaterial& InMaterial)
	{
		if (!CheckCompiles(InMaterial)) return false;

		const auto* Resource = InMaterial.GetMaterialResource(GMaxRHIShaderPlatform);
		if (Resource && Resource->GetGameThreadShaderMap()) return true;

		UE_LOG(LogCFGSnowSetup, Error, TEXT("%s: no compiled shader map"), *InMaterial.GetName());
		return false;
	}
}


USnowSetupCommandlet::USnowSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USnowSetupCommandlet::Main(const FString& Params)
{
	using namespace SnowSetupPrivate;

	if (!FApp::CanEverRender())
	{
		UE_LOG(LogCFGSnowSetup, Error, TEXT("Run SnowSetup with -AllowCommandletRendering to compile the materials"));
		return 1;
	}

	auto* Terrain = Load<UMaterial>(TerrainPath);
	auto* ToonProp = Load<UMaterial>(ToonPropPath);
	auto* World = Load<UMaterialParameterCollection>(WorldParameters::CollectionPath);
	if (!Terrain || !ToonProp || !World) return 1;

	UMaterial* const Materials[] = { Terrain, ToonProp };
	for (const auto* Material : Materials)
	{
		if (Material->GetEditorOnlyData()->BaseColor.Expression) continue;

		UE_LOG(LogCFGSnowSetup, Error, TEXT("%s: nothing feeds the base colour"), *Material->GetName());
		return 1;
	}

	TArray<UPackage*> Packages;
	auto bWorldChanged = AddVectors(*World, { WorldParameters::Snow, WorldParameters::SnowTrailWindow });
	bWorldChanged |= KeepReservedLast(*World);
	if (bWorldChanged) Packages.AddUnique(World->GetPackage());

	auto* TrailMask = SetUpTrailMask(Packages);
	auto* TrailUpdate = SetUpTrailUpdate(*TrailMask, Packages);
	if (SetUpSnow(*Terrain, *World, TrailMask) || bWorldChanged) Packages.AddUnique(Terrain->GetPackage());
	if (SetUpSnow(*ToonProp, *World, nullptr) || bWorldChanged) Packages.AddUnique(ToonProp->GetPackage());

	auto bOk = CheckSnowCompiles(*TrailUpdate);
	for (auto* Material : Materials) bOk &= CheckSnowCompiles(*Material);
	if (!bOk || !SavePackages(Packages)) return 1;

	UE_LOG(LogCFGSnowSetup, Display, TEXT("Snow setup done, %d package(s) saved"), Packages.Num());
	return 0;
}
