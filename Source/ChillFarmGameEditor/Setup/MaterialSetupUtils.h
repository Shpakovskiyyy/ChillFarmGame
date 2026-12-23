#pragma once

#include "CoreMinimal.h"

class UMaterial;
class UMaterialExpression;
class UMaterialExpressionBounds;
class UMaterialExpressionCollectionParameter;
class UMaterialExpressionCustom;
class UMaterialParameterCollection;
class UPackage;

CHILLFARMGAMEEDITOR_API DECLARE_LOG_CATEGORY_EXTERN(LogCFGMaterialSetup, Log, All);


// What the setup commandlets (WindSetup, PuddleSetup) share: they build material graphs and collection
// parameters from code, so the setup lives in source and can be run again.
namespace MaterialSetup
{
	// Loads an asset, logging an error when it is missing.
	template <typename T>
	T* Load(const TCHAR* InPath)
	{
		T* Asset = LoadObject<T>(nullptr, InPath);
		if (!Asset) UE_LOG(LogCFGMaterialSetup, Error, TEXT("Missing %s"), InPath);
		return Asset;
	}

	// Loads a collection, or makes it (adding its package to OutPackages) when it does not exist yet.
	UMaterialParameterCollection* LoadOrCreateCollection(const TCHAR* InPath, TArray<UPackage*>& OutPackages);

	// Adds the vector parameters the collection lacks, defaulting to zero. True when it changed.
	bool AddVectors(UMaterialParameterCollection& InCollection, TConstArrayView<FName> InNames);

	// Removes these vector parameters. True when it changed.
	bool RemoveVectors(UMaterialParameterCollection& InCollection, TConstArrayView<FName> InNames);

	// Puts the unused CollectionReserved vector last, after anything added since: no material may read
	// a collection's last vector (see CollectionReserved). True when it changed.
	bool KeepReservedLast(UMaterialParameterCollection& InCollection);

	UMaterialExpressionCollectionParameter* AddCollectionParameter(UMaterial& InMaterial, UMaterialParameterCollection& InCollection, FName InName, int32 InX, int32 InY);

	// Adds an input to a Custom node, fed by output InOutputIndex of InFrom.
	void AddCustomInput(UMaterialExpressionCustom& InCustom, FName InName, UMaterialExpression& InFrom, int32 InOutputIndex = 0);

	// The world position as plain floats (Custom nodes take no LWC), without shader offsets.
	UMaterialExpression* AddWorldPosition(UMaterial& InMaterial, int32 InX, int32 InY);

	// The mesh's local bounds, including for an individual instance of an ISM or HISM.
	UMaterialExpressionBounds* AddInstanceBounds(UMaterial& InMaterial, int32 InX, int32 InY);

	// The Custom node with this description, or null.
	UMaterialExpressionCustom* FindCustom(UMaterial& InMaterial, const TCHAR* InDescription);

	// Compiles the material for this machine's shader platform and logs what the compiler says, so a
	// broken Custom node shows up here instead of as a grey or invisible mesh in play.
	bool CheckCompiles(UMaterial& InMaterial);

	// CheckCompiles, and also fails when no shader map came out: for commandlets run with rendering allowed.
	bool CheckHasShaders(UMaterial& InMaterial);

	// Marks and saves the packages. False when saving failed.
	bool SavePackages(TArray<UPackage*>& InPackages);
}
