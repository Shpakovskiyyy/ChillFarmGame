#include "WindSetupCommandlet.h"

#include "DecorationSet.h"
#include "ResourceType.h"
#include "SkyController.h"
#include "WindRules.h"
#include "MaterialSetupUtils.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionBounds.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionObjectLocalBounds.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTruncateLWC.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGWindSetup, Log, All);


namespace WindSetupPrivate
{
	using namespace MaterialSetup;

	const TCHAR* SkyCollectionPath = TEXT("/Game/ChillFarmGame/Rendering/MPC_Sky.MPC_Sky");
	const TCHAR* SkyDomePath = TEXT("/Game/ChillFarmGame/Rendering/M_SkyDome.M_SkyDome");
	const TCHAR* ToonPostPath = TEXT("/Game/ChillFarmGame/Rendering/M_PP_Toon.M_PP_Toon");
	const TCHAR* ToonPropPath = TEXT("/Game/ChillFarmGame/World/Materials/M_ToonProp.M_ToonProp");
	const TCHAR* DecorationSetPath = TEXT("/Game/ChillFarmGame/GenerationTest/DA_DecorationSet.DA_DecorationSet");
	const TCHAR* ResourceFolder = TEXT("/Game/ChillFarmGame/GenerationTest/Resources/");

	// Marks the sway node in M_ToonProp, so a second run updates it instead of adding another.
	const TCHAR* SwayNodeDescription = TEXT("CFG Wind Sway");

	// The material's WPO limit in cm, also used to grow the render bounds.
	constexpr float MaxSwayDisplacement = 80.f;

	// Marks M_PP_Toon's splashes as kept to the ground (SetUpSplashGround).
	const TCHAR* SplashGroundMarker = TEXT("OnGround");

	// The old splash line in M_PP_Toon, and what replaces it: splashes only where the pixel lies on a
	// flat tile top (Origin.Z + L * LevelHeight, MPC_World's Ground), within a few cm for depth error.
	const TCHAR* OldSplashLine = TEXT("float Splash = SplashRing * (1.0 - SplashPhase) * SplashHere * FacingUp * (1.0 - smoothstep(SplashFadeStart, SplashFadeEnd, Depth));");
	const TCHAR* NewSplashLines = TEXT(R"HLSL(// Only on the ground: flat tile tops lie on whole levels above the grid's origin (MPC_World's Ground),
    // so a pixel a few cm off every level is a bed, a crate or a canopy, where no water would gather.
    float LevelOffset = frac((WorldPos.z - Ground.x) / max(Ground.y, 1.0)) * max(Ground.y, 1.0);
    float OnGround = Ground.y > 0.0 ? 1.0 - smoothstep(2.0, 5.0, min(LevelOffset, Ground.y - LevelOffset)) : 1.0;
    float Splash = SplashRing * (1.0 - SplashPhase) * SplashHere * FacingUp * OnGround * (1.0 - smoothstep(SplashFadeStart, SplashFadeEnd, Depth));)HLSL");

	// The starter data's responses: grass moves most, trees a little, stones not at all.
	const TPair<const TCHAR*, float> ResourceResponses[] = {
		{ TEXT("DA_Resource_Oak"), 0.25f },
		{ TEXT("DA_Resource_Pine"), 0.18f },
		{ TEXT("DA_Resource_Bush"), 0.45f },
		{ TEXT("DA_Resource_Rock"), 0.f },
	};
	const TPair<const TCHAR*, float> DecorationResponses[] = {
		{ TEXT("GrassMeadow"), 1.f },
		{ TEXT("GrassDry"), 0.85f },
		{ TEXT("Flowers"), 0.8f },
		{ TEXT("Reeds"), 0.9f },
		{ TEXT("Ferns"), 0.55f },
		{ TEXT("Pebbles"), 0.f },
		{ TEXT("Mushrooms"), 0.f },
	};

