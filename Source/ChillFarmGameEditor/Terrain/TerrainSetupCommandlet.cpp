#include "TerrainSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "PuddleShader.h"
#include "SeeThroughSetup.h"
#include "SkyController.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialParameterCollection.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGTerrainSetup, Log, All);


namespace TerrainSetupPrivate
{
	using namespace MaterialSetup;

	const TCHAR* SkyCollectionPath = TEXT("/Game/ChillFarmGame/Rendering/MPC_Sky.MPC_Sky");
	const TCHAR* TerrainMaterialPath = TEXT("/Game/ChillFarmGame/World/Materials/M_Terrain.M_Terrain");
	const TCHAR* WaterMaterialPath = TEXT("/Game/ChillFarmGame/World/Materials/M_WaterSurface.M_WaterSurface");

	// The water sheet's look: M_Water's colours and motion, with the foam taken from how shallow the
	// water is over the smooth ground instead of from the tile squares, so it follows the shoreline.
	const TCHAR* WaterCode = TEXT(R"HLSL(
// Depth: water over the ground here, in levels (TileTerrain, UV1.x; below 0 under the shore). Bank:
// distance to the nearest bank in tiles (UV1.y, FTileWaterBankField). WP: world position. T: time.
const float DeepStart = 1.5;      // tiles from the bank where the deep colour starts
const float FoamDepth = 0.3;      // levels of water under which it is foam: the band the shore runs into
const float FoamBreath = 0.05;    // how much the foam line grows and shrinks over time
const float FoamWobble = 0.07;    // how wavy the line is
const float RingDepth = 0.62;     // second, broken ring a little further out
const float RingWidth = 0.05;
const float3 Shallow = float3(0.117, 0.552, 0.515);  // sRGB 96,196,190
const float3 Deep = float3(0.030, 0.216, 0.296);     // sRGB 48,128,148
const float3 Foam = float3(0.871, 0.939, 0.871);     // sRGB 240,248,240

// Slow noise in world space, in tiles, so it runs across tile and chunk borders.
float2 P = WP.xy / 100.0;
float N = sin(P.x * 2.3 + T * 0.55) * sin(P.y * 1.9 - T * 0.45)
        + 0.5 * sin((P.x + P.y) * 3.7 + T * 0.8)
        + 0.35 * sin((P.x - P.y) * 5.1 - T * 0.6);

float3 Color = Bank < DeepStart + 0.25 * N ? Shallow : Deep;
float Ring = abs(Depth - (RingDepth + 0.06 * N + 0.04 * sin(T * 0.7)));
if (Ring < RingWidth && N > 0.0) Color = lerp(Color, Foam, 0.55);
float FoamEdge = FoamDepth + FoamBreath * sin(T * 0.9 + P.x * 0.4) + FoamWobble * N;
if (Depth < FoamEdge) Color = Foam;
return Color;
)HLSL");

	UMaterial* LoadOrCreateMaterial(const TCHAR* InPath, TArray<UPackage*>& OutPackages)
	{
		if (auto* Existing = LoadObject<UMaterial>(nullptr, InPath, nullptr, LOAD_NoWarn | LOAD_Quiet)) return Existing;

		const FSoftObjectPath Path(InPath);
		UPackage* Package = CreatePackage(*Path.GetLongPackageName());
		auto* Material = NewObject<UMaterial>(Package, FName(*Path.GetAssetName()), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Material);
		OutPackages.AddUnique(Package);
		UE_LOG(LogCFGTerrainSetup, Display, TEXT("Made %s"), *Path.GetAssetName());
		return Material;
	}

