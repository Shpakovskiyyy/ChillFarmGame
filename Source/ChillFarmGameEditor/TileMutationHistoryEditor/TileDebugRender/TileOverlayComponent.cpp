#include "TileDebugRender/TileOverlayComponent.h"

#include "DynamicMeshBuilder.h"
#include "Engine/Engine.h"
#include "Materials/Material.h"
#include "MaterialDomain.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "SceneManagement.h"


namespace
{
	// Render thread side. Owns its own copy of the overlay.
	class FTileOverlaySceneProxy final : public FPrimitiveSceneProxy
	{
	public:
		FTileOverlaySceneProxy(const UTileOverlayComponent* InComponent, FTileOverlayData&& InOverlay)
			: FPrimitiveSceneProxy(InComponent)
			, Overlay(MoveTemp(InOverlay))
		{
			// Unlit vertex colours; looked up here, on the game thread.
			const UMaterial* Material = GEngine && GEngine->VertexColorMaterial ? GEngine->VertexColorMaterial.Get() : UMaterial::GetDefaultMaterial(MD_Surface);
			MaterialProxy = Material->GetRenderProxy();
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
			{
				if (!(VisibilityMap & (1 << ViewIndex))) continue;

				if (!Overlay.Quads.IsEmpty() && MaterialProxy)
				{
					FDynamicMeshBuilder Builder(Views[ViewIndex]->GetFeatureLevel());
					Builder.ReserveVertices(Overlay.Quads.Num() * 4);
					Builder.ReserveTriangles(Overlay.Quads.Num() * 2);
					for (const FTileOverlayQuad& Quad : Overlay.Quads)
					{
						int32 First = INDEX_NONE;
						for (int32 Corner = 0; Corner < 4; ++Corner)
						{
							const int32 Index = Builder.AddVertex(FDynamicMeshVertex(FVector3f(Quad.Corners[Corner]), FVector2f::ZeroVector, Quad.Color));
							if (Corner == 0) First = Index;
						}
						// Clockwise from above in UE's left-handed space faces up.
						Builder.AddTriangle(First, First + 1, First + 2);
						Builder.AddTriangle(First, First + 2, First + 3);
					}
					Builder.GetMesh(FMatrix::Identity, MaterialProxy, SDPG_World, /*bDisableBackfaceCulling*/ true, /*bReceivesDecals*/ false, ViewIndex, Collector);
				}

				FPrimitiveDrawInterface* PDI = Collector.GetPDI(ViewIndex);
				for (const FTileOverlayLine& Line : Overlay.Lines)
				{
					PDI->DrawLine(Line.Start, Line.End, Line.Color, SDPG_World, Line.Thickness);
				}
			}
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View);
			Result.bDynamicRelevance = true;
			Result.bEditorPrimitiveRelevance = true;
			return Result;
		}

		virtual uint32 GetMemoryFootprint() const override
		{
			return sizeof(*this) + GetAllocatedSize() + Overlay.Quads.GetAllocatedSize() + Overlay.Lines.GetAllocatedSize();
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

	private:
		FTileOverlayData Overlay;
		const FMaterialRenderProxy* MaterialProxy = nullptr;
	};
}


UTileOverlayComponent::UTileOverlayComponent()
{
	bIsEditorOnly = true;
	bHiddenInGame = true;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCanEverAffectNavigation(false);
	CastShadow = false;
}

void UTileOverlayComponent::SetOverlay(FTileOverlayData&& InOverlay)
{
	Overlay = MoveTemp(InOverlay);
	UpdateBounds();
	MarkRenderStateDirty();
}

FPrimitiveSceneProxy* UTileOverlayComponent::CreateSceneProxy()
{
	if (Overlay.IsEmpty()) return nullptr;
	return new FTileOverlaySceneProxy(this, FTileOverlayData(Overlay));
}

FBoxSphereBounds UTileOverlayComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	FBox Box(ForceInit);
	for (const FTileOverlayQuad& Quad : Overlay.Quads)
	{
		for (const FVector& Corner : Quad.Corners) Box += Corner;
	}
	for (const FTileOverlayLine& Line : Overlay.Lines)
	{
		Box += Line.Start;
		Box += Line.End;
	}

	// Bounds must never be invalid, or the primitive is culled before it is drawn.
	if (!Box.IsValid) Box = FBox(FVector(-1.0), FVector(1.0));
	return FBoxSphereBounds(Box.ExpandBy(10.0));
}
