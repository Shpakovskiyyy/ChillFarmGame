#include "SnowSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "SkyController.h"
#include "SnowRules.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/TextureRenderTarget2D.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/App.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGSnowSetup, Log, All);


namespace SnowSetupPrivate
{
	using namespace MaterialSetup;
	using namespace SnowRules;

	const TCHAR* TerrainPath = TEXT("/Game/ChillFarmGame/World/Materials/M_Terrain.M_Terrain");
	const TCHAR* ToonPropPath = TEXT("/Game/ChillFarmGame/World/Materials/M_ToonProp.M_ToonProp");

	// Marks the node so a second run can update its code in place.
	const TCHAR* SnowNodeDescription = TEXT("CFG Snow Cover");
	const TCHAR* SnowNormalDescription = TEXT("CFG Snow Normal");
	const TCHAR* SnowLiftDescription = TEXT("CFG Snow Lift");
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
// Broad washes of warm and cool white. Near its edge the snow turns blue: the shaded side of its thickness.
float Wash = sin(P.x * 0.0061 + P.y * 0.0023) * sin(P.y * 0.0052 - P.x * 0.0017);
float3 SnowColor = lerp(float3(0.80, 0.87, 0.95), float3(0.90, 0.92, 0.93), smoothstep(-0.15, 0.15, Wash + (Noise - 0.5) * 0.3));
float Lip = 1.0 - smoothstep(0.05, 0.09, Amount - Threshold);
if (Amount < 0.999 || Slope > 0.05) SnowColor = lerp(SnowColor, float3(0.55, 0.67, 0.86), Lip);
)HLSL");

	// Props only, before the snow: green leaves fade to a cold, dry olive as the cover builds, so summer green
	// does not show through the snow. Wood, stone, roofs and brown grass are not green enough to change.
	const TCHAR* const WinterLeafCode = TEXT(R"HLSL(
float Greenness = (Base.g - max(Base.r, Base.b)) / max(Base.g, 0.001);
float Winter = smoothstep(0.08, 0.30, Greenness) * smoothstep(0.0, 0.6, saturate(Snow.x));
float LeafLight = dot(Base, float3(0.3, 0.59, 0.11));
Base = lerp(Base, LeafLight * float3(0.66, 0.66, 0.50), Winter * 0.8);
)HLSL");

	const TCHAR* const TerrainTrailCode = TEXT(R"HLSL(
float2 TrailUV = (P.xy - TrailWindow.xy) * TrailWindow.z + 0.5;
if (TrailWindow.w > 0.0 && all(TrailUV >= 0.0) && all(TrailUV < 1.0))
{
    float2 Mask = Texture2DSampleLevel(TrailMask, TrailMaskSampler, TrailUV, 0).rg;
    float Rim = saturate(Mask.g - Mask.r);
    // The normal shades the dent's walls (SnowNormalCode); the colour only deepens its floor.
    SnowColor = lerp(SnowColor, float3(0.96, 0.98, 1.0), Rim);
    SnowColor = lerp(SnowColor, float3(0.40, 0.53, 0.78), Mask.r);
}
)HLSL");

	// The snow's own surface, in world space: long, low drifts, and the walls and rims of the footprints from
	// the slope of the trail mask. The toon bands shade it like any other shape. The mesh has a vertex every
	// 25 cm, too few to press a print into, so prints are dented by light only.
	const TCHAR* const SnowNormalCode = TEXT(R"HLSL(
float3 N = normalize(NormalWS);
float Amount = saturate(Snow.x);
float Weight = smoothstep(0.35, 0.9, Amount) * smoothstep(0.75, 0.92, N.z);
if (Weight <= 0.0) return N;

const float SoleDepth = 9.0;   // cm a print is pressed in
const float RimHeight = 3.5;   // cm of snow pushed up around it
float2 A = P.xy * 0.0085;
float2 B = float2(P.x * 0.0047 + P.y * 0.0031, P.y * 0.0056 - P.x * 0.0022);
float2 Slope = 0.05 * float2(cos(A.x + sin(A.y * 0.7)), cos(A.y * 0.8 + sin(A.x * 0.6))) + 0.05 * cos(B.yx);

float2 TrailUV = (P.xy - TrailWindow.xy) * TrailWindow.z + 0.5;
if (TrailWindow.w > 0.0 && all(TrailUV > 0.01) && all(TrailUV < 0.99))
{
    float Width, Height;
    TrailMask.GetDimensions(Width, Height);
    float2 Step = 1.25 / float2(Width, Height);
    float4 H;
    for (int I = 0; I < 4; ++I)
    {
        float2 Side = I < 2 ? float2(1 - 2 * I, 0.0) : float2(0.0, 5 - 2 * I);
        float2 Mask = Texture2DSampleLevel(TrailMask, TrailMaskSampler, TrailUV + Side * Step, 0).rg;
        H[I] = saturate(Mask.g) * RimHeight - saturate(Mask.r) * (SoleDepth + RimHeight);
    }
    // World distance between the two samples of a pair.
    float Span = 2.0 * Step.x / TrailWindow.z;
    Slope += float2(H.x - H.y, H.z - H.w) / Span;
}
return normalize(N + float3(-Slope, 0.0) * Weight);
)HLSL");

	// Snow lies on the ground, not in its paint: flat ground rises with the cover, so feet, fences and stones
	// stand in it. Low enough to leave planted seeds showing.
	const TCHAR* const SnowLiftCode = TEXT(R"HLSL(
const float Depth = 4.0;   // cm at full cover; a planted seed is 6 cm tall
return float3(0.0, 0.0, Depth * smoothstep(0.1, 1.0, saturate(Snow.x)) * smoothstep(0.7, 0.95, normalize(NormalWS).z));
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

	// The ground's snow bends the pixel normal (SnowNormalCode), so there the slope is read off the mesh.
	UMaterialExpression* AddNormal(UMaterial& InMaterial, bool bInVertex, int32 InX, int32 InY)
	{
		if (bInVertex) return AddNode<UMaterialExpressionVertexNormalWS>(InMaterial, InX, InY);
		return AddNode<UMaterialExpressionPixelNormalWS>(InMaterial, InX, InY);
	}

	// The ground only: the snow's normal and its thickness. True when it changed.
	bool SetUpSnowShape(UMaterial& InMaterial, UMaterialParameterCollection& InWorld, UTextureRenderTarget2D& InTrailMask)
	{
		constexpr int32 NodeX = -100;
		constexpr int32 InputX = -500;
		constexpr int32 NormalY = 900;
		constexpr int32 LiftY = 1500;
		constexpr int32 InputSpacingY = 110;

		auto* Cover = FindCustom(InMaterial, SnowNodeDescription);
		auto* Shape = FindCustom(InMaterial, SnowNormalDescription);
		auto* Lift = FindCustom(InMaterial, SnowLiftDescription);
		if (Shape && Lift && Shape->Code == SnowNormalCode && Lift->Code == SnowLiftCode) return false;

		InMaterial.PreEditChange(nullptr);
		// An older snow cover still reads the pixel normal, which may not feed itself.
		for (auto& Input : Cover->Inputs)
		{
			if (Input.InputName != TEXT("NormalWS") || !Cast<UMaterialExpressionPixelNormalWS>(Input.Input.Expression)) continue;
			Input.Input.Connect(0, AddNormal(InMaterial, true, InputX, NormalY - InputSpacingY));
		}
		const auto MakeNode = [&InMaterial, &InWorld](const TCHAR* InDescription, int32 InY)
		{
			auto* Custom = AddNode<UMaterialExpressionCustom>(InMaterial, NodeX, InY);
			Custom->Desc = InDescription;
			Custom->OutputType = CMOT_Float3;
			Custom->Inputs.Reset();
			AddCustomInput(*Custom, TEXT("NormalWS"), *AddNormal(InMaterial, true, InputX, InY));
			AddCustomInput(*Custom, WorldParameters::Snow,
				*AddCollectionParameter(InMaterial, InWorld, WorldParameters::Snow, InputX, InY + InputSpacingY));
			return Custom;
		};
		if (!Shape)
		{
			Shape = MakeNode(SnowNormalDescription, NormalY);
			AddCustomInput(*Shape, TEXT("P"), *AddWorldPosition(InMaterial, InputX, NormalY + 2 * InputSpacingY));
			AddCustomInput(*Shape, TEXT("TrailMask"), *AddTrailMask(InMaterial, InTrailMask, InputX, NormalY + 3 * InputSpacingY));
			AddCustomInput(*Shape, TEXT("TrailWindow"), *AddCollectionParameter(InMaterial, InWorld,
				WorldParameters::SnowTrailWindow, InputX, NormalY + 4 * InputSpacingY));
			UMaterialEditingLibrary::ConnectMaterialProperty(Shape, TEXT(""), MP_Normal);
		}
		if (!Lift)
		{
			Lift = MakeNode(SnowLiftDescription, LiftY);
			UMaterialEditingLibrary::ConnectMaterialProperty(Lift, TEXT(""), MP_WorldPositionOffset);
		}
		InMaterial.bTangentSpaceNormal = false;
		Shape->Code = SnowNormalCode;
		Lift->Code = SnowLiftCode;
		Shape->PostEditChange();
		Lift->PostEditChange();
		InMaterial.PostEditChange();
		UE_LOG(LogCFGSnowSetup, Display, TEXT("%s: snow normal and thickness added"), *InMaterial.GetName());
		return true;
	}

	// Wrap the existing base colour so puddles remain under the snow. Sway and see-through use
	// separate material inputs.
	bool SetUpSnow(UMaterial& InMaterial, UMaterialParameterCollection& InWorld, UTextureRenderTarget2D* InTrailMask)
	{
		FString Code(InTrailMask ? TEXT("") : WinterLeafCode);
		Code += SnowCode;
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
			auto* Normal = AddNormal(InMaterial, InTrailMask != nullptr, X, Y - SnowNormalOffsetY);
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
	auto bTerrainChanged = SetUpSnow(*Terrain, *World, TrailMask);
	bTerrainChanged |= SetUpSnowShape(*Terrain, *World, *TrailMask);
	if (bTerrainChanged || bWorldChanged) Packages.AddUnique(Terrain->GetPackage());
	if (SetUpSnow(*ToonProp, *World, nullptr) || bWorldChanged) Packages.AddUnique(ToonProp->GetPackage());

	auto bOk = CheckHasShaders(*TrailUpdate);
	for (auto* Material : Materials) bOk &= CheckHasShaders(*Material);
	if (!bOk || !SavePackages(Packages)) return 1;

	UE_LOG(LogCFGSnowSetup, Display, TEXT("Snow setup done, %d package(s) saved"), Packages.Num());
	return 0;
}