	UMaterialExpression* AddMask(UMaterial& InMaterial, UMaterialExpression& InFrom, bool bInR, bool bInG, int32 InX, int32 InY)
	{
		auto* Mask = CastChecked<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionComponentMask::StaticClass(), InX, InY));
		Mask->R = bInR;
		Mask->G = bInG;
		Mask->B = false;
		Mask->A = false;
		Mask->Input.Connect(0, &InFrom);
		return Mask;
	}

	// Vertex colour -> puddles -> base colour. Everything else stays at the defaults, like M_TileColor.
	void BuildGraph(UMaterial& InMaterial, UMaterialParameterCollection& InSky, UMaterialParameterCollection& InWorld)
	{
		InMaterial.PreEditChange(nullptr);
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(&InMaterial);

		constexpr int32 X = -400;
		constexpr int32 Y = 0;

		auto* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionCustom::StaticClass(), X, Y));
		Custom->Desc = TEXT("CFG Puddles");
		Custom->Code = PuddleSetupPrivate::PuddleCode;
		Custom->OutputType = CMOT_Float3;
		Custom->Inputs.Reset();

		// The first output of the vertex colour node is its RGB.
		UMaterialExpression* Color = UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionVertexColor::StaticClass(), X - 400, Y);
		AddCustomInput(*Custom, TEXT("Base"), *Color);
		AddCustomInput(*Custom, TEXT("P"), *AddWorldPosition(InMaterial, X - 400, Y + 150));

		auto* Puddles = CastChecked<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionTextureCoordinate::StaticClass(), X - 700, Y + 270));
		Puddles->CoordinateIndex = 1;
		AddCustomInput(*Custom, TEXT("Cap"), *AddMask(InMaterial, *Puddles, true, false, X - 400, Y + 230));
		AddCustomInput(*Custom, TEXT("Edges"), *AddMask(InMaterial, *Puddles, false, true, X - 400, Y + 310));
		AddCustomInput(*Custom, WorldParameters::Puddles, *AddCollectionParameter(InMaterial, InWorld, WorldParameters::Puddles, X - 400, Y + 390));
		AddCustomInput(*Custom, WorldParameters::TileGrid, *AddCollectionParameter(InMaterial, InWorld, WorldParameters::TileGrid, X - 400, Y + 470));
		AddCustomInput(*Custom, TEXT("Sky"), *AddCollectionParameter(InMaterial, InSky, SkyParameters::HorizonColor, X - 400, Y + 550));

		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_BaseColor);

		Custom->PostEditChange();
		InMaterial.PostEditChange();
		UE_LOG(LogCFGTerrainSetup, Display, TEXT("%s: graph built"), *InMaterial.GetName());
	}

	// UV1 -> water colour and foam -> base colour.
	void BuildWaterGraph(UMaterial& InMaterial)
	{
		InMaterial.PreEditChange(nullptr);
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(&InMaterial);

		constexpr int32 X = -400;
		constexpr int32 Y = 0;

		auto* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionCustom::StaticClass(), X, Y));
		Custom->Desc = TEXT("CFG Water surface");
		Custom->Code = WaterCode;
		Custom->OutputType = CMOT_Float3;
		Custom->Inputs.Reset();

		auto* Data = CastChecked<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionTextureCoordinate::StaticClass(), X - 700, Y));
		Data->CoordinateIndex = 1;
		AddCustomInput(*Custom, TEXT("Depth"), *AddMask(InMaterial, *Data, true, false, X - 400, Y));
		AddCustomInput(*Custom, TEXT("Bank"), *AddMask(InMaterial, *Data, false, true, X - 400, Y + 80));
		AddCustomInput(*Custom, TEXT("WP"), *AddWorldPosition(InMaterial, X - 400, Y + 160));
		AddCustomInput(*Custom, TEXT("T"), *UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionTime::StaticClass(), X - 400, Y + 260));

		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_BaseColor);

		Custom->PostEditChange();
		InMaterial.PostEditChange();
		UE_LOG(LogCFGTerrainSetup, Display, TEXT("%s: graph built"), *InMaterial.GetName());
	}
}


UTerrainSetupCommandlet::UTerrainSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UTerrainSetupCommandlet::Main(const FString& Params)
{
	using namespace TerrainSetupPrivate;

	UMaterialParameterCollection* Sky = Load<UMaterialParameterCollection>(SkyCollectionPath);
	if (!Sky) return 1;

	TArray<UPackage*> Packages;
	UMaterialParameterCollection* World = LoadOrCreateCollection(WorldParameters::CollectionPath, Packages);
	bool bWorldChanged = AddVectors(*World, { WorldParameters::TileGrid, WorldParameters::Puddles });
	bWorldChanged |= SeeThroughSetup::AddParameters(*World);
	bWorldChanged |= KeepReservedLast(*World);
	if (bWorldChanged) Packages.AddUnique(World->GetPackage());

	UMaterial* Terrain = LoadOrCreateMaterial(TerrainMaterialPath, Packages);
	BuildGraph(*Terrain, *Sky, *World);
	// The rebuild dropped the see-through mask (D39); put it back.
	SeeThroughSetup::SetUpMaterial(*Terrain, *World, SeeThroughSetup::TerrainMinRise);
	Packages.AddUnique(Terrain->GetPackage());

	UMaterial* Water = LoadOrCreateMaterial(WaterMaterialPath, Packages);
	BuildWaterGraph(*Water);
	Packages.AddUnique(Water->GetPackage());

	bool bOk = CheckCompiles(*Terrain);
	bOk &= CheckCompiles(*Water);

	if (!SavePackages(Packages)) return 1;
	UE_LOG(LogCFGTerrainSetup, Display, TEXT("Terrain setup %s, %d package(s) saved"), bOk ? TEXT("done") : TEXT("finished with problems"), Packages.Num());
	return bOk ? 0 : 1;
}
