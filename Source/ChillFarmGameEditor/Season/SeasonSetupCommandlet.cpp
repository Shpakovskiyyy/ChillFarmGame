#include "SeasonSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "SkyController.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGSeasonSetup, Log, All);


namespace SeasonSetupPrivate
{
	using namespace MaterialSetup;

	const TCHAR* TerrainMaterialPath = TEXT("/Game/ChillFarmGame/World/Materials/M_Terrain.M_Terrain");
	const TCHAR* PropMaterialPath = TEXT("/Game/ChillFarmGame/World/Materials/M_ToonProp.M_ToonProp");

	// Marks the node so a second run can update its code in place.
	const TCHAR* SeasonNodeDescription = TEXT("CFG Season Colour");
	// The node SnowSetup makes: the season goes under it.
	const TCHAR* SnowCoverDescription = TEXT("CFG Snow Cover");

	// On material instances. x how much of the season shows, y 1 to turn like grass instead of like leaves.
	const FName SeasonTintName(TEXT("SeasonTint"));

	// Season.rgb has luminance 1 by the same weights (SeasonColors::GetLuminance), so the painted light and shade stay. Only green turns: not bark, soil, flowers or water.
	const TCHAR* const SharedCode = TEXT(R"HLSL(
if (Season.w <= 0.0) return Base;
float Green = smoothstep(0.0, 0.25, (Base.g - max(Base.r, Base.b)) / max(Base.g, 0.0001));
float Luminance = dot(Base, float3(0.2126, 0.7152, 0.0722));
return lerp(Base, Season.rgb * Luminance, saturate(Season.w * Green));
)HLSL");
	const TCHAR* const TerrainSeasonCode = TEXT("float4 Season = SeasonGrass;");
	const TCHAR* const PropSeasonCode = TEXT(R"HLSL(
// What does not sway is no plant.
if (Response <= 0.0) return Base;
float4 Season = Tint.y > 0.5 ? SeasonGrass : SeasonLeaves;
Season.w *= saturate(Tint.x);
)HLSL");

	const TCHAR* const PlantFolders[] = { TEXT("/Game/ChillFarmGame/World/Trees/"), TEXT("/Game/ChillFarmGame/World/Bushes/") };

	// Green all year.
	const TCHAR* const Evergreens[] = {
		TEXT("MI_JoshuaTree"), TEXT("MI_Juniper"), TEXT("MI_MaritimePine"), TEXT("MI_MountainPine"),
		TEXT("MI_OliveTree"), TEXT("MI_PineUmbrella01"), TEXT("MI_PineUmbrella02"), TEXT("MI_PineUmbrella03"), TEXT("MI_PineUmbrellaA"),
		TEXT("MI_PineYoung"), TEXT("MI_ScotsPine"), TEXT("MI_SnowSpruce"), TEXT("MI_Spruce"), TEXT("MI_SpruceYoung"),
		TEXT("MI_Krummholz"), TEXT("MI_Cactus01"), TEXT("MI_Cactus02"), TEXT("MI_Succulent01")
	};

	const TCHAR* const GroundFolder = TEXT("/Game/ChillFarmGame/World/Ground/");

	// Crops bend in the wind like leaves, but have their own seasons. An import keeps the tint of an instance that exists.
	const TCHAR* const CropFolder = TEXT("/Game/ChillFarmGame/Crops/");
	const TCHAR* const CropMaterials[] = {
		TEXT("MI_Seeds"), TEXT("MI_Carrot"), TEXT("MI_Potato"), TEXT("MI_Pea"), TEXT("MI_Cabbage"), TEXT("MI_Tomato"), TEXT("MI_Corn"),
		TEXT("MI_Bean"), TEXT("MI_Pumpkin"), TEXT("MI_Kale"), TEXT("MI_Leek"), TEXT("MI_Wheat"),
		TEXT("MI_GiantCarrot"), TEXT("MI_GiantTomato"), TEXT("MI_GiantPumpkin"), TEXT("MI_GiantKale")
	};