	// The shader repeats the gust, puff and crown rules in WindRules. Low plants bend above the base
	// and lower their tips to keep their length. Crowns and branch ends wobble around a downwind push.
	const TCHAR* SwayCode = TEXT(R"HLSL(
float3 Offset = float3(0.0, 0.0, 0.0);
float R = saturate(Response);
if (R > 0.0)
{
    float Height = max(BoundsMax.z - BoundsMin.z, 1.0);
    float h = saturate((LocalPos.z - BoundsMin.z) / Height);
    float HeightWorld = Height * length(UpWorld);
    float TreeBlend = smoothstep(180.0, 260.0, HeightWorld);
    float CrownWeight = 0.0;
    if (TreeBlend > 0.0)
    {
        // The pivot marks the foot of the trunk. Use the same axis at every height.
        float2 Extent = max(abs(BoundsMin.xy), abs(BoundsMax.xy));
        float Radius = max(max(Extent.x, Extent.y), 1.0);
        float RadiusShare = length(LocalPos.xy) / Radius;
        float AboveBase = smoothstep(0.35, 0.65, h);
        float Outer = smoothstep(0.30, 0.75, RadiusShare);
        float Upper = smoothstep(0.75, 0.97, h);
        CrownWeight = AboveBase * lerp(Outer, 1.0, Upper);
        if (TreeBlend >= 1.0 && CrownWeight <= 0.0) return Offset;
    }

    float2 Dir = Wind.xy;
    float Lean = Wind.w;

    // Gusts: WindRules::GetGust.
    float2 Q = (P.xy - WindDrift.zw) / max(WindGust.y, 1.0);
    float Noise = 0.0;
    float Period = 64.0;
    float Weight = 0.65;
    for (int Octave = 0; Octave < 2; ++Octave)
    {
        float2 I = floor(Q);
        float2 F = Q - I;
        float2 U = F * F * (3.0 - 2.0 * F);
        float Corner[4];
        for (int C = 0; C < 4; ++C)
        {
            float2 L = I + float2(C % 2, C / 2);
            L = L - Period * floor(L / Period);
            float3 HashV = frac(float3(L.x, L.y, L.x) * 0.1031);
            HashV += dot(HashV, HashV.yzx + 33.33);
            Corner[C] = frac((HashV.x + HashV.y) * HashV.z);
        }
        Noise += Weight * lerp(lerp(Corner[0], Corner[1], U.x), lerp(Corner[2], Corner[3], U.x), U.y);
        Q = Q * 2.0 + 17.0;
        Period *= 2.0;
        Weight = 0.35;
    }
    float Gust = smoothstep(0.45, 0.8, Noise);

    // Both paths use the steady lean raised by the gust. Low plants also rock about that lean.
    float GustLean = Lean * (1.0 + WindGust.x * Gust);
    float2 Bend = Dir * GustLean;
    float2 Rock = 0.0;
    if (TreeBlend < 1.0)
    {
        float Wave = WindSway.x - dot(P.xy, Dir) * (6.2831853 / max(WindGust.z, 1.0));
        Rock = Dir * (Lean * WindSway.y * (0.5 + Gust) * sin(Wave));
        Bend += Rock;
    }

    // Puffs: WindRules::SamplePuff.
    float4 PuffA[4] = { WindPuff0, WindPuff1, WindPuff2, WindPuff3 };
    float4 PuffB[4] = { WindPuffDir0, WindPuffDir1, WindPuffDir2, WindPuffDir3 };
    for (int Slot = 0; Slot < 4; ++Slot)
    {
        if (PuffA[Slot].w <= 0.0) continue;
        float2 D = P.xy - PuffA[Slot].xy;
        float Dist = length(D);
        float X = saturate(Dist / max(PuffA[Slot].z, 1.0));
        float Fall = (1.0 - X * X) * (1.0 - X * X);
        float2 Away = D / max(Dist, 1.0);
        Bend += (Away * PuffB[Slot].z + float2(-Away.y, Away.x) * PuffB[Slot].w + PuffB[Slot].xy) * (PuffA[Slot].w * Fall);
    }

    float FlutterWave = sin(WindSway.w + dot(P, float3(0.031, 0.027, 0.043)));
    float3 FlutterDir = float3(-Dir.y, Dir.x, 0.6);
    if (TreeBlend < 1.0)
    {
        // Keep the low-plant bend, flutter and tip drop in their original order.
        float2 PlantBend = Bend * min(1.0, 0.33 / max(length(Bend), 0.0001));
        Offset.xy = PlantBend * (HeightWorld * h * h * R);
        float Flutter = WindSway.z * HeightWorld * h * R * FlutterWave;
        Offset += FlutterDir * Flutter;

        float Side = length(Offset.xy);
        Offset.z -= 0.5 * Side * Side / max(HeightWorld * h, 1.0);
    }
    if (TreeBlend > 0.0)
    {
        // A fixed spatial phase offsets neighbouring clumps. Its horizontal slope is smaller than
        // the travelling term's, so the ripple keeps moving downwind even through the clumps.
        float Clump = sin(dot(P, float3(0.020, 0.022, 0.018)));
        float WaveNumber = 6.2831853 / max(WindGust.z, 1.0);
        float CrownWave = sin(WindSway.x - (dot(P.xy, Dir) + 25.0 * Clump) * WaveNumber);
        // Strong wind throws crowns harder. Lean is the steady one, without gusts.
        float Storm = smoothstep(0.042, 0.072, Lean);
        float Wobble = min(saturate(WindSway.y), 0.30) * (1.0 + Storm) * CrownWave;
        float Fine = min(max(WindSway.z, 0.0) * 3.0, 0.04) * (1.0 + Storm) * sin(WindSway.w + 2.0 * Clump);
        // Keep the puff vector and rock only the ambient push along the wind.
        float2 CrownBend = Bend - Rock + Dir * (GustLean * (Wobble + Fine));
        float2 CrownOffset = CrownBend * (1.6 * (1.0 + 1.5 * Storm) * HeightWorld * R);
        CrownOffset *= CrownWeight * min(1.0, 35.0 * (1.0 + Storm) / max(length(CrownOffset), 0.0001));
        Offset = lerp(Offset, float3(CrownOffset, 0.0), TreeBlend);
    }
}
return Offset;
)HLSL");

