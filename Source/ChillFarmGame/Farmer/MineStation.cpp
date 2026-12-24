#include "MineStation.h"

#include "ClayDig.h"
#include "CraftBook.h"
#include "Experience.h"
#include "FarmerComponent.h"
#include "GemRocks.h"
#include "ItemType.h"
#include "MineSubsystem.h"
#include "TileFarming.h"

#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

#define LOCTEXT_NAMESPACE "MineStation"


namespace MineStation
{
	namespace
	{
		constexpr auto HitAction = TileFarming::EFarmAction::Mine;

		const FMineSavedRock* FindRock(const FStationContext& InContext)
		{
			if (!InContext.Mine) return nullptr;
			const auto& Rocks = InContext.Mine->GetRocks();
			return Rocks.IsValidIndex(InContext.Rock) ? &Rocks[InContext.Rock] : nullptr;
		}

		// What a rock gives: its gem, or as much stone as it is big.
		TPair<const UItemType*, int32> GetFind(const FMineSavedRock& InRock)
		{
			const auto& Book = UCraftBook::Get();
			const auto* Gem = InRock.Carats > 0 ? Book.FindItem(GemRocks::GetItemId(InRock.Clarity)) : nullptr;
			if (Gem) return { Gem, InRock.Carats };
			return { Book.FindItem(UCraftBook::StoneId), InRock.Size };
		}

		APawn* FindPawn(const FStationContext& InContext)
		{
			const auto* Controller = InContext.Farmer ? Cast<AController>(InContext.Farmer->GetOwner()) : nullptr;
			return Controller ? Controller->GetPawn() : nullptr;
		}

		// Digging clay is as hard as a hit.
		void SetEffort(const UFarmerComponent& InFarmer, const FText& InDescription, FStationOption& InOutOption)
		{
			InOutOption.Detail = FText::Format(LOCTEXT("Energy", "{0} energy"), FText::AsNumber(FMath::RoundToInt32(InFarmer.GetEnergyCost(HitAction))));
			InOutOption.bEnabled = InFarmer.CanAfford(HitAction);
			InOutOption.Description = InOutOption.bEnabled ? InDescription : LOCTEXT("TooTired", "Too tired: get some rest");
		}
	}

	TArray<FStationOption> GetOptions(EFarmStationKind InKind, const FStationContext& InContext)
	{
		auto* Mine = InContext.Mine;
		if (!Mine || !InContext.Farmer) return {};

		FStationOption Option;
		switch (InKind)
		{
			case EFarmStationKind::MineEntrance:
				Option.Verb = EStationVerb::EnterMine;
				Option.Label = LOCTEXT("Enter", "Climb down");
				Option.Description = LOCTEXT("EnterDesc", "New rocks every morning, and more gems than above");
				break;
			case EFarmStationKind::MineLadder:
				Option.Verb = EStationVerb::LeaveMine;
				Option.Label = LOCTEXT("Leave", "Climb up");
				Option.Description = LOCTEXT("LeaveDesc", "Back to where you came down");
				break;
			case EFarmStationKind::MineRock:
			{
				const auto* Rock = FindRock(InContext);
				if (!Rock || Rock->bBroken) return {};
				Option.Verb = EStationVerb::StrikeRock;
				Option.Label = LOCTEXT("Strike", "Mine");
				SetEffort(*InContext.Farmer, LOCTEXT("StrikeDesc", "A better pickaxe needs fewer hits"), Option);
				break;
			}
			case EFarmStationKind::MineClay:
				if (!Mine->HasClay()) return {};
				Option.Verb = EStationVerb::DigMineClay;
				Option.Label = LOCTEXT("Dig", "Dig clay");
				// Asked before the dig, which leaves none.
				Option.Count = ClayDig::Clay(InContext.Farmer->GetToolLevel(EFarmTool::Hoe), true);
				SetEffort(*InContext.Farmer, LOCTEXT("DigDesc", "A better hoe digs out more"), Option);
				break;
			default: return {};
		}
		return { Option };
	}

