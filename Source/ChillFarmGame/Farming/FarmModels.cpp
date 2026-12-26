#include "FarmModels.h"

#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"


namespace FarmModelsPrivate
{
	// Made by AssetTools/tools/blender_farm_props.py, and the generated buildings and trees.
	const TCHAR* const FarmFolder = TEXT("/Game/ChillFarmGame/World/Farm/");
	const TCHAR* const StructureFolder = TEXT("/Game/ChillFarmGame/World/Structures/");
	const TCHAR* const PropFolder = TEXT("/Game/ChillFarmGame/World/Props/");
	const TCHAR* const TreeFolder = TEXT("/Game/ChillFarmGame/World/Trees/");

	const TPair<const TCHAR*, FName> Models[] = {
		{ StructureFolder, TEXT("ShippingBin") }, { StructureFolder, TEXT("SeedStall") }, { StructureFolder, TEXT("Henhouse") },
		{ StructureFolder, TEXT("Barn") }, { StructureFolder, TEXT("MineEntrance") }, { StructureFolder, TEXT("Noticeboard") },
		{ StructureFolder, TEXT("Beehive") }, { StructureFolder, TEXT("CompostBin") }, { StructureFolder, TEXT("Scarecrow") },
		{ StructureFolder, TEXT("Farmhouse") }, { StructureFolder, TEXT("LodgeStilt") }, { StructureFolder, TEXT("GeneralStore") },
		{ StructureFolder, TEXT("Smithy") }, { StructureFolder, TEXT("VillageWell") },
		{ PropFolder, TEXT("Bed") }, { TreeFolder, TEXT("AppleTree") }, { TreeFolder, TEXT("AppleSapling") },
		{ FarmFolder, TEXT("Workbench") }, { FarmFolder, TEXT("Strongbox") }, { FarmFolder, TEXT("MarketStall") }, { FarmFolder, TEXT("Sign") },
		{ FarmFolder, TEXT("MineLadder") }, { FarmFolder, TEXT("MineRock") }, { FarmFolder, TEXT("MineClay") },
		{ FarmFolder, TEXT("FencePost") }, { FarmFolder, TEXT("FenceRail") }, { FarmFolder, TEXT("GatePost") }, { FarmFolder, TEXT("GateRail") },
		{ FarmFolder, TEXT("Sprinkler1") }, { FarmFolder, TEXT("Sprinkler2") }, { FarmFolder, TEXT("Sprinkler3") }, { FarmFolder, TEXT("RainBarrel") },
		{ FarmFolder, TEXT("PreserveBench") }, { FarmFolder, TEXT("SeedMaker") }, { FarmFolder, TEXT("SapTap") }, { FarmFolder, TEXT("CrabPot") },
		{ FarmFolder, TEXT("Mill") }, { FarmFolder, TEXT("BreadOven") }, { FarmFolder, TEXT("CiderPress") }, { FarmFolder, TEXT("SmokeHouse") },
		{ FarmFolder, TEXT("DryingRack") }, { FarmFolder, TEXT("CiderCask") }, { FarmFolder, TEXT("ButterChurn") }, { FarmFolder, TEXT("CheeseShelf") },
		{ FarmFolder, TEXT("Loom") }, { FarmFolder, TEXT("LampPost") }, { FarmFolder, TEXT("Lantern") }, { FarmFolder, TEXT("Campfire") }, { FarmFolder, TEXT("Flame") },
		{ FarmFolder, TEXT("BridgePlank") }, { FarmFolder, TEXT("BridgePlankOld") }, { FarmFolder, TEXT("BridgePost") }, { FarmFolder, TEXT("BridgeRail") }
	};

	// Looked up once: the files do not change while the game runs.
	TMap<FName, FString> FindPaths()
	{
		TMap<FName, FString> Paths;
		for (const auto& Model : Models)
		{
			const auto Name = TEXT("SM_") + Model.Value.ToString();
			const auto Package = Model.Key + Name;
			if (FPackageName::DoesPackageExist(Package)) Paths.Add(Model.Value, Package + TEXT(".") + Name);
		}
		return Paths;
	}
}


namespace FarmModels
{
	const TCHAR* FindPath(FName InName)
	{
		static const TMap<FName, FString> Paths = FarmModelsPrivate::FindPaths();
		const auto* Path = Paths.Find(InName);
		return Path ? **Path : nullptr;
	}

	UStaticMesh* Find(FName InName)
	{
		const auto* Path = FindPath(InName);
		return Path ? LoadObject<UStaticMesh>(nullptr, Path) : nullptr;
	}

	TConstArrayView<FName> GetNames()
	{
		static const TArray<FName> Names = []
		{
			TArray<FName> All;
			for (const auto& Model : FarmModelsPrivate::Models) All.Add(Model.Value);
			return All;
		}();
		return Names;
	}
}
