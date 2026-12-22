#include "PlaceableShapes.h"

#include "FenceShape.h"
#include "PlaceableType.h"


namespace PlaceableShapesPrivate
{
	const TCHAR* const Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const Cylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* const Cone = TEXT("/Engine/BasicShapes/Cone.Cone");
	const TCHAR* const Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	const FColor Wood(150, 105, 60);
	const FColor DarkWood(105, 70, 38);
	const FColor Stone(140, 140, 145);
	const FColor Water(70, 130, 190);
	const FColor Straw(220, 185, 95);
	const FColor Glass(170, 205, 190);
	const FColor Flame(255, 130, 30);
	const FColor Clay(190, 110, 75);
	const FColor Leaves(95, 150, 65);
	const FColor Fruit(215, 70, 45);

	bool IsFence(const UPlaceableType& InType)
	{
		return InType.Kind == EPlaceableKind::Fence || InType.Kind == EPlaceableKind::Gate;
	}

	// The sides a shape's mesh joins at yaw 0, as FenceShape::GetYaw says.
	uint8 GetSidesAtYaw0(EFenceShape InShape)
	{
		using namespace FenceShape;
		switch (InShape)
		{
			case EFenceShape::End:      return MaskBitNorth;
			case EFenceShape::Straight: return MaskBitNorth | MaskBitSouth;
			case EFenceShape::Corner:   return MaskBitNorth | MaskBitEast;
			case EFenceShape::Tee:      return MaskBitNorth | MaskBitEast | MaskBitSouth;
			case EFenceShape::Cross:    return MaskBitNorth | MaskBitEast | MaskBitSouth | MaskBitWest;
			default:                    return 0;
		}
	}

	// A rail from the middle of the tile to one edge.
	void AddRail(const FVector& InDirection, double InZ, const FColor& InColor, TArray<FPlaceableShape>& OutShapes)
	{
		const FVector Thickness(0.08, 0.08, 0.1);
		const auto Scale = Thickness + InDirection.GetAbs() * (0.5 - Thickness.X);
		OutShapes.Add({ Cube, InDirection * 25.0 + FVector(0.0, 0.0, InZ), Scale, InColor });
	}

	TArray<FPlaceableShape> GetFence(bool bInGate, uint8 InMask)
	{
		const auto Color = bInGate ? Straw : Wood;
		TArray<FPlaceableShape> Shapes = { { Cube, FVector(0.0, 0.0, 40.0), FVector(0.16, 0.16, 0.8), bInGate ? Color : DarkWood } };

		const auto Sides = GetSidesAtYaw0(FenceShape::GetShape(InMask));
		const TPair<uint8, FVector> Directions[] = {
			{ FenceShape::MaskBitNorth, FVector(0.0, -1.0, 0.0) }, { FenceShape::MaskBitEast, FVector(1.0, 0.0, 0.0) },
			{ FenceShape::MaskBitSouth, FVector(0.0, 1.0, 0.0) }, { FenceShape::MaskBitWest, FVector(-1.0, 0.0, 0.0) } };
		for (const auto& Side : Directions)
		{
			if (!(Sides & Side.Key)) continue;
			AddRail(Side.Value, 30.0, Color, Shapes);
			AddRail(Side.Value, 58.0, Color, Shapes);
		}
		return Shapes;
	}
}


