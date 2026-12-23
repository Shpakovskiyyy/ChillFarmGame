// Fallen crops seeding themselves (D74): the chances, where seeds come up, and the crops they become.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CropGrowth.h"
#include "CropSubsystem.h"
#include "CropType.h"
#include "SelfSeeding.h"
#include "TileWorldSubsystem.h"

using namespace TileTestUtils;

namespace SelfSeedingSpecPrivate
{
	using FCropMap = TMap<FIntPoint, const UCropType*>;

	const FIntPoint Middle(1, 1);

	// The first day the crop that fell on InFrom seeds InTo.
	int32 FindDay(const FIntPoint& InFrom, const FIntPoint& InTo)
	{
		for (int32 Day = 1; Day < 10000; ++Day) if (SelfSeeding::IsSown(1, Day, InFrom, InTo)) return Day;
		return INDEX_NONE;
	}

	UCropType* MakeCrop(int32 InRegrowStage = INDEX_NONE)
	{
		auto* Type = NewObject<UCropType>();
		Type->Stages.Reset();
		Type->Stages.AddDefaulted(2);
		Type->RegrowStage = InRegrowStage;
		return Type;
	}

	// Nine fields and their crops.
	struct FSeedFarm
	{
		UTileWorldSubsystem* Tiles = NewObject<UTileWorldSubsystem>();
		UCropSubsystem* Crops = NewObject<UCropSubsystem>();

		FSeedFarm()
		{
			Tiles->SetGrid(MakeGrid({ TEXT("FFF"), TEXT("FFF"), TEXT("FFF") }));
			Crops->BindToTileWorld(*Tiles);
		}
	};
}


BEGIN_DEFINE_SPEC(FSelfSeedingSpec, "ChillFarmGame.Crops.SelfSeeding", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FSelfSeedingSpec)