	// Turn with the grass around them.
	const TCHAR* const Grasses[] = {
		TEXT("MI_GrassMeadow01"), TEXT("MI_GrassMeadow02"), TEXT("MI_GrassMeadow03"), TEXT("MI_GrassMeadow04"),
		TEXT("MI_GrassDry01"), TEXT("MI_GrassDry02"), TEXT("MI_GrassDry03"), TEXT("MI_GrassDry04"),
		TEXT("MI_Flowers01"), TEXT("MI_Flowers02"), TEXT("MI_Flowers03"), TEXT("MI_Flowers04"),
		TEXT("MI_Reeds01"), TEXT("MI_Reeds02"), TEXT("MI_Reeds03")
	};

	template <typename T>
	T* AddSeasonNode(UMaterial& InMaterial, int32 InX, int32 InY)
	{
		return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, T::StaticClass(), InX, InY));
	}

	// Puts the season between the painted colour and the snow, or the base colour when there is no snow yet.
	bool SetUpSeason(UMaterial& InMaterial, UMaterialParameterCollection& InWorld, bool bInProp)
	{
		const auto Code = FString(bInProp ? PropSeasonCode : TerrainSeasonCode) + SharedCode;
		auto* Custom = FindCustom(InMaterial, SeasonNodeDescription);
		if (Custom && Custom->Code == Code) return false;

		InMaterial.PreEditChange(nullptr);
		if (!Custom)
		{
			// RGBA of a vector parameter; pin 0 is RGB only.
			constexpr int32 RgbaPin = 5;
			constexpr int32 InputOffsetX = 350;
			constexpr int32 RowHeight = 110;

			auto* Snow = FindCustom(InMaterial, SnowCoverDescription);
			auto* SnowBase = Snow ? Snow->Inputs.FindByPredicate([](const FCustomInput& InInput) { return InInput.InputName == TEXT("Base"); }) : nullptr;
			const FExpressionInput Painted = SnowBase ? SnowBase->Input : FExpressionInput(InMaterial.GetEditorOnlyData()->BaseColor);

			const int32 X = Painted.Expression->MaterialExpressionEditorX;
			int32 Y = Painted.Expression->MaterialExpressionEditorY + 5 * RowHeight;
			Custom = AddSeasonNode<UMaterialExpressionCustom>(InMaterial, X + InputOffsetX, Y);
			Custom->Desc = SeasonNodeDescription;
			Custom->OutputType = CMOT_Float3;
			Custom->Inputs.Reset();
			auto& Base = Custom->Inputs.AddDefaulted_GetRef();
			Base.InputName = TEXT("Base");
			Base.Input = Painted;
			AddCustomInput(*Custom, WorldParameters::SeasonGrass, *AddCollectionParameter(InMaterial, InWorld, WorldParameters::SeasonGrass, X, Y += RowHeight));
			if (bInProp)
			{
				AddCustomInput(*Custom, WorldParameters::SeasonLeaves, *AddCollectionParameter(InMaterial, InWorld, WorldParameters::SeasonLeaves, X, Y += RowHeight));
				auto* Response = AddSeasonNode<UMaterialExpressionPerInstanceCustomData>(InMaterial, X, Y += RowHeight);
				Response->DataIndex = 0;
				Response->ConstDefaultValue = 0.f;
				// Read per vertex and handed on, as SeeThroughSetup does: the pixel shader cannot always read it.
				auto* Interpolator = AddSeasonNode<UMaterialExpressionVertexInterpolator>(InMaterial, X + InputOffsetX / 2, Y);
				Interpolator->Input.Connect(0, Response);
				AddCustomInput(*Custom, TEXT("Response"), *Interpolator);
				auto* Tint = AddSeasonNode<UMaterialExpressionVectorParameter>(InMaterial, X, Y += RowHeight);
				Tint->ParameterName = SeasonTintName;
				Tint->DefaultValue = FLinearColor(1.f, 0.f, 0.f, 0.f);
				AddCustomInput(*Custom, TEXT("Tint"), *Tint, RgbaPin);
			}

			if (SnowBase)
			{
				SnowBase->Input = FExpressionInput();
				SnowBase->Input.Connect(0, Custom);
			}
			else UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_BaseColor);
		}
		Custom->Code = Code;
		Custom->PostEditChange();
		InMaterial.PostEditChange();
		UE_LOG(LogCFGSeasonSetup, Display, TEXT("%s: season colour added"), *InMaterial.GetName());
		return true;
	}

	bool SetTint(const FString& InPath, const FLinearColor& InTint, TArray<UPackage*>& OutPackages)
	{
		const auto Object = InPath + TEXT(".") + FPackageName::GetShortName(InPath);
		auto* Instance = LoadObject<UMaterialInstanceConstant>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Instance) return false;

		const auto Now = UMaterialEditingLibrary::GetMaterialInstanceVectorParameterValue(Instance, SeasonTintName);
		if (Now.Equals(InTint)) return true;
		Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(SeasonTintName), InTint);
		Instance->PostEditChange();
		OutPackages.AddUnique(Instance->GetPackage());
		return true;
	}

	void SetUpInstances(TArray<UPackage*>& OutPackages)
	{
		for (const auto* Name : Evergreens)
		{
			auto bFound = false;
			for (const auto* Folder : PlantFolders) bFound |= SetTint(FString(Folder) + Name, FLinearColor::Transparent, OutPackages);
			if (!bFound) UE_LOG(LogCFGSeasonSetup, Warning, TEXT("No %s: it would turn with the season"), Name);
		}
		for (const auto* Name : CropMaterials)
		{
			if (SetTint(FString(CropFolder) + Name, FLinearColor::Transparent, OutPackages)) continue;
			UE_LOG(LogCFGSeasonSetup, Warning, TEXT("No %s: it would turn with the season"), Name);
		}
		for (const auto* Name : Grasses)
		{
			if (SetTint(FString(GroundFolder) + Name, FLinearColor(1.f, 1.f, 0.f, 0.f), OutPackages)) continue;
			UE_LOG(LogCFGSeasonSetup, Warning, TEXT("No %s: it would turn like leaves"), Name);
		}
	}
}


