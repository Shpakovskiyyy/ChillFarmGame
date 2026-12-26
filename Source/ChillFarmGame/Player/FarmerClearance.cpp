#include "FarmerClearance.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "StaticMeshResources.h"

#if !UE_BUILD_SHIPPING

namespace
{
	// cm: farther than this from the thing's box, a triangle is not looked at.
	constexpr double MeasureReach = 8.0;
	// Deeper than this a point on the back of a triangle is past an open edge, not inside the body.
	constexpr double Deepest = 5.0;

	bool IsArm(const FString& InBone, const FString& InSide)
	{
		if (!InBone.EndsWith(InSide)) return false;
		for (const auto* Part : { TEXT("lowerarm"), TEXT("hand"), TEXT("thumb"), TEXT("index"), TEXT("middle"),
			TEXT("ring"), TEXT("pinky") })
		{
			if (InBone.StartsWith(Part)) return true;
		}
		return false;
	}

	struct FBodyTriangle
	{
		FVector V[3];
		FBox Box;
	};

	// Points of the thing closer together than this count as one, cm.
	constexpr double SampleSpacing = 1.2;

	void AddTriangles(USkeletalMeshComponent& InPart, const FBox& InNear, const FString& InHolding, TArray<FBodyTriangle>& OutTriangles)
	{
		auto* Mesh = InPart.GetSkeletalMeshAsset();
		const auto* Data = Mesh ? Mesh->GetResourceForRendering() : nullptr;
		if (!Data) return;

		const auto& Lod = Data->LODRenderData[0];
		const auto* Weights = InPart.GetSkinWeightBuffer(0);
		if (!Weights) return;

		TArray<FMatrix44f> RefToLocals;
		InPart.CacheRefToLocalMatrices(RefToLocals);
		TArray<FVector3f> Positions;
		USkeletalMeshComponent::ComputeSkinnedPositions(&InPart, Positions, RefToLocals, Lod, *Weights);

		TBitArray<> Skipped(false, Positions.Num());
		for (const auto& Section : Lod.RenderSections)
		{
			for (uint32 Offset = 0; Offset < Section.NumVertices; ++Offset)
			{
				const auto Vertex = Section.BaseVertexIndex + Offset;
				auto Heaviest = 0;
				for (uint32 Influence = 1; Influence < Weights->GetMaxBoneInfluences(); ++Influence)
				{
					if (Weights->GetBoneWeight(Vertex, Influence) > Weights->GetBoneWeight(Vertex, Heaviest)) Heaviest = Influence;
				}
				const auto Bone = Section.BoneMap[Weights->GetBoneIndex(Vertex, Heaviest)];
				Skipped[Vertex] = IsArm(Mesh->GetRefSkeleton().GetBoneName(Bone).ToString(), InHolding);
			}
		}

		TArray<uint32> Indices;
		Lod.MultiSizeIndexContainer.GetIndexBuffer(Indices);
		const auto& ToWorld = InPart.GetComponentTransform();
		// Which way round the front faces are, asked of the mesh's own normals.
		const auto& Rest = Lod.StaticVertexBuffers;
		auto Winding = 0.0;
		for (auto First = 0; First + 2 < Indices.Num(); First += 3)
		{
			const auto A = Rest.PositionVertexBuffer.VertexPosition(Indices[First]);
			const auto B = Rest.PositionVertexBuffer.VertexPosition(Indices[First + 1]);
			const auto C = Rest.PositionVertexBuffer.VertexPosition(Indices[First + 2]);
			const FVector3f Normal = Rest.StaticMeshVertexBuffer.VertexTangentZ(Indices[First]);
			Winding += FVector3f::DotProduct(FVector3f::CrossProduct(C - A, B - A), Normal);
		}
		const auto bFlipped = Winding < 0.0;
		for (auto First = 0; First + 2 < Indices.Num(); First += 3)
		{
			const auto A = Indices[First];
			const auto B = Indices[First + (bFlipped ? 2 : 1)];
			const auto C = Indices[First + (bFlipped ? 1 : 2)];
			if (Skipped[A] || Skipped[B] || Skipped[C]) continue;

			FBodyTriangle Triangle{ { ToWorld.TransformPosition(FVector(Positions[A])),
				ToWorld.TransformPosition(FVector(Positions[B])), ToWorld.TransformPosition(FVector(Positions[C])) }, FBox(ForceInit) };
			for (const auto& Corner : Triangle.V) Triangle.Box += Corner;
			if (InNear.Intersect(Triangle.Box)) OutTriangles.Add(Triangle);
		}
	}
}

namespace FarmerClearance
{
	float Gap(const UStaticMeshComponent& InThing, TConstArrayView<USkeletalMeshComponent*> InBody, const FString& InHolding)
	{
		const auto* Mesh = InThing.GetStaticMesh().Get();
		if (!Mesh || !Mesh->GetRenderData()) return TNumericLimits<float>::Max();

		const auto& Buffer = Mesh->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
		TArray<FVector> Points;
		TSet<FIntVector> Taken;
		FBox Near(ForceInit);
		for (uint32 Index = 0; Index < Buffer.GetNumVertices(); ++Index)
		{
			const auto Point = InThing.GetComponentTransform().TransformPosition(FVector(Buffer.VertexPosition(Index)));
			Near += Point;
			auto bTaken = false;
			Taken.Add(FIntVector(FMath::FloorToInt(Point.X / SampleSpacing), FMath::FloorToInt(Point.Y / SampleSpacing),
				FMath::FloorToInt(Point.Z / SampleSpacing)), &bTaken);
			if (!bTaken) Points.Add(Point);
		}

		TArray<FBodyTriangle> Triangles;
		for (auto* Part : InBody) if (Part) AddTriangles(*Part, Near.ExpandBy(MeasureReach), InHolding, Triangles);

		auto Nearest = TNumericLimits<double>::Max();
		auto Inside = 0.0;
		for (const auto& Point : Points)
		{
			auto Best = FMath::Square(MeasureReach);
			auto Side = 1.0;
			for (const auto& Triangle : Triangles)
			{
				if (Triangle.Box.ComputeSquaredDistanceToPoint(Point) >= Best) continue;

				const auto On = FMath::ClosestPointOnTriangleToPoint(Point, Triangle.V[0], Triangle.V[1], Triangle.V[2]);
				const auto Squared = FVector::DistSquared(Point, On);
				if (Squared >= Best) continue;

				Best = Squared;
				// Front faces are wound clockwise.
				const auto Normal = FVector::CrossProduct(Triangle.V[2] - Triangle.V[0], Triangle.V[1] - Triangle.V[0]);
				Side = FVector::DotProduct(Point - On, Normal) < 0.0 ? -1.0 : 1.0;
			}
			if (Best >= FMath::Square(MeasureReach)) continue;

			const auto Distance = FMath::Sqrt(Best);
			if (Side < 0.0 && Distance < Deepest) Inside = FMath::Max(Inside, Distance);
			Nearest = FMath::Min(Nearest, Distance);
		}
		if (Nearest == TNumericLimits<double>::Max()) return TNumericLimits<float>::Max();
		return static_cast<float>(Inside > 0.0 ? -Inside : Nearest);
	}
}

#endif // !UE_BUILD_SHIPPING