void FSelfSeedingSpec::Define()
{
	using namespace SelfSeedingSpecPrivate;

	Describe("The chance", [this]()
	{
		It("is about 30 percent on its own tile, 10 beside it and none further away", [this]()
		{
			int32 Own = 0;
			int32 Beside = 0;
			int32 Away = 0;
			for (int32 Y = 0; Y < 50; ++Y)
			{
				for (int32 X = 0; X < 50; ++X)
				{
					const FIntPoint From(X, Y);
					if (SelfSeeding::IsSown(7, 12, From, From)) ++Own;
					if (SelfSeeding::IsSown(7, 12, From, From + FIntPoint(1, 0))) ++Beside;
					if (SelfSeeding::IsSown(7, 12, From, From + FIntPoint(1, 1)) || SelfSeeding::IsSown(7, 12, From, From + FIntPoint(2, 0))) ++Away;
				}
			}
			TestTrue(FString::Printf(TEXT("%d of 2500 on their own tile"), Own), Own > 625 && Own < 875);
			TestTrue(FString::Printf(TEXT("%d of 2500 beside"), Beside), Beside > 150 && Beside < 350);
			TestEqual(TEXT("Further away"), Away, 0);
		});

		It("leaves fewer crops each time a whole field falls", [this]()
		{
			const auto* Type = MakeCrop();
			FCropMap Field;
			for (int32 Y = 0; Y < 40; ++Y) for (int32 X = 0; X < 40; ++X) Field.Add(FIntPoint(X, Y), Type);
			const auto CanTake = [&Field](const FIntPoint& InTile) { return Field.Contains(InTile); };
			const int32 Left = SelfSeeding::GetSown(3, 5, Field, CanTake).Num();
			TestTrue(FString::Printf(TEXT("%d of 1600 come up"), Left), Left > 640 && Left < 1120);
		});
	});

	Describe("What comes up", [this]()
	{
		It("is the same whatever order the crops fell in, and only where it can", [this]()
		{
			const auto* A = MakeCrop();
			const auto* B = MakeCrop();
			FCropMap Forward;
			FCropMap Backward;
			for (int32 Index = 0; Index < 400; ++Index)
			{
				const auto Add = [A, B](FCropMap& OutMap, int32 InIndex) { OutMap.Add(FIntPoint(InIndex % 20, InIndex / 20), InIndex % 3 ? A : B); };
				Add(Forward, Index);
				Add(Backward, 399 - Index);
			}
			const auto CanTake = [](const FIntPoint& InTile) { return InTile.X % 2 == 0; };
			const auto First = SelfSeeding::GetSown(1, 2, Forward, CanTake);
			const auto Second = SelfSeeding::GetSown(1, 2, Backward, CanTake);
			TestTrue(TEXT("Some"), First.Num() > 0);
			TestTrue(TEXT("The same"), First.OrderIndependentCompareEqual(Second));
			for (const auto& Pair : First) TestTrue(TEXT("Allowed"), Pair.Key.X % 2 == 0);
		});

		It("is a seedling of the crop that fell", [this]()
		{
			const FSeedFarm Farm;
			auto* Type = MakeCrop();
			FCropState Rotten;
			Rotten.Stage = 1;
			Rotten.NightsRipe = 20;
			Farm.Crops->RestoreCrop(Middle, *Type, Rotten);

			FCropMap Fallen;
			Farm.Crops->GrowOvernight(1, {}, &Fallen);
			TestFalse(TEXT("Fell"), Farm.Crops->HasCrop(Middle));
			TestTrue(TEXT("Listed"), Fallen.Num() == 1 && Fallen.FindRef(Middle) == Type);

			const int32 Day = FindDay(Middle, Middle);
			TestTrue(TEXT("Sown"), Farm.Crops->SowFallen(1, Day, Fallen, {}) >= 1);
			const auto* Crop = Farm.Crops->FindCrop(Middle);
			TestTrue(TEXT("The same crop from the start"), Crop && Crop->Type == Type && Crop->State == FCropState());
		});

		It("is nothing for a crop that grows back by itself", [this]()
		{
			const FSeedFarm Farm;
			FCropState Rotten;
			Rotten.Stage = 1;
			Rotten.NightsRipe = 20;
			Farm.Crops->RestoreCrop(Middle, *MakeCrop(0), Rotten);
			FCropMap Fallen;
			Farm.Crops->GrowOvernight(1, {}, &Fallen);
			TestTrue(TEXT("Still there"), Farm.Crops->HasCrop(Middle));
			TestEqual(TEXT("None fell"), Fallen.Num(), 0);
		});

		It("needs empty farmland with nothing on it and no weeds", [this]()
		{
			const FIntPoint Side(2, 1);
			const int32 Day = FindDay(Middle, Side);
			const FCropMap Fallen = { { Middle, MakeCrop() } };
			const auto* Other = MakeCrop();

			const FSeedFarm Free;
			Free.Crops->SowFallen(1, Day, Fallen, {});
			TestTrue(TEXT("Free"), Free.Crops->HasCrop(Side));

			const FSeedFarm Weedy;
			Weedy.Crops->SowFallen(1, Day, Fallen, { Side });
			TestFalse(TEXT("Weeds"), Weedy.Crops->HasCrop(Side));

			const FSeedFarm Built;
			Built.Tiles->MutateTile(Side, FTileMutation().SetFlag(ETileFlags::Occupied, true), FTileChangeContext());
			Built.Crops->SowFallen(1, Day, Fallen, {});
			TestFalse(TEXT("A fence"), Built.Crops->HasCrop(Side));

			const FSeedFarm Grass;
			Grass.Tiles->MutateTile(Side, FTileMutation().SetType(ETileType::Grass), FTileChangeContext());
			Grass.Crops->SowFallen(1, Day, Fallen, {});
			TestFalse(TEXT("Grass"), Grass.Crops->HasCrop(Side));

			const FSeedFarm Planted;
			Planted.Crops->Plant(Side, *Other);
			Planted.Crops->SowFallen(1, Day, Fallen, {});
			TestTrue(TEXT("The crop there stays"), Planted.Crops->FindCrop(Side)->Type == Other);
		});
	});
}

#endif