	// What MPC_Sky needs for the wind, and what moved to MPC_World.
	TArray<FName> GetSkyWindNames()
	{
		return { SkyParameters::Wind, SkyParameters::WindDrift };
	}

	TArray<FName> GetWorldNames()
	{
		TArray<FName> Names = { WorldParameters::WindSway, WorldParameters::WindGust, WorldParameters::Ground };
		Names.Append(WorldParameters::WindPuff, UE_ARRAY_COUNT(WorldParameters::WindPuff));
		Names.Append(WorldParameters::WindPuffDir, UE_ARRAY_COUNT(WorldParameters::WindPuffDir));
		return Names;
	}

	// Points a material's reads of the moved parameters at MPC_World. True when it changed.
	bool MoveToWorldCollection(UMaterial& InMaterial, const UMaterialParameterCollection& InSky, UMaterialParameterCollection& InWorld)
	{
		const auto Names = GetWorldNames();
		auto bChanged = false;
		for (UMaterialExpression* Expression : InMaterial.GetExpressions())
		{
			auto* Node = Cast<UMaterialExpressionCollectionParameter>(Expression);
			if (!Node || Node->Collection != &InSky || !Names.Contains(Node->ParameterName)) continue;

			if (!bChanged) InMaterial.PreEditChange(nullptr);
			Node->Collection = &InWorld;
			Node->ParameterId = InWorld.GetParameterId(Node->ParameterName);
			bChanged = true;
		}
		if (!bChanged) return false;
		InMaterial.PostEditChange();
		UE_LOG(LogCFGWindSetup, Display, TEXT("%s: reads the sway and the ground from MPC_World"), *InMaterial.GetName());
		return true;
	}

