#include "TerrainSetupCommandlet.h"

#include "GroundPaintShader.h"
#include "MaterialSetupUtils.h"
#include "PuddleShader.h"
#include "RainRippleShader.h"
#include "SeeThroughSetup.h"
#include "SkyController.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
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
// distance to the nearest bank in tiles (UV1.y, FTileWaterBankField). WP: world position. T: time. Ripple: tilt of the rain's waves.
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

// Rain ripples (RainRippleShader.h): the side of a wave that mirrors the sky turns paler, the other darker.
Color = lerp(Color, lerp(Color, Foam, 0.45), smoothstep(0.06, 0.38, Ripple));
Color *= 1.0 - 0.38 * smoothstep(0.06, 0.38, -Ripple);
return Color;
)HLSL");

	// The rain's waves on standing water, as a node of their own for the water and the puddles to shade.
	UMaterialExpressionCustom* AddRipples(UMaterial& InMaterial, UMaterialParameterCollection& InSky,
		UMaterialExpression& InPosition, float InScale, int32 InX, int32 InY)
	{
		constexpr int32 InputOffsetX = 300;
		constexpr int32 RainOffsetY = 80;
		constexpr int32 ScaleOffsetY = 160;

		auto* Ripples = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionCustom::StaticClass(), InX, InY));
		Ripples->Desc = TEXT("CFG Rain Ripples");
		Ripples->Code = RainRippleShader::RippleCode;
		Ripples->OutputType = CMOT_Float1;
		Ripples->Inputs.Reset();
		AddCustomInput(*Ripples, TEXT("P"), InPosition);
		AddCustomInput(*Ripples, TEXT("T"), *UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionTime::StaticClass(), InX - InputOffsetX, InY));
		AddCustomInput(*Ripples, SkyParameters::Rain,
			*AddCollectionParameter(InMaterial, InSky, SkyParameters::Rain, InX - InputOffsetX, InY + RainOffsetY));
		auto* Scale = CastChecked<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionConstant::StaticClass(), InX - InputOffsetX, InY + ScaleOffsetY));
		Scale->R = InScale;
		AddCustomInput(*Ripples, TEXT("Scale"), *Scale);
		Ripples->PostEditChange();
		return Ripples;
	}

	UMaterial* LoadOrCreateMaterial(const TCHAR* InPath, TArray<UPackage*>& OutPackages)
	{
		if (auto* Existing = LoadObject<UMaterial>(nullptr, InPath, nullptr, LOAD_NoWarn | LOAD_Quiet)) return Existing;

		const FSoftObjectPath Path(InPath);
		auto* Package = CreatePackage(*Path.GetLongPackageName());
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

	// DeleteAllMaterialExpressions removes from the list it walks, so about half the nodes stay.
	void ClearGraph(UMaterial& InMaterial)
	{
		while (!InMaterial.GetExpressions().IsEmpty())
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(&InMaterial, InMaterial.GetExpressions()[0]);
		}
	}

	// Vertex colour -> brush paint -> puddles -> base colour. Everything else stays at the defaults, like M_TileColor.
	void BuildGraph(UMaterial& InMaterial, UMaterialParameterCollection& InSky, UMaterialParameterCollection& InWorld)
	{
		InMaterial.PreEditChange(nullptr);
		ClearGraph(InMaterial);

		constexpr int32 X = -400;
		constexpr int32 Y = 0;
		constexpr int32 PuddleInputColumnOffsetX = 400;
		constexpr int32 TerrainWorldPositionOffsetY = 150;
		constexpr int32 PaintOffsetX = 300;
		constexpr int32 PaintOffsetY = 150;
		constexpr int32 PaintNormalOffsetX = 600;
		constexpr int32 PaintNormalOffsetY = 100;
		constexpr int32 PuddleUvOffsetX = 700;
		constexpr int32 PuddleUvOffsetY = 270;
		constexpr int32 PuddleCapacityOffsetY = 230;
		constexpr int32 PuddleEdgesOffsetY = 310;
		constexpr int32 PuddleLevelOffsetY = 390;
		constexpr int32 PuddleTileGridOffsetY = 470;
		constexpr int32 PuddleSkyColorOffsetY = 550;
		constexpr int32 PuddleRippleOffsetY = 650;
		constexpr float PuddleRippleScale = 0.6f;

		auto* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionCustom::StaticClass(), X, Y));
		Custom->Desc = TEXT("CFG Puddles");
		Custom->Code = PuddleSetupPrivate::PuddleCode;
		Custom->OutputType = CMOT_Float3;
		Custom->Inputs.Reset();

		// The first output of the vertex colour node is its RGB.
		auto* Color = UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionVertexColor::StaticClass(), X - PuddleInputColumnOffsetX, Y);
		auto* Position = AddWorldPosition(InMaterial, X - PuddleInputColumnOffsetX, Y + TerrainWorldPositionOffsetY);

		auto* Paint = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionCustom::StaticClass(), X - PaintOffsetX, Y - PaintOffsetY));
		Paint->Desc = TEXT("CFG Ground Paint");
		Paint->Code = GroundPaintCode;
		Paint->OutputType = CMOT_Float3;
		Paint->Inputs.Reset();
		AddCustomInput(*Paint, TEXT("Base"), *Color);
		AddCustomInput(*Paint, TEXT("P"), *Position);
		AddCustomInput(*Paint, TEXT("N"), *UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionVertexNormalWS::StaticClass(),
			X - PaintNormalOffsetX, Y - PaintNormalOffsetY));
		Paint->PostEditChange();

		AddCustomInput(*Custom, TEXT("Base"), *Paint);
		AddCustomInput(*Custom, TEXT("P"), *Position);

		auto* Puddles = CastChecked<UMaterialExpressionTextureCoordinate>(
			UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionTextureCoordinate::StaticClass(),
				X - PuddleUvOffsetX, Y + PuddleUvOffsetY));
		Puddles->CoordinateIndex = 1;
		AddCustomInput(*Custom, TEXT("Cap"),
			*AddMask(InMaterial, *Puddles, true, false, X - PuddleInputColumnOffsetX, Y + PuddleCapacityOffsetY));
		AddCustomInput(*Custom, TEXT("Edges"),
			*AddMask(InMaterial, *Puddles, false, true, X - PuddleInputColumnOffsetX, Y + PuddleEdgesOffsetY));
		AddCustomInput(*Custom, WorldParameters::Puddles,
			*AddCollectionParameter(InMaterial, InWorld, WorldParameters::Puddles,
				X - PuddleInputColumnOffsetX, Y + PuddleLevelOffsetY));
		AddCustomInput(*Custom, WorldParameters::TileGrid,
			*AddCollectionParameter(InMaterial, InWorld, WorldParameters::TileGrid,
				X - PuddleInputColumnOffsetX, Y + PuddleTileGridOffsetY));
		AddCustomInput(*Custom, TEXT("Sky"),
			*AddCollectionParameter(InMaterial, InSky, SkyParameters::HorizonColor,
				X - PuddleInputColumnOffsetX, Y + PuddleSkyColorOffsetY));
		AddCustomInput(*Custom, TEXT("Ripple"), *AddRipples(InMaterial, InSky, *Position, PuddleRippleScale,
			X - PuddleInputColumnOffsetX, Y + PuddleRippleOffsetY));
		// The puddle code is shared with M_TileColor, whose puddles neither mirror the sky nor ripple.
		auto& Define = Custom->AdditionalDefines.AddDefaulted_GetRef();
		Define.DefineName = TEXT("CFG_TERRAIN_PUDDLES");
		Define.DefineValue = TEXT("1");

		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_BaseColor);

		Custom->PostEditChange();
		InMaterial.PostEditChange();
		UE_LOG(LogCFGTerrainSetup, Display, TEXT("%s: graph built"), *InMaterial.GetName());
	}

	// UV1 -> water colour, foam and rain ripples -> base colour.
	void BuildWaterGraph(UMaterial& InMaterial, UMaterialParameterCollection& InSky)
	{
		InMaterial.PreEditChange(nullptr);
		ClearGraph(InMaterial);

		constexpr int32 X = -400;
		constexpr int32 Y = 0;
		constexpr int32 WaterUvOffsetX = 700;
		constexpr int32 WaterInputColumnOffsetX = 400;
		constexpr int32 WaterBankOffsetY = 80;
		constexpr int32 WaterPositionOffsetY = 160;
		constexpr int32 WaterTimeOffsetY = 260;
		constexpr int32 WaterRippleOffsetY = 340;

		auto* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionCustom::StaticClass(), X, Y));
		Custom->Desc = TEXT("CFG Water surface");
		Custom->Code = WaterCode;
		Custom->OutputType = CMOT_Float3;
		Custom->Inputs.Reset();

		auto* Data = CastChecked<UMaterialExpressionTextureCoordinate>(
			UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial,
				UMaterialExpressionTextureCoordinate::StaticClass(), X - WaterUvOffsetX, Y));
		Data->CoordinateIndex = 1;
		AddCustomInput(*Custom, TEXT("Depth"),
			*AddMask(InMaterial, *Data, true, false, X - WaterInputColumnOffsetX, Y));
		AddCustomInput(*Custom, TEXT("Bank"),
			*AddMask(InMaterial, *Data, false, true, X - WaterInputColumnOffsetX, Y + WaterBankOffsetY));
		auto* Position = AddWorldPosition(InMaterial, X - WaterInputColumnOffsetX, Y + WaterPositionOffsetY);
		AddCustomInput(*Custom, TEXT("WP"), *Position);
		AddCustomInput(*Custom, TEXT("T"), *UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionTime::StaticClass(), X - WaterInputColumnOffsetX, Y + WaterTimeOffsetY));
		AddCustomInput(*Custom, TEXT("Ripple"), *AddRipples(InMaterial, InSky, *Position, 1.f,
			X - WaterInputColumnOffsetX, Y + WaterRippleOffsetY));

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

	auto* Sky = Load<UMaterialParameterCollection>(SkyCollectionPath);
	if (!Sky) return 1;

	TArray<UPackage*> Packages;
	auto* World = LoadOrCreateCollection(WorldParameters::CollectionPath, Packages);
	auto bWorldChanged = AddVectors(*World, { WorldParameters::TileGrid, WorldParameters::Puddles });
	bWorldChanged |= SeeThroughSetup::AddParameters(*World);
	bWorldChanged |= KeepReservedLast(*World);
	if (bWorldChanged) Packages.AddUnique(World->GetPackage());

	auto* Terrain = LoadOrCreateMaterial(TerrainMaterialPath, Packages);
	BuildGraph(*Terrain, *Sky, *World);
	// The rebuild dropped the see-through mask (D39); put it back.
	SeeThroughSetup::SetUpTerrainMaterial(*Terrain, *World);
	Packages.AddUnique(Terrain->GetPackage());

	auto* Water = LoadOrCreateMaterial(WaterMaterialPath, Packages);
	BuildWaterGraph(*Water, *Sky);
	Packages.AddUnique(Water->GetPackage());

	auto bOk = CheckCompiles(*Terrain);
	bOk &= CheckCompiles(*Water);

	if (!SavePackages(Packages)) return 1;
	UE_LOG(LogCFGTerrainSetup, Display, TEXT("Terrain setup %s, %d package(s) saved"), bOk ? TEXT("done") : TEXT("finished with problems"), Packages.Num());
	return bOk ? 0 : 1;
}
