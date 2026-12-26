// What the wild animals are made of: every mesh there and jointed, and coats that differ but do not change.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "FaunaSpecies.h"

#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Materials/MaterialInterface.h"

BEGIN_DEFINE_SPEC(FFaunaModelSpec, "ChillFarmGame.Fauna.Model", TileTestUtils::SpecFlags)

void TestModel(const FString& InName, const TArray<FName>& InParts)
{
	const auto* Body = Cast<UStaticMesh>(FaunaModels::GetMeshPath(InName, FaunaModels::BodyPart).TryLoad());
	if (!TestNotNull(InName + TEXT(" has a body"), Body)) return;

	for (const auto& Part : InParts)
	{
		const auto Name = InName + TEXT(" ") + Part.ToString();
		const auto* Mesh = Cast<UStaticMesh>(FaunaModels::GetMeshPath(InName, Part).TryLoad());
		if (!TestNotNull(Name, Mesh)) continue;

		TestNotNull(Name + TEXT(" has its joint on the body"), Body->FindSocket(Part));
		TestTrue(Name + TEXT(" wears the body's material"), Mesh->GetMaterial(0) && Mesh->GetMaterial(0) == Body->GetMaterial(0));
	}
}

END_DEFINE_SPEC(FFaunaModelSpec)

void FFaunaModelSpec::Define()
{
	Describe("The models", [this]()
	{
		It("are all there, with a joint for every part", [this]()
		{
			for (const auto& Species : FaunaSpecies::GetAll())
			{
				for (const auto& Model : Species.Models)
				{
					TestModel(Model.Name, Model.Parts);
					if (!Model.NameAloft.IsEmpty()) TestModel(Model.NameAloft, Model.PartsAloft);
				}
			}
		});

		It("give every member of a group one", [this]()
		{
			for (const auto& Species : FaunaSpecies::GetAll())
			{
				for (int32 Member = 0; Member < Species.MaxCount; ++Member)
				{
					TestNotNull(Species.Id.ToString(), Species.FindModel(Member, false));
					TestNotNull(Species.Id.ToString() + TEXT(", young"), Species.FindModel(Member, true));
				}
			}
		});

		It("make a herd of one stag, does and fawns", [this]()
		{
			const auto& Deer = FaunaSpecies::GetAll()[FaunaSpecies::Find(TEXT("Deer"))];
			TestEqual(TEXT("The first"), Deer.FindModel(0, false)->Name, FString(TEXT("Stag")));
			TestEqual(TEXT("A grown one"), Deer.FindModel(3, false)->Name, FString(TEXT("Doe")));
			TestEqual(TEXT("A young one"), Deer.FindModel(3, true)->Name, FString(TEXT("Fawn")));
		});
	});

	Describe("A coat", [this]()
	{
		It("is the same for the same seed and stays within the model's ranges", [this]()
		{
			for (const auto& Species : FaunaSpecies::GetAll())
			{
				for (const auto& Model : Species.Models)
				{
					for (uint32 Seed = 0; Seed < 50; ++Seed)
					{
						const auto Look = FaunaModels::MakeLook(Model.Coat, Seed);
						const auto Again = FaunaModels::MakeLook(Model.Coat, Seed);
						TestTrue(Model.Name + TEXT(" comes back the same"), Look.ToValues() == Again.ToValues());
						TestTrue(Model.Name + TEXT(" hue"), Look.Hue >= Model.Coat.Hue.Min && Look.Hue <= Model.Coat.Hue.Max);
						TestTrue(Model.Name + TEXT(" markings"), Look.Dark >= 0.f && Look.Dark <= 1.f && Look.Pale >= 0.f && Look.Pale <= 1.f);
					}
				}
			}
		});

		It("differs from fox to fox", [this]()
		{
			const auto& Fox = FaunaSpecies::GetAll()[FaunaSpecies::Find(TEXT("Fox"))].Models[0];
			const auto One = FaunaModels::MakeLook(Fox.Coat, 1);
			const auto Other = FaunaModels::MakeLook(Fox.Coat, 2);
			TestNotEqual(TEXT("Socks"), One.Dark, Other.Dark);
			TestNotEqual(TEXT("Tail tip"), One.Pale, Other.Pale);
		});
	});
}

#endif
