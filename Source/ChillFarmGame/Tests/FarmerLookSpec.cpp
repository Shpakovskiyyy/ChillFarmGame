// Specs for the farmers' looks: the presets, the fallback and the assets they name (D88). No world needed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerBodyComponent.h"
#include "FarmerLook.h"
#include "FarmerTestWorld.h"
#include "TileTestUtils.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Misc/PackageName.h"


BEGIN_DEFINE_SPEC(FFarmerLookSpec, "ChillFarmGame.Farmer.Looks", TileTestUtils::SpecFlags)
	void TestAsset(const FString& InPath)
	{
		TestTrue(*InPath, FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(InPath)));
	}
END_DEFINE_SPEC(FFarmerLookSpec)

void FFarmerLookSpec::Define()
{
	Describe("Selectable", [this]()
	{
		It("offers the three farmers, the Young one first", [this]()
		{
			TestEqual(TEXT("Count"), FarmerLooks::Selectable().Num(), 3);
			TestEqual(TEXT("Default"), FarmerLooks::Selectable()[0], FarmerLooks::YoungFarmer);
			TestFalse(TEXT("A villager"), FarmerLooks::Selectable().Contains(FName(TEXT("Fisher"))));
		});

		It("names assets that are there for every part", [this]()
		{
			for (const auto& Farmer : FarmerLooks::Selectable())
			{
				for (const auto* Slot : { TEXT("Head"), TEXT("Torso"), TEXT("Legs"), TEXT("Feet") })
				{
					TestAsset(FarmerLooks::PartPath(Farmer, Slot));
				}
				TestAsset(FarmerLooks::HatPath(Farmer));
			}
		});
	});

	// A part culled by its bind pose's bounds lost a lifted boot.
	It("bounds every following part of every farmer by the body that poses it", [this]()
	{
		FFarmerTestWorld Test;
		auto* Character = Test.World->SpawnActor<ACharacter>();
		auto* Body = NewObject<UFarmerBodyComponent>(Character);
		Body->RegisterComponent();
		for (const auto& Farmer : FarmerLooks::Selectable())
		{
			if (!TestTrue(TEXT("Worn"), Body->Wear(FarmerLooks::Of(Farmer)))) return;

			TArray<USkeletalMeshComponent*> Parts;
			Character->GetComponents(Parts);
			TestEqual(TEXT("Body, three parts and the straps"), Parts.Num(), 5);
			for (const auto* Part : Parts)
			{
				if (Part != Character->GetMesh())
					TestTrue(*Part->GetName(), static_cast<bool>(Part->bUseBoundsFromLeaderPoseComponent));
			}
		}
	});

	It("gives the farmers backpack straps, and the villagers none", [this]()
	{
		FFarmerTestWorld Test;
		auto* Character = Test.World->SpawnActor<ACharacter>();
		auto* Body = NewObject<UFarmerBodyComponent>(Character);
		Body->RegisterComponent();
		for (const auto& Farmer : FarmerLooks::Selectable())
		{
			Body->Wear(FarmerLooks::Of(Farmer));
			TestTrue(*Farmer.ToString(), Body->HasStraps());
		}
		Body->Wear(FarmerLooks::Of(TEXT("Fisher")));
		TestFalse(TEXT("Fisher"), Body->HasStraps());
		TestAsset(TEXT("/Game/ChillFarmGame/Characters/Backpack/SK_Backpack_Strapless.SK_Backpack_Strapless"));
	});

	Describe("Resolve", [this]()
	{
		It("turns an empty look into the Young farmer, hat and all", [this]()
		{
			TestTrue(TEXT("Young"), FarmerLooks::Resolve(FFarmerLook()) == FarmerLooks::Of(FarmerLooks::YoungFarmer));
		});

		It("keeps a mix of selectable parts and a bare head", [this]()
		{
			FFarmerLook Look = FarmerLooks::Of(FarmerLooks::GirlFarmer);
			Look.Legs = FarmerLooks::BeardedFarmer;
			Look.Hat = FarmerLooks::BareHead;
			TestTrue(TEXT("Unchanged"), FarmerLooks::Resolve(Look) == Look);
		});

		It("replaces only the parts it does not know or does not offer", [this]()
		{
			FFarmerLook Look = FarmerLooks::Of(FarmerLooks::GirlFarmer);
			Look.Torso = TEXT("Nobody");
			Look.Legs = TEXT("Fisher");
			Look.Extras = { TEXT("Monocle"), FarmerLooks::BeekeeperGlasses };
			const auto Result = FarmerLooks::Resolve(Look);
			TestEqual(TEXT("Head"), Result.Head, FarmerLooks::GirlFarmer);
			TestEqual(TEXT("Torso"), Result.Torso, FarmerLooks::YoungFarmer);
			TestEqual(TEXT("Legs"), Result.Legs, FarmerLooks::YoungFarmer);
			TestEqual(TEXT("Known extras"), Result.Extras.Num(), 1);
		});
	});

	It("gives the Young farmer for an unknown farmer", [this]()
	{
		TestTrue(TEXT("Unknown"), FarmerLooks::Of(TEXT("Nobody")) == FarmerLooks::Of(FarmerLooks::YoungFarmer));
		TestEqual(TEXT("A villager's own parts"), FarmerLooks::Of(TEXT("Fisher")).Torso, FName(TEXT("Fisher")));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