	void Describe(EFarmStationKind InKind, const FStationContext& InContext, FTileDescription& InOutDescription)
	{
		if (!InContext.Mine || !InContext.Farmer) return;
		if (InKind == EFarmStationKind::MineClay)
		{
			InOutDescription.Lines.Add(InContext.Mine->HasClay() ? LOCTEXT("ClayReady", "Good clay") : LOCTEXT("ClayGone", "Dug out for today"));
			return;
		}
		const auto* Rock = InKind == EFarmStationKind::MineRock ? FindRock(InContext) : nullptr;
		if (!Rock || Rock->bBroken) return;

		const auto Find = GetFind(*Rock);
		if (Find.Key) InOutDescription.Lines.Add(FText::Format(LOCTEXT("Holds", "{0} x{1}"), Find.Key->DisplayName, FText::AsNumber(Find.Value)));
		InOutDescription.Lines.Add(FText::Format(LOCTEXT("HitsLeft", "{0} more {0}|plural(one=hit,other=hits)"),
			InContext.Mine->GetHitsLeft(InContext.Rock, InContext.Farmer->GetToolLevel(EFarmTool::Pickaxe))));
	}

	bool Do(const FStationOption& InOption, const FStationContext& InContext)
	{
		auto* Mine = InContext.Mine;
		if (!Mine || !InContext.Farmer) return false;
		auto& Farmer = *InContext.Farmer;
		switch (InOption.Verb)
		{
			case EStationVerb::EnterMine:
			{
				APawn* Pawn = FindPawn(InContext);
				return Pawn && Mine->Enter(*Pawn, InContext.Place);
			}
			case EStationVerb::LeaveMine: return Mine->Leave();
			case EStationVerb::StrikeRock:
			{
				const auto* Rock = FindRock(InContext);
				if (!Rock || Rock->bBroken || !Farmer.CanAfford(HitAction)) return false;
				const auto Find = GetFind(*Rock);
				Farmer.ChangeEnergy(-Farmer.GetEnergyCost(HitAction));
				if (!Mine->Strike(InContext.Rock, Farmer.GetToolLevel(EFarmTool::Pickaxe))) return true;
				if (Find.Key) Farmer.AddItem(FItemKey::OfGoods(Find.Key), Find.Value);
				Farmer.AddXp(Experience::XpPerTile);
				return true;
			}
			case EStationVerb::DigMineClay:
			{
				const auto* Clay = UCraftBook::Get().FindItem(UCraftBook::ClayId);
				if (!Clay || !Mine->HasClay() || !Farmer.CanAfford(HitAction)) return false;
				Farmer.ChangeEnergy(-Farmer.GetEnergyCost(HitAction));
				Farmer.AddItem(FItemKey::OfGoods(Clay), Mine->DigClay(Farmer.GetToolLevel(EFarmTool::Hoe)));
				return true;
			}
			default: return false;
		}
	}

	FText GetMessage(const FStationOption& InOption, const FStationContext& InContext)
	{
		switch (InOption.Verb)
		{
			case EStationVerb::StrikeRock:
			{
				const auto* Rock = FindRock(InContext);
				if (!Rock || !InContext.Farmer) return FText::GetEmpty();
				const auto Find = GetFind(*Rock);
				if (Rock->bBroken) return Find.Key ? FText::Format(LOCTEXT("Found", "+{0} {1}"), FText::AsNumber(Find.Value), Find.Key->DisplayName) : FText::GetEmpty();
				return FText::Format(LOCTEXT("HitsLeft", "{0} more {0}|plural(one=hit,other=hits)"),
					InContext.Mine->GetHitsLeft(InContext.Rock, InContext.Farmer->GetToolLevel(EFarmTool::Pickaxe)));
			}
			case EStationVerb::DigMineClay: return FText::Format(LOCTEXT("ClayDug", "+{0} clay"), FText::AsNumber(InOption.Count));
			default: return FText::GetEmpty();
		}
	}
}

#undef LOCTEXT_NAMESPACE