USeasonSetupCommandlet::USeasonSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USeasonSetupCommandlet::Main(const FString& Params)
{
	using namespace SeasonSetupPrivate;

	if (!FApp::CanEverRender())
	{
		UE_LOG(LogCFGSeasonSetup, Error, TEXT("Run SeasonSetup with -AllowCommandletRendering to compile the materials"));
		return 1;
	}

	auto* Terrain = Load<UMaterial>(TerrainMaterialPath);
	auto* Prop = Load<UMaterial>(PropMaterialPath);
	auto* World = Load<UMaterialParameterCollection>(WorldParameters::CollectionPath);
	if (!Terrain || !Prop || !World) return 1;
	for (const auto* Material : { Terrain, Prop })
	{
		if (Material->GetEditorOnlyData()->BaseColor.Expression) continue;
		UE_LOG(LogCFGSeasonSetup, Error, TEXT("%s: nothing feeds the base colour"), *Material->GetName());
		return 1;
	}

	TArray<UPackage*> Packages;
	auto bWorldChanged = AddVectors(*World, { WorldParameters::SeasonGrass, WorldParameters::SeasonLeaves });
	bWorldChanged |= KeepReservedLast(*World);
	if (bWorldChanged) Packages.AddUnique(World->GetPackage());
	if (SetUpSeason(*Terrain, *World, false) || bWorldChanged) Packages.AddUnique(Terrain->GetPackage());
	if (SetUpSeason(*Prop, *World, true) || bWorldChanged) Packages.AddUnique(Prop->GetPackage());

	auto bOk = CheckCompiles(*Terrain);
	bOk &= CheckCompiles(*Prop);
	if (!bOk) return 1;

	SetUpInstances(Packages);
	if (!SavePackages(Packages)) return 1;
	UE_LOG(LogCFGSeasonSetup, Display, TEXT("Season setup done, %d package(s) saved"), Packages.Num());
	return 0;
}
