#include "SkySetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "SkyShader.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTruncateLWC.h"
#include "Misc/App.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGSkySetup, Log, All);


namespace SkySetupPrivate
{
	using namespace MaterialSetup;

	const TCHAR* DomePath = TEXT("/Game/ChillFarmGame/Rendering/M_SkyDome.M_SkyDome");
	const TCHAR* ToonPath = TEXT("/Game/ChillFarmGame/Rendering/M_PP_Toon.M_PP_Toon");
	const FName CameraInput(TEXT("Cam"));

	void AddCameraPosition(UMaterial& InMaterial, UMaterialExpressionCustom& InCustom)
	{
		constexpr int32 CameraOffsetX = 600;
		constexpr int32 TruncateOffsetX = 300;
		constexpr int32 CameraOffsetY = 560;

		const int32 X = InCustom.MaterialExpressionEditorX;
		const int32 Y = InCustom.MaterialExpressionEditorY + CameraOffsetY;
		auto* Camera = UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionCameraPositionWS::StaticClass(), X - CameraOffsetX, Y);
		// Plain floats, like the world position the node already takes.
		auto* Truncate = UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionTruncateLWC::StaticClass(), X - TruncateOffsetX, Y);
		UMaterialEditingLibrary::ConnectMaterialExpressions(Camera, TEXT(""), Truncate, TEXT(""));
		AddCustomInput(InCustom, CameraInput, *Truncate);
	}

	// The node that draws the material is the one on its emissive colour: older versions may still lie around
	// unconnected.
	bool SetCode(UMaterial& InMaterial, const TCHAR* InCode, bool bInNeedsCamera, TArray<UPackage*>& OutPackages)
	{
		auto* Custom = Cast<UMaterialExpressionCustom>(InMaterial.GetEditorOnlyData()->EmissiveColor.Expression);
		if (!Custom)
		{
			UE_LOG(LogCFGSkySetup, Error, TEXT("%s: no Custom node on the emissive colour"), *InMaterial.GetName());
			return false;
		}

		const auto bAddCamera = bInNeedsCamera && !Custom->Inputs.ContainsByPredicate(
			[](const FCustomInput& InInput) { return InInput.InputName == CameraInput; });
		if (!bAddCamera && Custom->Code == InCode) return true;

		InMaterial.PreEditChange(nullptr);
		if (bAddCamera) AddCameraPosition(InMaterial, *Custom);
		Custom->Code = InCode;
		Custom->PostEditChange();
		InMaterial.PostEditChange();
		OutPackages.AddUnique(InMaterial.GetPackage());
		UE_LOG(LogCFGSkySetup, Display, TEXT("%s: code updated"), *InMaterial.GetName());
		return true;
	}
}


USkySetupCommandlet::USkySetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USkySetupCommandlet::Main(const FString& Params)
{
	using namespace SkySetupPrivate;

	if (!FApp::CanEverRender())
	{
		UE_LOG(LogCFGSkySetup, Error, TEXT("Run SkySetup with -AllowCommandletRendering to compile the materials"));
		return 1;
	}

	auto* Dome = Load<UMaterial>(DomePath);
	auto* Toon = Load<UMaterial>(ToonPath);
	if (!Dome || !Toon) return 1;

	TArray<UPackage*> Packages;
	if (!SetCode(*Dome, SkyShader::DomeCode, false, Packages)) return 1;
	if (!SetCode(*Toon, SkyShader::ToonCode, true, Packages)) return 1;

	// Nothing is saved unless both compile.
	auto bOk = CheckHasShaders(*Dome);
	bOk &= CheckHasShaders(*Toon);
	if (!bOk || !SavePackages(Packages)) return 1;

	UE_LOG(LogCFGSkySetup, Display, TEXT("Sky setup done, %d package(s) saved"), Packages.Num());
	return 0;
}
