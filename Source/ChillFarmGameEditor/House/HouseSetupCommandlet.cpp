#include "HouseSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "WalkInHouse.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"


namespace HouseSetupPrivate
{
	// Even noise per pixel. The shadow map runs it too, so the shadow thins out along with the wall.
	const TCHAR* const FadeCode = TEXT(R"HLSL(
float Noise = frac(52.9829189 * frac(dot(floor(Parameters.SvPosition.xy), float2(0.06711056, 0.00583715))));
return Noise < Shown ? 1.0 : 0.0;
)HLSL");

	UMaterial* LoadOrCreateFade()
	{
		if (auto* Existing = LoadObject<UMaterial>(nullptr, WalkInHouse::FadeMaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet)) return Existing;

		const FSoftObjectPath Path(WalkInHouse::FadeMaterialPath);
		auto* Package = CreatePackage(*Path.GetLongPackageName());
		auto* Material = NewObject<UMaterial>(Package, FName(*Path.GetAssetName()), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Material);
		return Material;
	}

	template <typename T>
	T* AddFadeNode(UMaterial& InMaterial, int32 InX, int32 InY)
	{
		return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, T::StaticClass(), InX, InY));
	}

	void BuildFade(UMaterial& InMaterial)
	{
		InMaterial.PreEditChange(nullptr);
		// DeleteAllMaterialExpressions leaves some nodes behind.
		while (!InMaterial.GetExpressions().IsEmpty()) UMaterialEditingLibrary::DeleteMaterialExpression(&InMaterial, InMaterial.GetExpressions()[0]);
		InMaterial.BlendMode = BLEND_Masked;

		auto* Color = AddFadeNode<UMaterialExpressionVectorParameter>(InMaterial, -500, 0);
		Color->ParameterName = WalkInHouse::ColorParameter;
		Color->DefaultValue = FLinearColor::White;
		UMaterialEditingLibrary::ConnectMaterialProperty(Color, TEXT(""), MP_BaseColor);

		auto* Rough = AddFadeNode<UMaterialExpressionConstant>(InMaterial, -500, 200);
		Rough->R = 1.f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);

		auto* Shown = AddFadeNode<UMaterialExpressionScalarParameter>(InMaterial, -800, 350);
		Shown->ParameterName = WalkInHouse::ShownParameter;
		Shown->DefaultValue = 1.f;
		auto* Fade = AddFadeNode<UMaterialExpressionCustom>(InMaterial, -500, 350);
		Fade->Description = TEXT("CFG House Fade");
		Fade->Code = FadeCode;
		Fade->OutputType = CMOT_Float1;
		Fade->Inputs.Reset();
		MaterialSetup::AddCustomInput(*Fade, WalkInHouse::ShownParameter, *Shown);
		UMaterialEditingLibrary::ConnectMaterialProperty(Fade, TEXT(""), MP_OpacityMask);
		InMaterial.PostEditChange();
	}
}


UHouseSetupCommandlet::UHouseSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UHouseSetupCommandlet::Main(const FString& Params)
{
	using namespace HouseSetupPrivate;

	auto* Material = LoadOrCreateFade();
	BuildFade(*Material);
	if (!MaterialSetup::CheckCompiles(*Material)) return 1;
	TArray<UPackage*> Packages = { Material->GetPackage() };
	return MaterialSetup::SavePackages(Packages) ? 0 : 1;
}
