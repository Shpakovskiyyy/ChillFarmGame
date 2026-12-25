#include "FaunaModel.h"


TStaticArray<float, FFaunaLook::NumValues> FFaunaLook::ToValues() const
{
	TStaticArray<float, NumValues> Values;
	Values[0] = Hue;
	Values[1] = Saturation;
	Values[2] = Value;
	Values[3] = Back;
	Values[4] = Dark;
	Values[5] = Pale;
	return Values;
}

bool FFaunaModel::Suits(int32 InMember, bool bInYoung) const
{
	switch (Who)
	{
	case EFaunaWho::First: return InMember == 0;
	case EFaunaWho::Young: return bInYoung;
	case EFaunaWho::Even: return InMember % 2 == 0;
	default: return true;
	}
}

namespace FaunaModels
{
	FSoftObjectPath GetMeshPath(const FString& InModel, FName InPart)
	{
		const auto Name = FString::Printf(TEXT("SM_%s_%s"), *InModel, *InPart.ToString());
		return FSoftObjectPath(FString::Printf(TEXT("/Game/ChillFarmGame/Wildlife/%s.%s"), *Name, *Name));
	}

	TArray<FSoftObjectPath> GetMeshPaths(const FFaunaModel& InModel)
	{
		TArray<FSoftObjectPath> Paths;
		const auto Add = [&Paths](const FString& InName, const TArray<FName>& InParts)
		{
			if (InName.IsEmpty()) return;

			Paths.Add(GetMeshPath(InName, BodyPart));
			for (const auto& Part : InParts) Paths.Add(GetMeshPath(InName, Part));
		};
		Add(InModel.Name, InModel.Parts);
		Add(InModel.NameAloft, InModel.PartsAloft);
		return Paths;
	}

	FFaunaLook MakeLook(const FFaunaCoat& InCoat, uint32 InSeed)
	{
		const FRandomStream Random(static_cast<int32>(InSeed));
		FFaunaLook Look;
		Look.Hue = InCoat.Hue.Pick(Random);
		Look.Saturation = InCoat.Saturation.Pick(Random);
		Look.Value = InCoat.Value.Pick(Random);
		Look.Back = InCoat.Back.Pick(Random);
		Look.Dark = FMath::Clamp(InCoat.Dark.Pick(Random), 0.f, 1.f);
		Look.Pale = FMath::Clamp(InCoat.Pale.Pick(Random), 0.f, 1.f);
		return Look;
	}
}