	// Swaps the clock-based cloud drift (Wind x Time) of one of the sky materials for WindDrift.
	bool SetUpCloudDrift(UMaterial& InMaterial, UMaterialParameterCollection& InCollection, const TCHAR* InOldDrift, const TCHAR* InNewDrift)
	{
		for (UMaterialExpression* Expression : InMaterial.GetExpressions())
		{
			auto* Custom = Cast<UMaterialExpressionCustom>(Expression);
			if (!Custom) continue;

			const auto bHasInput = Custom->Inputs.ContainsByPredicate([](const FCustomInput& InInput) { return InInput.InputName == SkyParameters::WindDrift; });
			if (Custom->Code.Contains(InNewDrift) && bHasInput)
			{
				UE_LOG(LogCFGWindSetup, Display, TEXT("%s: cloud drift already follows WindDrift"), *InMaterial.GetName());
				return false;
			}
			if (!Custom->Code.Contains(InOldDrift)) continue;

			InMaterial.PreEditChange(nullptr);
			Custom->Code.ReplaceInline(InOldDrift, InNewDrift, ESearchCase::CaseSensitive);
			if (!bHasInput)
			{
				constexpr int32 CloudDriftInputOffsetX = 300;
				constexpr int32 CloudDriftInputOffsetY = 400;
				UMaterialExpression* Drift = AddCollectionParameter(InMaterial, InCollection, SkyParameters::WindDrift,
					Custom->MaterialExpressionEditorX - CloudDriftInputOffsetX,
					Custom->MaterialExpressionEditorY + CloudDriftInputOffsetY);
				AddCustomInput(*Custom, SkyParameters::WindDrift, *Drift);
			}
			Custom->PostEditChange();
			InMaterial.PostEditChange();
			UE_LOG(LogCFGWindSetup, Display, TEXT("%s: clouds drift by WindDrift"), *InMaterial.GetName());
			return true;
		}
		UE_LOG(LogCFGWindSetup, Error, TEXT("%s: found no Custom node with \"%s\""), *InMaterial.GetName(), InOldDrift);
		return false;
	}

	// Points the sway's bounds and up vector at the instance, not the whole ISM. True when it changed.
	bool FixSwayInputs(UMaterial& InMaterial, UMaterialExpressionCustom& InCustom)
	{
		constexpr int32 ReplacementBoundsOffsetX = 550;
		constexpr int32 ReplacementBoundsOffsetY = 40;

		auto bChanged = false;
		UMaterialExpression* OldBounds = nullptr;
		UMaterialExpressionBounds* NewBounds = nullptr;
		for (auto& Input : InCustom.Inputs)
		{
			const auto bMin = Input.InputName == TEXT("BoundsMin");
			if (bMin || Input.InputName == TEXT("BoundsMax"))
			{
				auto* Existing = Cast<UMaterialExpressionBounds>(Input.Input.Expression);
				if (Existing && Existing->Type == MEILB_InstanceLocal) continue;
				if (Input.Input.Expression) OldBounds = Input.Input.Expression;
				if (!NewBounds)
				{
					NewBounds = AddInstanceBounds(InMaterial,
						InCustom.MaterialExpressionEditorX - ReplacementBoundsOffsetX,
						InCustom.MaterialExpressionEditorY - ReplacementBoundsOffsetY);
				}
				Input.Input.Connect(bMin ? UMaterialExpressionBounds::BoundsMinOutputIndex : UMaterialExpressionBounds::BoundsMaxOutputIndex, NewBounds);
			}
			else if (Input.InputName == TEXT("UpWorld"))
			{
				auto* Transform = Cast<UMaterialExpressionTransform>(Input.Input.Expression);
				if (Transform && Transform->TransformSourceType != TRANSFORMSOURCE_Instance)
				{
					Transform->TransformSourceType = TRANSFORMSOURCE_Instance;
					bChanged = true;
					UE_LOG(LogCFGWindSetup, Display, TEXT("M_ToonProp: sway up vector now from the instance"));
				}
			}
		}
		if (NewBounds) UE_LOG(LogCFGWindSetup, Display, TEXT("M_ToonProp: sway bounds now per instance"));
		if (Cast<UMaterialExpressionObjectLocalBounds>(OldBounds)) UMaterialEditingLibrary::DeleteMaterialExpression(&InMaterial, OldBounds);
		return bChanged || NewBounds;
	}

