#include "FarmerLook.h"


namespace
{
	struct FFarmerModel
	{
		const TCHAR* Id;
		// The name in its assets; the Carpenter's kept the trial's prefix.
		const TCHAR* Stem;
		const TCHAR* Hat;
	};

	// The selectable ones first.
	const FFarmerModel s_FarmerModels[] = {
		{ TEXT("YoungFarmer"),   TEXT("YoungFarmer"),    TEXT("StrawHat") },
		{ TEXT("GirlFarmer"),    TEXT("GirlFarmer"),     TEXT("Hat") },
		{ TEXT("BeardedFarmer"), TEXT("BeardedFarmer"),  TEXT("Hat") },
		{ TEXT("Fisher"),        TEXT("Fisher"),         TEXT("Hat") },
		{ TEXT("Beekeeper"),     TEXT("Beekeeper"),      TEXT("Hat") },
		{ TEXT("Carpenter"),     TEXT("TripoCarpenter"), TEXT("Hat") },
	};

	const FFarmerModel* FindFarmerModel(FName InId)
	{
		for (const auto& Model : s_FarmerModels) if (InId == Model.Id) return &Model;
		return nullptr;
	}

	FString FarmerAssetPath(const FFarmerModel& InModel, const TCHAR* InPrefix, const TCHAR* InSuffix)
	{
		const auto Asset = FString::Printf(TEXT("%s_%s_%s"), InPrefix, InModel.Stem, InSuffix);
		return FString::Printf(TEXT("/Game/ChillFarmGame/Characters/Tripo%s/%s.%s"), InModel.Id, *Asset, *Asset);
	}
}


namespace FarmerLooks
{
	TConstArrayView<FName> Selectable()
	{
		static const FName Farmers[] = { YoungFarmer, GirlFarmer, BeardedFarmer };
		return Farmers;
	}

	FFarmerLook Of(FName InFarmer)
	{
		const auto Id = FindFarmerModel(InFarmer) ? InFarmer : YoungFarmer;
		FFarmerLook Look;
		Look.Head = Look.Torso = Look.Legs = Look.Feet = Look.Hat = Id;
		return Look;
	}

	FFarmerLook Resolve(const FFarmerLook& InLook)
	{
		const auto Allowed = [](FName InId) { return Selectable().Contains(InId) ? InId : YoungFarmer; };

		FFarmerLook Look;
		Look.Head = Allowed(InLook.Head);
		Look.Torso = Allowed(InLook.Torso);
		Look.Legs = Allowed(InLook.Legs);
		Look.Feet = Allowed(InLook.Feet);
		Look.Hat = InLook.Hat == BareHead ? BareHead : Allowed(InLook.Hat);
		for (const auto& Extra : InLook.Extras) if (!ExtraPath(Extra).IsEmpty()) Look.Extras.AddUnique(Extra);
		return Look;
	}

	FString PartPath(FName InFarmer, const TCHAR* InSlot)
	{
		const auto* Model = FindFarmerModel(InFarmer);
		return Model ? FarmerAssetPath(*Model, TEXT("SK"), InSlot) : FString();
	}

	FString HatPath(FName InHat)
	{
		const auto* Model = FindFarmerModel(InHat);
		return Model ? FarmerAssetPath(*Model, TEXT("SM"), Model->Hat) : FString();
	}

	FString ExtraPath(FName InExtra)
	{
		if (InExtra != BeekeeperGlasses) return FString();
		return FarmerAssetPath(*FindFarmerModel(TEXT("Beekeeper")), TEXT("SM"), TEXT("Glasses"));
	}
}
