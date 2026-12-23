#include "PuddleSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "PuddleShader.h"
#include "SkyController.h"
#include "TilePuddles.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialParameterCollection.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGPuddleSetup, Log, All);


namespace PuddleSetupPrivate
{
	using namespace MaterialSetup;

	const TCHAR* SkyCollectionPath = TEXT("/Game/ChillFarmGame/Rendering/MPC_Sky.MPC_Sky");
	const TCHAR* TileMaterialPath = TEXT("/Game/ChillFarmGame/GenerationTest/Materials/M_TileColor.M_TileColor");

	// Marks the puddle node in M_TileColor, so a second run updates it instead of adding another.
	const TCHAR* PuddleNodeDescription = TEXT("CFG Puddles");

	static_assert(TilePuddles::NumCustomDataFloats == 2, "The puddle node reads capacity and dry sides only");
	static_assert(TilePuddles::NorthEdge == 1 && TilePuddles::EastEdge == 2 && TilePuddles::SouthEdge == 4 && TilePuddles::WestEdge == 8, "The puddle node's edge bits");

	// The puddles, in the shader. Value noise on a world-space lattice decides where water lies first:
	// the fuller the puddles (capacity x level), the higher the noise they cover, so they start as
	// small pools in the noise's hollows and spread. Near a dry side the noise is raised, so puddles end
	// before the grass. Base colour only, like the wet ground of M_PP_Toon: the toon bands light it.
	const TCHAR* const PuddleCode = TEXT(R"HLSL(
// Base: the tile's colour. P: world position. Cap: how much water the tile holds, Edges: its dry
// sides (N 1, E 2, S 4, W 8; north is -Y), both per-instance custom data (TilePuddles); 0 on every
// tile that holds none. Puddles.x: how full the puddles are (WeatherRules::GetPuddleLevel).
// TileGrid: xy the outer corner of tile (0, 0), z the tile size. Sky: MPC_Sky's HorizonColor.
const float CellSize = 70.0;     // cm per noise cell: pools about half a tile across
const float Coverage = 0.7;      // the noise level full puddles reach: a full road about half under water
const float Edge = 0.012;        // softness of the outline, kept hard for the toon look
const float RimWidth = 0.04;     // the band of darker wet soil around each pool
const float ShoreFade = 0.3;     // share of a tile, from a dry side, over which puddles give out

float Fill = saturate(Cap) * saturate(Puddles.x);
if (Fill <= 0.0) return Base;

float2 Q = P.xy / CellSize;
float Noise = 0.0;
float Weight = 0.7;
for (int Octave = 0; Octave < 2; ++Octave)
{
    float2 I = floor(Q);
    float2 F = Q - I;
    float2 U = F * F * (3.0 - 2.0 * F);
    float Corner[4];
    for (int C = 0; C < 4; ++C)
    {
        float2 L = I + float2(C % 2, C / 2);
        Corner[C] = frac(sin(dot(L, float2(127.1, 311.7))) * 43758.5453);
    }
    Noise += Weight * lerp(lerp(Corner[0], Corner[1], U.x), lerp(Corner[2], Corner[3], U.x), U.y);
    Q = Q * 2.13 + 31.7;
    Weight = 0.3;
}

float2 InTile = frac((P.xy - TileGrid.xy) / max(TileGrid.z, 1.0));
uint Dry = (uint)round(Edges);
float Shore = 1.0;
if (Dry & 1u) Shore = min(Shore, InTile.y);
if (Dry & 2u) Shore = min(Shore, 1.0 - InTile.x);
if (Dry & 4u) Shore = min(Shore, 1.0 - InTile.y);
if (Dry & 8u) Shore = min(Shore, InTile.x);
Noise += 1.0 - smoothstep(0.0, ShoreFade, Shore);

float Level = Fill * Coverage;
float Water = 1.0 - smoothstep(Level - Edge, Level + Edge, Noise);
float Rim = (1.0 - smoothstep(Level - Edge, Level + Edge, Noise - RimWidth)) * (1.0 - Water);

// Dark water that takes the sky's hue, whatever the hour: the toon bands bring the light.
float3 SkyHue = Sky.rgb / max(max(Sky.r, max(Sky.g, Sky.b)), 0.001);
float3 WaterColor = lerp(Base * 0.42, SkyHue * 0.3, 0.45);
#ifdef CFG_TERRAIN_PUDDLES
// The terrain's puddles mirror a painted sky: pale patches on a deeper tone, found where the mirrored view
// ray goes, so they slide over the water as the camera moves. Ripple is the tilt of the rain's waves
// (RainRippleShader.h); it bends the picture and shades the waves.
float3 View = normalize(Parameters.WorldPosition_CamRelative);
float2 Mirrored = P.xy * 0.3 + View.xy / max(-View.z, 0.25) * 900.0 + Ripple * 45.0;
float2 M = Mirrored / 62.0;
float Patch = sin(M.x + 1.3 * sin(M.y * 0.7)) + sin(M.y * 1.2 - 0.9 * sin(M.x * 0.6 + 2.0));
Patch = smoothstep(0.0, 0.25, Patch);
float3 Mirror = lerp(SkyHue * float3(0.24, 0.29, 0.36), SkyHue * 0.60, Patch);
// The flatter the view, the more sky and the less mud.
WaterColor = lerp(Base * 0.35, Mirror, 0.55 + 0.4 * pow(saturate(1.0 + View.z), 1.5));
WaterColor = lerp(WaterColor, WaterColor * 1.5 + 0.12, smoothstep(0.04, 0.26, Ripple));
WaterColor *= 1.0 - 0.45 * smoothstep(0.04, 0.26, -Ripple);
#endif
float3 Result = lerp(Base, Base * 0.72, Rim);
return lerp(Result, WaterColor, Water);
)HLSL");