	// Keeps M_PP_Toon's rain splashes to the ground (flat tile tops). True when it changed.
	bool SetUpSplashGround(UMaterial& InMaterial, UMaterialParameterCollection& InWorld)
	{
		for (UMaterialExpression* Expression : InMaterial.GetExpressions())
		{
			auto* Custom = Cast<UMaterialExpressionCustom>(Expression);
			if (!Custom) continue;
			if (Custom->Code.Contains(SplashGroundMarker))
			{
				UE_LOG(LogCFGWindSetup, Display, TEXT("%s: splashes already kept to the ground"), *InMaterial.GetName());
				return false;
			}
			if (!Custom->Code.Contains(OldSplashLine)) continue;

			InMaterial.PreEditChange(nullptr);
			Custom->Code.ReplaceInline(OldSplashLine, NewSplashLines, ESearchCase::CaseSensitive);
			if (!Custom->Inputs.ContainsByPredicate([](const FCustomInput& InInput) { return InInput.InputName == WorldParameters::Ground; }))
			{
				constexpr int32 SplashGroundInputOffsetX = 300;
				constexpr int32 SplashGroundInputOffsetY = 480;
				UMaterialExpression* Ground = AddCollectionParameter(InMaterial, InWorld, WorldParameters::Ground,
					Custom->MaterialExpressionEditorX - SplashGroundInputOffsetX,
					Custom->MaterialExpressionEditorY + SplashGroundInputOffsetY);
				AddCustomInput(*Custom, WorldParameters::Ground, *Ground);
			}
			Custom->PostEditChange();
			InMaterial.PostEditChange();
			UE_LOG(LogCFGWindSetup, Display, TEXT("%s: splashes kept to the ground"), *InMaterial.GetName());
			return true;
		}
		UE_LOG(LogCFGWindSetup, Error, TEXT("%s: found no Custom node with the splash line"), *InMaterial.GetName());
		return false;
	}

