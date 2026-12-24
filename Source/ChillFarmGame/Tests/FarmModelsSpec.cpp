// Specs for the finished models of the farm's things, and what stands in for a missing one.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CraftBook.h"
#include "FarmModels.h"
#include "FarmStation.h"
#include "FenceShape.h"
#include "PlaceableShapes.h"
#include "PlaceableType.h"

#include "Engine/StaticMesh.h"

BEGIN_DEFINE_SPEC(FFarmModelsSpec, "ChillFarmGame.Farming.Models", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
	const UPlaceableType& GetThing(FName InId) const { return *CastChecked<UPlaceableType>(UCraftBook::Get().FindItem(InId)); }
END_DEFINE_SPEC(FFarmModelsSpec)

void FFarmModelsSpec::Define()
{
	It("finds every model it names", [this]()
	{
		for (const auto& Name : FarmModels::GetNames())
		{
			const auto* Mesh = FarmModels::Find(Name);
			TestNotNull(*FString::Printf(TEXT("SM_%s"), *Name.ToString()), Mesh);
			if (Mesh) TestEqual(*FString::Printf(TEXT("%s has one material"), *Name.ToString()), Mesh->GetStaticMaterials().Num(), 1);
		}
	});

	It("gives each building a lot its model fits on", [this]()
	{
		// A roof or a rock may reach this far over the free ground around it.
		constexpr double Overhang = 25.0;
		constexpr double TileSize = 100.0;
		const TPair<EFarmStationKind, FName> Buildings[] = {
			{ EFarmStationKind::Bed, TEXT("Bed") }, { EFarmStationKind::SeedStall, TEXT("SeedStall") }, { EFarmStationKind::Henhouse, TEXT("Henhouse") },
			{ EFarmStationKind::MineEntrance, TEXT("MineEntrance") }, { EFarmStationKind::Barn, TEXT("Barn") },
		};
		for (const auto& Building : Buildings)
		{
			const auto* Mesh = FarmModels::Find(Building.Value);
			if (!TestNotNull(*Building.Value.ToString(), Mesh)) continue;
			const auto Size = Mesh->GetBoundingBox().GetSize();
			const auto Lot = FarmStations::GetLotSize(Building.Key);
			TestTrue(*FString::Printf(TEXT("%s is not too wide"), *Building.Value.ToString()), Size.X <= Lot.X * TileSize + 2.0 * Overhang);
			TestTrue(*FString::Printf(TEXT("%s is not too deep"), *Building.Value.ToString()), Size.Y <= Lot.Y * TileSize + 2.0 * Overhang);
		}
	});

	It("knows no other names", [this]()
	{
		TestNull(TEXT("path"), FarmModels::FindPath(TEXT("NoSuchThing")));
	});

	It("gives every placeable a look whose meshes load", [this]()
	{
		for (const UItemType* Item : UCraftBook::Get().Items)
		{
			const auto* Type = Cast<UPlaceableType>(Item);
			if (!Type) continue;
			const auto Shapes = PlaceableShapes::Get(*Type, 0, true);
			TestTrue(Type->GetName(), !Shapes.IsEmpty());
			for (const auto& Shape : Shapes) TestNotNull(Type->GetName(), LoadObject<UStaticMesh>(nullptr, Shape.Mesh));
		}
	});

	It("adds a rail for each side a fence joins", [this]()
	{
		const auto& Fence = GetThing(TEXT("Fence"));
		const auto Alone = PlaceableShapes::Get(Fence, 0, false).Num();
		const auto Straight = PlaceableShapes::Get(Fence, FenceShape::MaskBitNorth | FenceShape::MaskBitSouth, false).Num();
		const auto Tee = PlaceableShapes::Get(Fence, FenceShape::MaskBitNorth | FenceShape::MaskBitSouth | FenceShape::MaskBitEast, false).Num();
		TestTrue(TEXT("two sides"), Straight > Alone);
		TestEqual(TEXT("a third side adds as much as half of two"), (Tee - Alone) * 2, (Straight - Alone) * 3);
	});

	It("shows a flame only while the fire burns, and fruit only on a tree that has some", [this]()
	{
		const auto& Fire = GetThing(TEXT("Campfire"));
		TestTrue(TEXT("flame"), PlaceableShapes::Get(Fire, 0, true).Num() > PlaceableShapes::Get(Fire, 0, false).Num());
		const auto& Tree = GetThing(TEXT("AppleTree"));
		TestTrue(TEXT("fruit"), PlaceableShapes::Get(Tree, 0, false, 3).Num() > PlaceableShapes::Get(Tree, 0, false, 2).Num());
	});

	It("has one lantern to light on a lamp post", [this]()
	{
		const auto Shapes = PlaceableShapes::Get(GetThing(TEXT("LampPost")), 0, false);
		TestEqual(TEXT("lanterns"), Shapes.FilterByPredicate([](const FPlaceableShape& InShape) { return InShape.bGlows; }).Num(), 1);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
