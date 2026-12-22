#include "GemRocks.h"

#include "GemValue.h"
#include "OreHits.h"
#include "ResourceSubsystem.h"
#include "ResourceType.h"


namespace GemRocks
{
	namespace
	{
		const FName RockId(TEXT("Rock"));

		// Keeps the gems apart from everything else that follows from the same seed.
		constexpr uint32 Salt = 0x47454D53;
	}

	TOptional<FRockGem> FindInSeed(int32 InResourceSeed)
	{
		const auto Hash = MurmurFinalize32(static_cast<uint32>(InResourceSeed) ^ Salt);
		if (Hash % OneIn != 0) return {};

		// Clear and heavy ones are rare. Each roll uses its own digits of the hash.
		const auto ClarityRoll = Hash / OneIn % 100;
		const auto CaratRoll = Hash / OneIn / 100 % 100;
		FRockGem Gem;
		Gem.Clarity = ClarityRoll < 50 ? 0 : ClarityRoll < 80 ? 1 : ClarityRoll < 95 ? 2 : 3;
		Gem.Carats = CaratRoll < 60 ? 1 : CaratRoll < 90 ? 2 : 3;
		return Gem;
	}

	TOptional<FRockGem> Find(const FTileResource* InResource)
	{
		const auto bRock = InResource && InResource->Type && InResource->Type->GetResourceId() == RockId;
		return bRock ? FindInSeed(InResource->Seed) : TOptional<FRockGem>();
	}

	int32 GetHits(const FRockGem& InGem, int32 InPickaxeLevel)
	{
		return OreHits::Hits(InGem.Carats, OreHits::MinStep + InPickaxeLevel);
	}

	FName GetItemId(int32 InClarity)
	{
		static const FName Ids[] = { TEXT("Quartz"), TEXT("Amethyst"), TEXT("Topaz"), TEXT("Diamond") };
		static_assert(UE_ARRAY_COUNT(Ids) == GemValue::MaxClarity + 1);
		return Ids[FMath::Clamp(InClarity, 0, GemValue::MaxClarity)];
	}

	FLinearColor GetColor(int32 InClarity)
	{
		static const FLinearColor Colors[] = { { 0.85f, 0.7f, 0.75f }, { 0.35f, 0.08f, 0.6f }, { 0.9f, 0.45f, 0.03f }, { 0.35f, 0.85f, 1.f } };
		static_assert(UE_ARRAY_COUNT(Colors) == GemValue::MaxClarity + 1);
		return Colors[FMath::Clamp(InClarity, 0, GemValue::MaxClarity)];
	}
}