	// Builds (or updates) M_ToonProp's sway and plugs it into World Position Offset.
	bool SetUpSway(UMaterial& InMaterial, UMaterialParameterCollection& InSky, UMaterialParameterCollection& InWorld)
	{
		InMaterial.PreEditChange(nullptr);

		if (auto* Custom = FindCustom(InMaterial, SwayNodeDescription))
		{
			auto bChanged = FixSwayInputs(InMaterial, *Custom);
			bChanged |= Custom->Code != SwayCode || InMaterial.MaxWorldPositionOffsetDisplacement != MaxSwayDisplacement;
			if (!bChanged)
			{
				InMaterial.PostEditChange();
				UE_LOG(LogCFGWindSetup, Display, TEXT("M_ToonProp: sway up to date"));
				return false;
			}
			Custom->Code = SwayCode;
			Custom->PostEditChange();
			InMaterial.MaxWorldPositionOffsetDisplacement = MaxSwayDisplacement;
			InMaterial.PostEditChange();
			UE_LOG(LogCFGWindSetup, Display, TEXT("M_ToonProp: sway code updated"));
			return true;
		}

		constexpr int32 X = -900;
		constexpr int32 SwayNodeX = -350;
		constexpr int32 SwayNodeY = 600;
		constexpr int32 SwaySourceColumnOffsetX = 300;
		constexpr int32 SwayWorldPositionY = 400;
		constexpr int32 SwayLocalPositionY = 480;
		constexpr int32 SwayBoundsY = 560;
		constexpr int32 SwayUpVectorY = 700;
		constexpr int32 SwayResponseY = 780;
		constexpr int32 SwayCollectionInputSpacingY = 80;

		auto* Custom = CastChecked<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionCustom::StaticClass(), SwayNodeX, SwayNodeY));
		Custom->Desc = SwayNodeDescription;
		Custom->Code = SwayCode;
		Custom->OutputType = CMOT_Float3;
		Custom->Inputs.Reset();

		auto* World = CastChecked<UMaterialExpressionWorldPosition>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionWorldPosition::StaticClass(),
			X - SwaySourceColumnOffsetX, SwayWorldPositionY));
		World->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		// The map is about 1 km across, well inside float precision; the Custom node takes plain floats.
		auto* Truncate = UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionTruncateLWC::StaticClass(), X, SwayWorldPositionY);
		UMaterialEditingLibrary::ConnectMaterialExpressions(World, TEXT(""), Truncate, TEXT(""));

		auto* Local = CastChecked<UMaterialExpressionLocalPosition>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionLocalPosition::StaticClass(), X, SwayLocalPositionY));
		Local->IncludedOffsets = EPositionIncludedOffsets::ExcludeOffsets;
		auto* Bounds = AddInstanceBounds(InMaterial, X, SwayBoundsY);

		auto* Up = CastChecked<UMaterialExpressionConstant3Vector>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionConstant3Vector::StaticClass(),
			X - SwaySourceColumnOffsetX, SwayUpVectorY));
		Up->Constant = FLinearColor(0.f, 0.f, 1.f);
		auto* UpWorld = CastChecked<UMaterialExpressionTransform>(UMaterialEditingLibrary::CreateMaterialExpression(
			&InMaterial, UMaterialExpressionTransform::StaticClass(), X, SwayUpVectorY));
		UpWorld->TransformSourceType = TRANSFORMSOURCE_Instance;
		UpWorld->TransformType = TRANSFORM_World;
		UpWorld->Input.Connect(0, Up);

		auto* Response = CastChecked<UMaterialExpressionPerInstanceCustomData>(
			UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial,
				UMaterialExpressionPerInstanceCustomData::StaticClass(), X, SwayResponseY));
		Response->DataIndex = 0;
		Response->ConstDefaultValue = 0.f;

		AddCustomInput(*Custom, TEXT("P"), *Truncate);
		AddCustomInput(*Custom, TEXT("LocalPos"), *Local);
		AddCustomInput(*Custom, TEXT("BoundsMin"), *Bounds, UMaterialExpressionBounds::BoundsMinOutputIndex);
		AddCustomInput(*Custom, TEXT("BoundsMax"), *Bounds, UMaterialExpressionBounds::BoundsMaxOutputIndex);
		AddCustomInput(*Custom, TEXT("UpWorld"), *UpWorld);
		AddCustomInput(*Custom, TEXT("Response"), *Response);

		int32 Y = 880;
		for (const auto Name : GetSkyWindNames())
		{
			AddCustomInput(*Custom, Name, *AddCollectionParameter(InMaterial, InSky, Name, X, Y));
			Y += SwayCollectionInputSpacingY;
		}
		for (const auto Name : GetWorldNames())
		{
			if (Name == WorldParameters::Ground) continue;
			AddCustomInput(*Custom, Name, *AddCollectionParameter(InMaterial, InWorld, Name, X, Y));
			Y += SwayCollectionInputSpacingY;
		}

		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_WorldPositionOffset);
		InMaterial.MaxWorldPositionOffsetDisplacement = MaxSwayDisplacement;

		auto bNeedsRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(&InMaterial, MATUSAGE_InstancedStaticMeshes, bNeedsRecompile);

		Custom->PostEditChange();
		InMaterial.PostEditChange();
		UE_LOG(LogCFGWindSetup, Display, TEXT("M_ToonProp: sway added to World Position Offset"));
		return true;
	}

	bool SetUpResponses(TArray<UPackage*>& OutPackages)
	{
		auto bAllFound = true;
		for (const auto& Entry : ResourceResponses)
		{
			const auto Path = FString::Printf(TEXT("%s%s.%s"), ResourceFolder, Entry.Key, Entry.Key);
			auto* Type = Load<UResourceTypeData>(*Path);
			if (!Type)
			{
				bAllFound = false;
				continue;
			}
			if (Type->WindResponse == Entry.Value) continue;
			Type->Modify();
			Type->WindResponse = Entry.Value;
			OutPackages.AddUnique(Type->GetPackage());
			UE_LOG(LogCFGWindSetup, Display, TEXT("%s: wind response %.2f"), Entry.Key, Entry.Value);
		}

		auto* Set = Load<UDecorationSet>(DecorationSetPath);
		if (!Set) return false;
		for (const auto& Entry : DecorationResponses)
		{
			auto* Layer = Set->Layers.FindByPredicate([&Entry](const FDecorationLayer& InLayer) { return InLayer.Id == FName(Entry.Key); });
			if (!Layer)
			{
				UE_LOG(LogCFGWindSetup, Warning, TEXT("DA_DecorationSet has no layer %s"), Entry.Key);
				bAllFound = false;
				continue;
			}
			if (Layer->WindResponse == Entry.Value) continue;
			Set->Modify();
			Layer->WindResponse = Entry.Value;
			OutPackages.AddUnique(Set->GetPackage());
			UE_LOG(LogCFGWindSetup, Display, TEXT("Decoration layer %s: wind response %.2f"), Entry.Key, Entry.Value);
		}
		return bAllFound;
	}
}


