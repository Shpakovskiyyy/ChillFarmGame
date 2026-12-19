#include "TreePadSetup.h"

#include "MaterialSetupUtils.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "StaticMeshResources.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace TreePadSetupPrivate
{
	using namespace TreePadSetup;

	const FName TreePath(TEXT("/Game/ChillFarmGame/World/Trees"));
	constexpr float WeldTolerance = 0.01f; // cm
	constexpr float LODTolerance = 0.25f; // below half the 1 cm encoding step
	const FVector4f WoodData(0.f, 0.f, CenterZMarker, -RadiusMarker);

	enum class ETreeFamily : uint8
	{
		Other,
		Broadleaf,
		UmbrellaPine,
		Dry
	};

	ETreeFamily GetFamily(const FString& InName)
	{
		if (InName.StartsWith(TEXT("SM_BroadleafTree"))) return ETreeFamily::Broadleaf;
		if (InName.StartsWith(TEXT("SM_PineUmbrella"))) return ETreeFamily::UmbrellaPine;
		if (InName.StartsWith(TEXT("SM_DryTree"))) return ETreeFamily::Dry;
		return ETreeFamily::Other;
	}

	bool IsCrownPad(ETreeFamily InFamily, const FBox3f& InTree, const FBox3f& InPart, int32 InPartCount)
	{
		constexpr int32 MinPartsForCrownPad = 2;
		if ((InFamily != ETreeFamily::Broadleaf && InFamily != ETreeFamily::UmbrellaPine)
			|| InPartCount < MinPartsForCrownPad)
		{
			return false;
		}

		const auto Size = InPart.GetSize();
		const auto Width = FMath::Max(Size.X, Size.Y);
		if (Width <= 0.f || Size.Z <= 0.f) return false;

		const auto Height = InTree.GetSize().Z;
		const auto Bottom = InPart.Min.Z - InTree.Min.Z;
		if (InFamily == ETreeFamily::UmbrellaPine)
		{
			// The umbrella pads sit above the tall branches and are much flatter.
			constexpr float PinePadMinBottomHeightShare = 0.6f;
			constexpr float PinePadMaxHeightToWidth = 0.75f;
			return Bottom >= PinePadMinBottomHeightShare * Height && Size.Z <= PinePadMaxHeightToWidth * Width;
		}

		// The broadleaf pads are rounded. The stem pieces are narrower or taller than they are wide.
		constexpr float BroadleafPadMinBottomHeightShare = 0.25f;
		constexpr float BroadleafPadMinNarrowToWideRatio = 0.5f;
		return Bottom >= BroadleafPadMinBottomHeightShare * Height && Size.Z <= Width
			&& FMath::Min(Size.X, Size.Y) >= BroadleafPadMinNarrowToWideRatio * Width;
	}

	int32 FindRoot(TArray<int32>& InParents, int32 InIndex)
	{
		while (InParents[InIndex] != InIndex)
		{
			InParents[InIndex] = InParents[InParents[InIndex]];
			InIndex = InParents[InIndex];
		}
		return InIndex;
	}

	void Join(TArray<int32>& InParents, FVertexID InA, FVertexID InB)
	{
		const int32 ARoot = FindRoot(InParents, InA.GetValue());
		const int32 BRoot = FindRoot(InParents, InB.GetValue());
		InParents[FMath::Max(ARoot, BRoot)] = FMath::Min(ARoot, BRoot);
	}

	struct FPart
	{
		FBox3f Bounds = FBox3f(ForceInit);
		FVector3f Center = FVector3f::ZeroVector;
		float RadiusSquared = 0.f;
		FVector4f Data = WoodData;
	};

	bool HasPadSignature(const FVector2f& InZRadius)
	{
		const auto Radius = -InZRadius.Y - RadiusMarker;
		return FMath::Abs(InZRadius.X - CenterZMarker) <= CenterZLimit && Radius > 0.f && Radius <= RadiusLimit;
	}

	bool CollectTreeData(const FMeshDescription& InMesh, ETreeFamily InFamily, const FVector3f& InBuildScale,
		TArray<FVector4f>& OutVertexData, TArray<FVector4f>& OutPads, int32& OutWoodCount)
	{
		const auto Positions = FStaticMeshConstAttributes(InMesh).GetVertexPositions();
		TArray<int32> Parents;
		Parents.SetNumUninitialized(InMesh.Vertices().GetArraySize());
		TArray<FVertexID> Sorted;
		Sorted.Reserve(InMesh.Vertices().Num());
		for (const auto Vertex : InMesh.Vertices().GetElementIDs())
		{
			Parents[Vertex.GetValue()] = Vertex.GetValue();
			Sorted.Add(Vertex);
		}
		for (const auto Edge : InMesh.Edges().GetElementIDs())
		{
			const auto Vertices = InMesh.GetEdgeVertices(Edge);
			Join(Parents, Vertices[0], Vertices[1]);
		}

		// Weld for connectivity only, including vertices split at hard normals and UV seams.
		Sorted.Sort([&Positions](FVertexID InA, FVertexID InB) { return Positions[InA].X < Positions[InB].X; });
		for (int32 Index = 0; Index < Sorted.Num(); ++Index)
		{
			const auto Position = Positions[Sorted[Index]];
			for (int32 Other = Index + 1; Other < Sorted.Num(); ++Other)
			{
				const auto Delta = Positions[Sorted[Other]] - Position;
				if (Delta.X > WeldTolerance) break;
				if (Delta.SquaredLength() <= FMath::Square(WeldTolerance))
				{
					Join(Parents, Sorted[Index], Sorted[Other]);
				}
			}
		}

		TMap<int32, FPart> Parts;
		FBox3f TreeBounds(ForceInit);
		for (const auto Vertex : Sorted)
		{
			const auto Position = Positions[Vertex] * InBuildScale;
			TreeBounds += Position;
			Parts.FindOrAdd(FindRoot(Parents, Vertex.GetValue())).Bounds += Position;
		}
		for (auto& Entry : Parts)
		{
			auto& Part = Entry.Value;
			if (!IsCrownPad(InFamily, TreeBounds, Part.Bounds, Parts.Num())) continue;
			const auto Center = Part.Bounds.GetCenter();
			Part.Center = FVector3f(FMath::RoundToFloat(Center.X), FMath::RoundToFloat(Center.Y),
				FMath::RoundToFloat(Center.Z));
			// Mark selected parts while accumulating a radius around the rounded centre.
			Part.RadiusSquared = 1.f;
		}
		for (const auto Vertex : Sorted)
		{
			auto& Part = Parts.FindChecked(FindRoot(Parents, Vertex.GetValue()));
			if (Part.RadiusSquared == 0.f) continue;
			const auto Offset = Positions[Vertex] * InBuildScale - Part.Center;
			Part.RadiusSquared = FMath::Max(Part.RadiusSquared, Offset.SquaredLength());
		}
		for (auto& Entry : Parts)
		{
			auto& Part = Entry.Value;
			if (Part.RadiusSquared == 0.f) continue;
			const auto Radius = FMath::CeilToFloat(FMath::Sqrt(Part.RadiusSquared));
			const auto ZRadius = FVector2f(CenterZMarker + Part.Center.Z, -RadiusMarker - Radius);
			if (!HasPadSignature(ZRadius)) return false;
			Part.Data = FVector4f(Part.Center.X, Part.Center.Y, ZRadius.X, ZRadius.Y);
			OutPads.Add(Part.Data);
		}

		OutWoodCount = Parts.Num() - OutPads.Num();
		OutVertexData.SetNumUninitialized(Parents.Num());
		for (const auto Vertex : Sorted)
		{
			OutVertexData[Vertex.GetValue()] = Parts.FindChecked(FindRoot(Parents, Vertex.GetValue())).Data;
		}
		return true;
	}

	bool IsTreeDataChannel(int32 InChannel)
	{
		return InChannel == CenterXYChannel || InChannel == CenterZRadiusChannel;
	}

	bool CanUseTreeDataChannels(UStaticMesh& InMesh, const FMeshDescription& InDescription)
	{
		if (IsTreeDataChannel(InMesh.GetLightMapCoordinateIndex())) return false;
		for (int32 LOD = 0; LOD < InMesh.GetNumSourceModels(); ++LOD)
		{
			const auto& Settings = InMesh.GetSourceModel(LOD).BuildSettings;
			if (Settings.bGenerateLightmapUVs && IsTreeDataChannel(Settings.DstLightmapIndex)) return false;
			if (LOD > 0 && InMesh.IsMeshDescriptionValid(LOD)) return false;
		}

		const auto UVs = FStaticMeshConstAttributes(InDescription).GetVertexInstanceUVs();
		if (UVs.GetNumChannels() <= CenterXYChannel) return true;
		for (const auto Instance : InDescription.VertexInstances().GetElementIDs())
		{
			const auto XY = UVs.Get(Instance, CenterXYChannel);
			const auto ZRadius = UVs.GetNumChannels() > CenterZRadiusChannel
				? UVs.Get(Instance, CenterZRadiusChannel) : FVector2f::ZeroVector;
			if (HasPadSignature(ZRadius)) continue;
			if (FVector4f(XY.X, XY.Y, ZRadius.X, ZRadius.Y) == WoodData) continue;
			if (XY != FVector2f::ZeroVector || ZRadius != FVector2f::ZeroVector) return false;
		}
		return true;
	}

	bool CheckLOD(const FStaticMeshLODResources& InLOD, TConstArrayView<FVector4f> InPads, bool bInExpectWood)
	{
		const auto& UVs = InLOD.VertexBuffers.StaticMeshVertexBuffer;
		if (UVs.GetNumTexCoords() <= CenterZRadiusChannel || !UVs.GetUseFullPrecisionUVs()) return false;
		TArray<int32> PadIndices;
		auto bHasPad = false;
		auto bHasWood = false;
		PadIndices.Reserve(UVs.GetNumVertices());
		for (uint32 Vertex = 0; Vertex < UVs.GetNumVertices(); ++Vertex)
		{
			const auto XY = UVs.GetVertexUV(Vertex, CenterXYChannel);
			const auto ZRadius = UVs.GetVertexUV(Vertex, CenterZRadiusChannel);
			const auto Data = FVector4f(XY.X, XY.Y, ZRadius.X, ZRadius.Y);
			if (Data.Equals(WoodData, LODTolerance))
			{
				bHasWood = true;
				PadIndices.Add(INDEX_NONE);
				continue;
			}
			const int32 Pad = InPads.IndexOfByPredicate([&Data](const FVector4f& InPad)
			{
				return Data.Equals(InPad, LODTolerance);
			});
			if (Pad == INDEX_NONE) return false;
			bHasPad = true;
			PadIndices.Add(Pad);
		}

		const auto bExpectPads = !InPads.IsEmpty();
		if (bHasPad != bExpectPads || bHasWood != bInExpectWood) return false;
		const auto Indices = InLOD.IndexBuffer.GetArrayView();
		constexpr int32 LODIndicesPerTriangle = 3;
		for (int32 Index = 0; Index < Indices.Num(); Index += LODIndicesPerTriangle)
		{
			const int32 Pad = PadIndices[Indices[Index]];
			if (Pad != PadIndices[Indices[Index + 1]] || Pad != PadIndices[Indices[Index + 2]]) return false;
		}
		return true;
	}

	bool BakeMesh(UStaticMesh& InMesh, TArray<UPackage*>& OutPackages)
	{
		const auto Family = GetFamily(InMesh.GetName());
		if (Family == ETreeFamily::Other)
		{
			UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: 0 crown pads, 0 wood parts"), *InMesh.GetName());
			return true;
		}
		auto* Description = InMesh.GetMeshDescription(0);
		if (!Description || Description->IsEmpty())
		{
			UE_LOG(LogCFGMaterialSetup, Error, TEXT("%s: missing source mesh"), *InMesh.GetName());
			return false;
		}

		TArray<FVector4f> VertexData;
		TArray<FVector4f> Pads;
		int32 WoodCount = 0;
		const auto Scale = FVector3f(InMesh.GetSourceModel(0).BuildSettings.BuildScale3D);
		if (!CollectTreeData(*Description, Family, Scale, VertexData, Pads, WoodCount))
		{
			UE_LOG(LogCFGMaterialSetup, Error, TEXT("%s: crown pad exceeds UV encoding range"), *InMesh.GetName());
			return false;
		}
		UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: %d crown pads, %d wood parts"), *InMesh.GetName(),
			Pads.Num(), WoodCount);
		if (!CanUseTreeDataChannels(InMesh, *Description))
		{
			UE_LOG(LogCFGMaterialSetup, Error, TEXT("%s: tree fade needs free UV2/UV3 and generated LODs"),
				*InMesh.GetName());
			return false;
		}

		auto UVs = FStaticMeshAttributes(*Description).GetVertexInstanceUVs();
		auto bUVsChanged = UVs.GetNumChannels() <= CenterZRadiusChannel;
		if (bUVsChanged) UVs.SetNumChannels(CenterZRadiusChannel + 1);
		for (const auto Instance : Description->VertexInstances().GetElementIDs())
		{
			const auto& Data = VertexData[Description->GetVertexInstanceVertex(Instance).GetValue()];
			const auto XY = FVector2f(Data.X, Data.Y);
			const auto ZRadius = FVector2f(Data.Z, Data.W);
			if (UVs.Get(Instance, CenterXYChannel) == XY && UVs.Get(Instance, CenterZRadiusChannel) == ZRadius) continue;
			UVs.Set(Instance, CenterXYChannel, XY);
			UVs.Set(Instance, CenterZRadiusChannel, ZRadius);
			bUVsChanged = true;
		}

		auto bPrecisionChanged = false;
		for (int32 LOD = 0; LOD < InMesh.GetNumSourceModels(); ++LOD)
		{
			auto& Settings = InMesh.GetSourceModel(LOD).BuildSettings;
			bPrecisionChanged |= !Settings.bUseFullPrecisionUVs;
			Settings.bUseFullPrecisionUVs = true;
		}
		if (!bUVsChanged && !bPrecisionChanged) return true;

		if (bUVsChanged) InMesh.CommitMeshDescription(0);
		InMesh.PostEditChange();
		UStaticMesh* Meshes[] = { &InMesh };
		FStaticMeshCompilingManager::Get().FinishCompilation(Meshes);

		const auto* RenderData = InMesh.GetRenderData();
		if (!RenderData || RenderData->LODResources.Num() != InMesh.GetNumSourceModels())
		{
			UE_LOG(LogCFGMaterialSetup, Error, TEXT("%s: missing rebuilt LODs"), *InMesh.GetName());
			return false;
		}
		for (int32 LOD = 0; LOD < RenderData->LODResources.Num(); ++LOD)
		{
			if (CheckLOD(RenderData->LODResources[LOD], Pads, WoodCount > 0)) continue;
			UE_LOG(LogCFGMaterialSetup, Error, TEXT("%s: LOD %d lost or mixed crown pad or wood data"),
				*InMesh.GetName(), LOD);
			return false;
		}
		OutPackages.AddUnique(InMesh.GetPackage());
		return true;
	}
}