	UMaterialExpressionPerInstanceCustomData* AddCustomData(UMaterial& InMaterial, int32 InIndex, int32 InX, int32 InY)
	{
		auto* Data = CastChecked<UMaterialExpressionPerInstanceCustomData>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionPerInstanceCustomData::StaticClass(), InX, InY));
		Data->DataIndex = InIndex;
		Data->ConstDefaultValue = 0.f;
		return Data;
	}

	// Builds (or updates) the puddle node between M_TileColor's colour and its base colour.
	bool SetUpPuddles(UMaterial& InMaterial, UMaterialParameterCollection& InSky, UMaterialParameterCollection& InWorld)
	{
		if (auto* Existing = FindCustom(InMaterial, PuddleNodeDescription))
		{
			if (Existing->Code == PuddleCode)
			{
				UE_LOG(LogCFGPuddleSetup, Display, TEXT("M_TileColor: puddles up to date"));
				return false;
			}
			InMaterial.PreEditChange(nullptr);
			Existing->Code = PuddleCode;
			Existing->PostEditChange();
			InMaterial.PostEditChange();
			UE_LOG(LogCFGPuddleSetup, Display, TEXT("M_TileColor: puddle code updated"));
			return true;
		}

		auto& BaseColor = InMaterial.GetEditorOnlyData()->BaseColor;
		if (!BaseColor.Expression)
		{
			UE_LOG(LogCFGPuddleSetup, Error, TEXT("M_TileColor: nothing feeds the base colour"));
			return false;
		}

		InMaterial.PreEditChange(nullptr);
		const int32 X = BaseColor.Expression->MaterialExpressionEditorX;
		const int32 Y = BaseColor.Expression->MaterialExpressionEditorY;
		auto* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionCustom::StaticClass(), X + 300, Y));
		Custom->Desc = PuddleNodeDescription;
		Custom->Code = PuddleCode;
		Custom->OutputType = CMOT_Float3;
		Custom->Inputs.Reset();

		auto& Base = Custom->Inputs.AddDefaulted_GetRef();
		Base.InputName = TEXT("Base");
		Base.Input.Connect(BaseColor.OutputIndex, BaseColor.Expression);
		AddCustomInput(*Custom, TEXT("P"), *AddWorldPosition(InMaterial, X, Y + 150));
		AddCustomInput(*Custom, TEXT("Cap"), *AddCustomData(InMaterial, 0, X, Y + 230));
		AddCustomInput(*Custom, TEXT("Edges"), *AddCustomData(InMaterial, 1, X, Y + 310));
		AddCustomInput(*Custom, WorldParameters::Puddles, *AddCollectionParameter(InMaterial, InWorld, WorldParameters::Puddles, X, Y + 390));
		AddCustomInput(*Custom, WorldParameters::TileGrid, *AddCollectionParameter(InMaterial, InWorld, WorldParameters::TileGrid, X, Y + 470));
		AddCustomInput(*Custom, TEXT("Sky"), *AddCollectionParameter(InMaterial, InSky, SkyParameters::HorizonColor, X, Y + 550));

		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_BaseColor);
		auto bNeedsRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(&InMaterial, MATUSAGE_InstancedStaticMeshes, bNeedsRecompile);

		Custom->PostEditChange();
		InMaterial.PostEditChange();
		UE_LOG(LogCFGPuddleSetup, Display, TEXT("M_TileColor: puddles added to the base colour"));
		return true;
	}
}


UPuddleSetupCommandlet::UPuddleSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UPuddleSetupCommandlet::Main(const FString& Params)
{
	using namespace PuddleSetupPrivate;

	auto* Sky = Load<UMaterialParameterCollection>(SkyCollectionPath);
	auto* TileMaterial = Load<UMaterial>(TileMaterialPath);
	if (!Sky || !TileMaterial) return 1;

	TArray<UPackage*> Packages;
	auto* World = LoadOrCreateCollection(WorldParameters::CollectionPath, Packages);
	auto bWorldChanged = AddVectors(*World, { WorldParameters::TileGrid, WorldParameters::Puddles });
	bWorldChanged |= KeepReservedLast(*World);
	if (bWorldChanged) Packages.AddUnique(World->GetPackage());

	if (SetUpPuddles(*TileMaterial, *Sky, *World) || bWorldChanged) Packages.AddUnique(TileMaterial->GetPackage());
	const auto bOk = CheckCompiles(*TileMaterial);

	if (!SavePackages(Packages)) return 1;
	UE_LOG(LogCFGPuddleSetup, Display, TEXT("Puddle setup %s, %d package(s) saved"), bOk ? TEXT("done") : TEXT("finished with problems"), Packages.Num());
	return bOk ? 0 : 1;
}