UWindSetupCommandlet::UWindSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UWindSetupCommandlet::Main(const FString& Params)
{
	using namespace WindSetupPrivate;

	auto* Sky = Load<UMaterialParameterCollection>(SkyCollectionPath);
	auto* SkyDome = Load<UMaterial>(SkyDomePath);
	auto* ToonPost = Load<UMaterial>(ToonPostPath);
	auto* ToonProp = Load<UMaterial>(ToonPropPath);
	if (!Sky || !SkyDome || !ToonPost || !ToonProp) return 1;

	TArray<UPackage*> Packages;
	auto bOk = true;
	const TArray<UMaterial*> Materials = { SkyDome, ToonPost, ToonProp };

	// MPC_World first, then every read of a moved parameter points there, then MPC_Sky lets them go.
	auto* World = LoadOrCreateCollection(WorldParameters::CollectionPath, Packages);
	if (AddVectors(*World, GetWorldNames())) Packages.AddUnique(World->GetPackage());
	for (auto* Material : Materials)
	{
		if (MoveToWorldCollection(*Material, *Sky, *World)) Packages.AddUnique(Material->GetPackage());
	}
	if (KeepReservedLast(*World)) Packages.AddUnique(World->GetPackage());
	auto bSkyChanged = RemoveVectors(*Sky, GetWorldNames());
	bSkyChanged |= AddVectors(*Sky, GetSkyWindNames());
	bSkyChanged |= KeepReservedLast(*Sky);
	if (bSkyChanged)
	{
		// Every material reading MPC_Sky is compiled against its layout.
		Packages.AddUnique(Sky->GetPackage());
		for (auto* Material : Materials) Packages.AddUnique(Material->GetPackage());
	}

	if (SetUpCloudDrift(*SkyDome, *Sky, TEXT("Wind.xy * Wind.z * Seconds * CloudSpeed"), TEXT("WindDrift.xy * CloudSpeed"))) Packages.AddUnique(SkyDome->GetPackage());
	const auto bPostDrift = SetUpCloudDrift(*ToonPost, *Sky, TEXT("Wind.xy * Wind.z * Seconds * ShadowSpeed"), TEXT("WindDrift.xy * ShadowSpeed"));
	if (SetUpSplashGround(*ToonPost, *World) || bPostDrift) Packages.AddUnique(ToonPost->GetPackage());
	if (SetUpSway(*ToonProp, *Sky, *World)) Packages.AddUnique(ToonProp->GetPackage());
	bOk &= SetUpResponses(Packages);

	for (auto* Material : Materials) bOk &= CheckCompiles(*Material);

	if (!MaterialSetup::SavePackages(Packages)) return 1;
	UE_LOG(LogCFGWindSetup, Display, TEXT("Wind setup %s, %d package(s) saved"), bOk ? TEXT("done") : TEXT("finished with problems"), Packages.Num());
	return bOk ? 0 : 1;
}