bool TreePadSetup::BakeTrees(TArray<UPackage*>& OutPackages)
{
	using namespace TreePadSetupPrivate;

	auto& Registry = FAssetRegistryModule::GetRegistry();
	Registry.ScanPathsSynchronous({ TreePath.ToString() });
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(TreePath, Assets, true);
	auto bOk = true;
	int32 MeshCount = 0;
	for (const auto& Asset : Assets)
	{
		if (Asset.AssetClassPath != UStaticMesh::StaticClass()->GetClassPathName()) continue;
		++MeshCount;
		auto* Mesh = Cast<UStaticMesh>(Asset.GetAsset());
		if (!Mesh)
		{
			UE_LOG(LogCFGMaterialSetup, Error, TEXT("Could not load %s"), *Asset.GetObjectPathString());
			bOk = false;
			continue;
		}
		bOk &= BakeMesh(*Mesh, OutPackages);
	}
	if (MeshCount != 0) return bOk;

	UE_LOG(LogCFGMaterialSetup, Error, TEXT("No meshes under %s"), *TreePath.ToString());
	return false;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreePadClassificationTest, "ChillFarmGame.Player.SeeThrough.PadClassification",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTreePadClassificationTest::RunTest(const FString& Parameters)
{
	using namespace TreePadSetupPrivate;

	const auto Tree = FBox3f(FVector3f(-200.f, -200.f, 0.f), FVector3f(200.f, 200.f, 500.f));
	const auto RoundPad = FBox3f(FVector3f(0.f, 0.f, 200.f), FVector3f(130.f, 150.f, 310.f));
	const auto FlatPad = FBox3f(FVector3f(0.f, 0.f, 400.f), FVector3f(150.f, 130.f, 450.f));
	const auto Limb = FBox3f(FVector3f(0.f, 0.f, 200.f), FVector3f(80.f, 120.f, 410.f));
	const auto Trunk = FBox3f(FVector3f(-30.f, -30.f, 0.f), FVector3f(30.f, 30.f, 350.f));
	TestTrue(TEXT("rounded broadleaf pad"), IsCrownPad(ETreeFamily::Broadleaf, Tree, RoundPad, 20));
	TestTrue(TEXT("flat umbrella pad"), IsCrownPad(ETreeFamily::UmbrellaPine, Tree, FlatPad, 50));
	TestFalse(TEXT("broadleaf trunk"), IsCrownPad(ETreeFamily::Broadleaf, Tree, Trunk, 20));
	TestFalse(TEXT("broadleaf branch"), IsCrownPad(ETreeFamily::Broadleaf, Tree, Limb, 20));
	TestFalse(TEXT("pine branch"), IsCrownPad(ETreeFamily::UmbrellaPine, Tree, Limb, 50));
	TestFalse(TEXT("bare tree family"), IsCrownPad(GetFamily(TEXT("SM_DryTree01")), Tree, FlatPad, 20));
	TestFalse(TEXT("single connected crown and trunk"), IsCrownPad(ETreeFamily::UmbrellaPine, Tree, FlatPad, 1));
	return true;
}
#endif
