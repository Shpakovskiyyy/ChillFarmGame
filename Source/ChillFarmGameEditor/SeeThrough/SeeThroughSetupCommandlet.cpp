#include "SeeThroughSetupCommandlet.h"

#include "MaterialSetupUtils.h"
#include "SeeThroughSetup.h"
#include "SkyController.h"

#include "Materials/Material.h"
#include "Materials/MaterialParameterCollection.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGSeeThroughSetup, Log, All);


namespace SeeThroughSetupCommandletPrivate
{
	const TCHAR* ToonPropPath = TEXT("/Game/ChillFarmGame/World/Materials/M_ToonProp.M_ToonProp");
	const TCHAR* TerrainPath = TEXT("/Game/ChillFarmGame/World/Materials/M_Terrain.M_Terrain");
}


USeeThroughSetupCommandlet::USeeThroughSetupCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USeeThroughSetupCommandlet::Main(const FString& Params)
{
	using namespace SeeThroughSetupCommandletPrivate;

	UMaterial* ToonProp = MaterialSetup::Load<UMaterial>(ToonPropPath);
	UMaterial* Terrain = MaterialSetup::Load<UMaterial>(TerrainPath);
	if (!ToonProp || !Terrain) return 1;

	TArray<UPackage*> Packages;
	UMaterialParameterCollection* World = MaterialSetup::LoadOrCreateCollection(WorldParameters::CollectionPath, Packages);
	if (SeeThroughSetup::AddParameters(*World))
	{
		// Every material reading MPC_World is compiled against its layout.
		Packages.AddUnique(World->GetPackage());
		Packages.AddUnique(ToonProp->GetPackage());
		Packages.AddUnique(Terrain->GetPackage());
	}

	if (SeeThroughSetup::SetUpMaterial(*ToonProp, *World, SeeThroughSetup::PropMinRise)) Packages.AddUnique(ToonProp->GetPackage());
	if (SeeThroughSetup::SetUpMaterial(*Terrain, *World, SeeThroughSetup::TerrainMinRise)) Packages.AddUnique(Terrain->GetPackage());

	bool bOk = MaterialSetup::CheckCompiles(*ToonProp);
	bOk &= MaterialSetup::CheckCompiles(*Terrain);

	if (!MaterialSetup::SavePackages(Packages)) return 1;
	UE_LOG(LogCFGSeeThroughSetup, Display, TEXT("See-through setup %s, %d package(s) saved"), bOk ? TEXT("done") : TEXT("finished with problems"), Packages.Num());
	return bOk ? 0 : 1;
}
