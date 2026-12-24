#include "MoodSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "SkyController.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionVectorParameter.h"


namespace MoodSetupPrivate
{
	const TCHAR* GlowPath = TEXT("/Game/ChillFarmGame/Rendering/M_MoodGlow.M_MoodGlow");

	// Aurora: x strength, y seconds. Rainbow: xyz towards the sun, w strength. North is -Y.
	const TCHAR* const SkyLightsCode = TEXT(R"HLSL(
float3 D = -normalize(ToCamera);
float3 Light = 0.0;

if (Aurora.x > 0.0 && D.z > 0.0)
{
    float T = Aurora.y;
    float Az = atan2(D.x, -D.y);
    float El = asin(saturate(D.z));
    float Side = 1.0 - smoothstep(0.6, 1.3, abs(Az));
    for (int I = 0; I < 2; ++I)
    {
        // The lower edge of a curtain wanders, and its light stands in soft rays.
        float Foot = 0.16 + 0.17 * I + 0.05 * sin(Az * 3.1 + T * 0.05 + I * 2.0) + 0.025 * sin(Az * 7.3 - T * 0.08 + I);
        float Up = (El - Foot) / 0.32;
        if (Up <= 0.0) continue;
        float Rays = 0.65 + 0.35 * sin(Az * 34.0 + 3.0 * sin(Az * 5.0 + T * 0.11) + I * 1.7);
        float Glow = smoothstep(0.0, 0.12, Up) * exp(-3.0 * Up) * Rays;
        float3 Color = lerp(float3(0.12, 0.85, 0.42), float3(0.45, 0.2, 0.75), saturate(Up * 1.3));
        Light += Color * Glow * (0.6 - 0.2 * I);
    }
    Light *= Side * Aurora.x;
}

if (Rainbow.w > 0.0 && D.z > 0.0)
{
    // A bow stands 42 degrees around the point opposite the sun: red outside, violet inside.
    float Angle = degrees(acos(clamp(dot(D, -normalize(Rainbow.xyz)), -1.0, 1.0)));
    float Band = (Angle - 39.0) / 4.0;
    if (Band > 0.0 && Band < 1.0)
    {
        float3 Color = saturate(1.5 - abs(4.0 * Band - float3(3.0, 2.0, 1.0)));
        Color.r += 0.35 * (1.0 - smoothstep(0.0, 0.25, Band));
        float Edge = smoothstep(0.0, 0.2, Band) * (1.0 - smoothstep(0.8, 1.0, Band));
        Light += Color * Edge * smoothstep(0.0, 0.12, D.z) * 0.3 * Rainbow.w;
    }
}
return Light;
)HLSL");

	UMaterial* LoadOrCreateMaterial(const TCHAR* InPath)
	{
		if (auto* Existing = LoadObject<UMaterial>(nullptr, InPath, nullptr, LOAD_NoWarn | LOAD_Quiet)) return Existing;

		const FSoftObjectPath Path(InPath);
		auto* Package = CreatePackage(*Path.GetLongPackageName());
		auto* Material = NewObject<UMaterial>(Package, FName(*Path.GetAssetName()), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Material);
		return Material;
	}

	// DeleteAllMaterialExpressions leaves some nodes behind.
	void ClearGraph(UMaterial& InMaterial)
	{
		while (!InMaterial.GetExpressions().IsEmpty())
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(&InMaterial, InMaterial.GetExpressions()[0]);
		}
	}

	template <typename T>
	T* AddNode(UMaterial& InMaterial, int32 InX, int32 InY)
	{
		return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, T::StaticClass(), InX, InY));
	}

	void BuildSkyLights(UMaterial& InMaterial)
	{
		// Vector parameters output RGB on pin 0. The strengths need the RGBA pin.
		constexpr int32 RgbaOutput = 5;

		InMaterial.PreEditChange(nullptr);
		ClearGraph(InMaterial);
		InMaterial.BlendMode = BLEND_Additive;
		InMaterial.SetShadingModel(MSM_Unlit);
		// Seen from inside the dome.
		InMaterial.TwoSided = true;
		// At the dome's distance the height fog would hide everything.
		InMaterial.bUseTranslucencyVertexFog = false;

		auto* Custom = AddNode<UMaterialExpressionCustom>(InMaterial, -500, 0);
		Custom->Code = SkyLightsCode;
		Custom->OutputType = CMOT_Float3;
		Custom->Inputs.Reset();
		MaterialSetup::AddCustomInput(*Custom, TEXT("ToCamera"), *AddNode<UMaterialExpressionCameraVectorWS>(InMaterial, -800, -150));
		int32 Y = 0;
		for (const auto Name : { SkyLightParameters::Aurora, SkyLightParameters::Rainbow })
		{
			auto* Parameter = AddNode<UMaterialExpressionVectorParameter>(InMaterial, -800, Y);
			Parameter->ParameterName = Name;
			Parameter->DefaultValue = FLinearColor::Transparent;
			MaterialSetup::AddCustomInput(*Custom, Name, *Parameter, RgbaOutput);
			Y += 200;
		}

		auto* Exposed = AddNode<UMaterialExpressionEyeAdaptationInverse>(InMaterial, -200, 0);
		Exposed->LightValueInput.Connect(0, Custom);
		UMaterialEditingLibrary::ConnectMaterialProperty(Exposed, TEXT(""), MP_EmissiveColor);
		InMaterial.PostEditChange();
	}

	void BuildGlow(UMaterial& InMaterial)
	{
		InMaterial.PreEditChange(nullptr);
		ClearGraph(InMaterial);
		InMaterial.BlendMode = BLEND_Opaque;
		InMaterial.SetShadingModel(MSM_Unlit);
		bool bNeedsRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(&InMaterial, MATUSAGE_InstancedStaticMeshes, bNeedsRecompile);

		auto* Color = CastChecked<UMaterialExpressionConstant3Vector>(
			UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionConstant3Vector::StaticClass(), -400, 0));
		Color->Constant = FLinearColor(1.6f, 1.35f, 0.3f);

		// The colour is meant as seen: undo the sky's exposure, which changes through the day.
		auto* Exposed = CastChecked<UMaterialExpressionEyeAdaptationInverse>(
			UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionEyeAdaptationInverse::StaticClass(), -200, 0));
		Exposed->LightValueInput.Connect(0, Color);
		UMaterialEditingLibrary::ConnectMaterialProperty(Exposed, TEXT(""), MP_EmissiveColor);
		InMaterial.PostEditChange();
	}
}


UMoodSetupCommandlet::UMoodSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UMoodSetupCommandlet::Main(const FString& Params)
{
	using namespace MoodSetupPrivate;

	auto* Glow = LoadOrCreateMaterial(GlowPath);
	BuildGlow(*Glow);
	auto* SkyLights = LoadOrCreateMaterial(SkyLightParameters::MaterialPath);
	BuildSkyLights(*SkyLights);

	auto bCompiles = MaterialSetup::CheckCompiles(*Glow);
	bCompiles &= MaterialSetup::CheckCompiles(*SkyLights);
	TArray<UPackage*> Packages = { Glow->GetPackage(), SkyLights->GetPackage() };
	if (!MaterialSetup::SavePackages(Packages)) return 1;
	return bCompiles ? 0 : 1;
}