namespace PlaceableShapes
{
	TArray<FPlaceableShape> Get(const UPlaceableType& InType, uint8 InFenceMask, bool bInLit, uint8 InTreeStage)
	{
		using namespace PlaceableShapesPrivate;

		switch (InType.Kind)
		{
			case EPlaceableKind::Fence: return GetFence(false, InFenceMask);
			case EPlaceableKind::Gate:  return GetFence(true, InFenceMask);
			case EPlaceableKind::Sprinkler:
				// Taller with every tier.
				return { { Cylinder, FVector(0.0, 0.0, 4.0), FVector(0.3, 0.3, 0.08), Stone },
					{ Cylinder, FVector(0.0, 0.0, 10.0 + 6.0 * InType.Tier), FVector(0.1, 0.1, 0.12 * InType.Tier + 0.1), Stone },
					{ Sphere, FVector(0.0, 0.0, 18.0 + 12.0 * InType.Tier), FVector(0.18, 0.18, 0.1), Water } };
			case EPlaceableKind::RainBarrel:
				return { { Cylinder, FVector(0.0, 0.0, 40.0), FVector(0.65, 0.65, 0.8), Wood }, { Cylinder, FVector(0.0, 0.0, 80.0), FVector(0.55, 0.55, 0.03), Water } };
			case EPlaceableKind::Beehive:
				return { { Cube, FVector(0.0, 0.0, 12.0), FVector(0.5, 0.5, 0.24), DarkWood }, { Sphere, FVector(0.0, 0.0, 45.0), FVector(0.55, 0.55, 0.65), Straw } };
			case EPlaceableKind::PreserveJar:
				return { { Cube, FVector(0.0, 0.0, 20.0), FVector(0.6, 0.6, 0.4), Wood }, { Cylinder, FVector(0.0, 0.0, 55.0), FVector(0.3, 0.3, 0.3), Glass },
					{ Cylinder, FVector(0.0, 0.0, 72.0), FVector(0.32, 0.32, 0.05), DarkWood } };
			case EPlaceableKind::Scarecrow:
				return { { Cube, FVector(0.0, 0.0, 65.0), FVector(0.1, 0.1, 1.3), DarkWood }, { Cube, FVector(0.0, 0.0, 95.0), FVector(0.1, 0.9, 0.1), DarkWood },
					{ Sphere, FVector(0.0, 0.0, 135.0), FVector(0.3), Straw }, { Cone, FVector(0.0, 0.0, 158.0), FVector(0.5, 0.5, 0.3), Wood } };
			case EPlaceableKind::CompostBin:
				return { { Cube, FVector(0.0, 0.0, 30.0), FVector(0.75, 0.75, 0.6), DarkWood }, { Cube, FVector(0.0, 0.0, 61.0), FVector(0.65, 0.65, 0.04), Wood } };
			case EPlaceableKind::SeedMaker:
				return { { Cube, FVector(0.0, 0.0, 25.0), FVector(0.6, 0.6, 0.5), Wood }, { Cone, FVector(0.0, 0.0, 65.0), FVector(0.45, 0.45, 0.3), Straw },
					{ Sphere, FVector(0.0, 0.0, 85.0), FVector(0.15), Stone } };
			case EPlaceableKind::SapTap:
				return { { Cylinder, FVector(0.0, 0.0, 18.0), FVector(0.4, 0.4, 0.36), Stone }, { Cube, FVector(0.0, 0.0, 45.0), FVector(0.08, 0.08, 0.9), DarkWood },
					{ Cube, FVector(0.0, 0.0, 80.0), FVector(0.7, 0.08, 0.06), Wood } };
			case EPlaceableKind::CrabPot:
				return { { Cube, FVector(0.0, 0.0, 18.0), FVector(0.6, 0.6, 0.36), Straw }, { Cube, FVector(0.0, 0.0, 38.0), FVector(0.66, 0.66, 0.05), DarkWood },
					{ Sphere, FVector(0.0, 0.0, 50.0), FVector(0.2), Flame } };
			case EPlaceableKind::FruitTree:
			{
				// No wider than its tile: the crown stops the farmer too, and must not close the way beside it.
				const double Size = InTreeStage == 0 ? 0.35 : InTreeStage == 1 ? 0.65 : 1.0;
				TArray<FPlaceableShape> Shapes = { { Cylinder, FVector(0.0, 0.0, 60.0 * Size), FVector(0.2 * Size, 0.2 * Size, 1.2 * Size), DarkWood },
					{ Sphere, FVector(0.0, 0.0, 165.0 * Size), FVector(0.95 * Size, 0.95 * Size, 1.3 * Size), Leaves } };
				if (InTreeStage < 3) return Shapes;
				for (const auto& Spot : { FVector(38.0, 6.0, 150.0), FVector(-20.0, 32.0, 165.0), FVector(-18.0, -33.0, 145.0) }) Shapes.Add({ Sphere, Spot, FVector(0.2), Fruit });
				return Shapes;
			}
			case EPlaceableKind::Mill:
				return { { Cylinder, FVector(0.0, 0.0, 22.0), FVector(0.7, 0.7, 0.44), Stone }, { Cylinder, FVector(0.0, 0.0, 52.0), FVector(0.6, 0.6, 0.14), Stone },
					{ Cube, FVector(22.0, 0.0, 70.0), FVector(0.06, 0.06, 0.3), DarkWood } };
			case EPlaceableKind::BreadOven:
				return { { Cube, FVector(0.0, 0.0, 20.0), FVector(0.85, 0.85, 0.4), Stone }, { Sphere, FVector(0.0, 0.0, 45.0), FVector(0.8, 0.8, 0.8), Clay },
					{ Cylinder, FVector(-20.0, 0.0, 95.0), FVector(0.15, 0.15, 0.4), Stone } };
			case EPlaceableKind::CiderPress:
				return { { Cylinder, FVector(0.0, 0.0, 30.0), FVector(0.6, 0.6, 0.6), Wood }, { Cube, FVector(-36.0, 0.0, 60.0), FVector(0.1, 0.1, 1.2), DarkWood },
					{ Cube, FVector(36.0, 0.0, 60.0), FVector(0.1, 0.1, 1.2), DarkWood }, { Cube, FVector(0.0, 0.0, 118.0), FVector(0.85, 0.12, 0.1), DarkWood },
					{ Cylinder, FVector(0.0, 0.0, 88.0), FVector(0.1, 0.1, 0.55), Stone } };
			case EPlaceableKind::SmokeHouse:
				return { { Cube, FVector(0.0, 0.0, 60.0), FVector(0.8, 0.8, 1.2), DarkWood }, { Cone, FVector(0.0, 0.0, 145.0), FVector(1.0, 1.0, 0.5), Stone },
					{ Cube, FVector(0.0, 41.0, 50.0), FVector(0.4, 0.04, 0.9), Wood } };
			case EPlaceableKind::DryingRack:
				return { { Cube, FVector(-38.0, 0.0, 60.0), FVector(0.08, 0.08, 1.2), DarkWood }, { Cube, FVector(38.0, 0.0, 60.0), FVector(0.08, 0.08, 1.2), DarkWood },
					{ Cube, FVector(0.0, 0.0, 70.0), FVector(0.85, 0.06, 0.05), Wood }, { Cube, FVector(0.0, 0.0, 115.0), FVector(0.85, 0.06, 0.05), Wood } };
			case EPlaceableKind::CiderCask:
				return { { Cube, FVector(0.0, 0.0, 10.0), FVector(0.7, 0.5, 0.2), DarkWood }, { Sphere, FVector(0.0, 0.0, 50.0), FVector(0.85, 0.7, 0.7), Wood },
					{ Cylinder, FVector(0.0, 36.0, 40.0), FVector(0.08, 0.08, 0.12), Stone } };
			case EPlaceableKind::Campfire:
			{
				TArray<FPlaceableShape> Shapes = { { Cylinder, FVector(0.0, 0.0, 5.0), FVector(0.7, 0.7, 0.1), Stone }, { Cone, FVector(0.0, 0.0, 22.0), FVector(0.45, 0.45, 0.3), DarkWood } };
				if (bInLit) Shapes.Add({ Cone, FVector(0.0, 0.0, 40.0), FVector(0.3, 0.3, 0.6), Flame });
				return Shapes;
			}
		}
		return {};
	}

	int32 GetYaw(const UPlaceableType& InType, uint8 InFenceMask)
	{
		return PlaceableShapesPrivate::IsFence(InType) ? FenceShape::GetYaw(InFenceMask) : 0;
	}
}
