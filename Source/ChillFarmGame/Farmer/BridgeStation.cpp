#include "BridgeStation.h"

#include "BridgeRepair.h"
#include "BridgeSubsystem.h"
#include "CraftBook.h"
#include "FarmerComponent.h"
#include "ItemType.h"

#define LOCTEXT_NAMESPACE "BridgeStation"


namespace BridgeStation
{
	namespace
	{
		const FBridgeSite* FindBroken(const FStationContext& InContext)
		{
			const auto* Bridges = InContext.Bridges;
			if (!Bridges || !Bridges->GetBridges().IsValidIndex(InContext.Bridge) || Bridges->IsRepaired(InContext.Bridge)) return nullptr;
			return &Bridges->GetBridges()[InContext.Bridge];
		}

		FItemKey GetGoods(FName InId)
		{
			return FItemKey::OfGoods(UCraftBook::Get().FindItem(InId));
		}

		bool CanRepair(const UFarmerComponent& InFarmer, const FBridgeSite& InSite)
		{
			const auto& Carried = InFarmer.GetInventory();
			return Carried.Count(GetGoods(UCraftBook::WoodId)) >= BridgeRepair::Wood(InSite.Damage)
				&& Carried.Count(GetGoods(UCraftBook::StoneId)) >= BridgeRepair::Stone(InSite.Damage);
		}
	}

	TArray<FStationOption> GetOptions(const FStationContext& InContext)
	{
		const auto* Site = FindBroken(InContext);
		if (!Site || !InContext.Farmer) return {};

		FStationOption Option;
		Option.Verb = EStationVerb::RepairBridge;
		Option.Label = LOCTEXT("Repair", "Repair the bridge");
		Option.Detail = FText::Format(LOCTEXT("Cost", "{0} wood, {1} stone"), FText::AsNumber(BridgeRepair::Wood(Site->Damage)), FText::AsNumber(BridgeRepair::Stone(Site->Damage)));
		Option.bEnabled = CanRepair(*InContext.Farmer, *Site);
		Option.Description = Option.bEnabled ? LOCTEXT("RepairDesc", "Opens the way over the water for good")
			: FText::Format(LOCTEXT("Missing", "Not enough: {0}"), Option.Detail);
		return { Option };
	}

	void Describe(const FStationContext& InContext, FTileDescription& InOutDescription)
	{
		const auto* Site = FindBroken(InContext);
		if (!Site || !InContext.Farmer) return;

		const auto& Carried = InContext.Farmer->GetInventory();
		InOutDescription.Lines.Add(FText::Format(LOCTEXT("Wood", "Wood {0} / {1}"),
			FText::AsNumber(Carried.Count(GetGoods(UCraftBook::WoodId))), FText::AsNumber(BridgeRepair::Wood(Site->Damage))));
		InOutDescription.Lines.Add(FText::Format(LOCTEXT("Stone", "Stone {0} / {1}"),
			FText::AsNumber(Carried.Count(GetGoods(UCraftBook::StoneId))), FText::AsNumber(BridgeRepair::Stone(Site->Damage))));
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		if (InOption.Verb != EStationVerb::RepairBridge) return false;
		const auto* Site = FindBroken(InContext);
		if (!Site || !InContext.Farmer || !CanRepair(*InContext.Farmer, *Site)) return false;

		// Both were just counted, so neither half can fail.
		InContext.Farmer->RemoveItem(GetGoods(UCraftBook::WoodId), BridgeRepair::Wood(Site->Damage));
		InContext.Farmer->RemoveItem(GetGoods(UCraftBook::StoneId), BridgeRepair::Stone(Site->Damage));
		return InContext.Bridges->Repair(InContext.Bridge);
	}

	FText GetMessage(const FStationOption& InOption)
	{
		return InOption.Verb == EStationVerb::RepairBridge ? LOCTEXT("Repaired", "The bridge can be crossed again") : FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
