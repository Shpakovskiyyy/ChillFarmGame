// Specs for what the farmer holds and how far the fingers close (D88). Only the evaluated pose needs a world.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FarmerAnimInstance.h"
#include "FarmerClearance.h"
#include "FarmerTestWorld.h"
#include "HeldToolComponent.h"
#include "TileTestUtils.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"


BEGIN_DEFINE_SPEC(FHeldItemsSpec, "ChillFarmGame.Farmer.HeldItems", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FHeldItemsSpec)

void FHeldItemsSpec::Define()
{
	Describe("IdFor", [this]()
	{
		It("names a known item for every tool that is held", [this]()
		{
			for (const auto Tool : { EFarmTool::Hoe, EFarmTool::WateringCan, EFarmTool::Seeds, EFarmTool::Axe, EFarmTool::Pickaxe,
				EFarmTool::Rod })
			{
				TestNotNull(*HeldItems::IdFor(Tool).ToString(), HeldItems::Find(HeldItems::IdFor(Tool)));
			}
		});

		It("leaves the hand empty with no tool or a thing to place", [this]()
		{
			TestEqual(TEXT("Hand"), HeldItems::IdFor(EFarmTool::Hand), FName(NAME_None));
			TestEqual(TEXT("Placeable"), HeldItems::IdFor(EFarmTool::Placeable), FName(NAME_None));
			TestNull(TEXT("Nothing"), HeldItems::Find(NAME_None));
		});
	});

	Describe("GripAnimFor", [this]()
	{
		It("names the model's own clip for a farmer's body mesh", [this]()
		{
			TestEqual(TEXT("Young farmer"), HeldItems::GripAnimFor(TEXT("SK_YoungFarmer_Torso")),
				FName(TEXT("A_Farmer_Grip_YoungFarmer")));
			TestEqual(TEXT("Carpenter"), HeldItems::GripAnimFor(TEXT("SK_TripoCarpenter_Torso")),
				FName(TEXT("A_Farmer_Grip_TripoCarpenter")));
		});

		It("names none for any other mesh", [this]()
		{
			TestEqual(TEXT("Whole farmer"), HeldItems::GripAnimFor(TEXT("SK_Farmer")), FName(NAME_None));
			TestEqual(TEXT("Legs"), HeldItems::GripAnimFor(TEXT("SK_YoungFarmer_Legs")), FName(NAME_None));
			TestEqual(TEXT("No mesh"), HeldItems::GripAnimFor(FString()), FName(NAME_None));
		});
	});

	It("takes both hands to swing a long tool only", [this]()
	{
		for (const auto* Id : { TEXT("axe"), TEXT("hoe"), TEXT("pickaxe") })
		{
			TestTrue(Id, HeldItems::Find(Id)->bTwoHanded);
		}
		for (const auto* Id : { TEXT("watering_can"), TEXT("harvest_basket"), TEXT("seed_bag"), TEXT("fishing_rod") })
		{
			TestFalse(Id, HeldItems::Find(Id)->bTwoHanded);
		}
	});

	It("carries the basket and the seed bag in the left hand", [this]()
	{
		TestTrue(TEXT("Basket"), HeldItems::Find(TEXT("harvest_basket"))->Hand == EFarmerHand::Left);
		TestTrue(TEXT("Seed bag"), HeldItems::Find(TEXT("seed_bag"))->Hand == EFarmerHand::Left);
		TestTrue(TEXT("Axe"), HeldItems::Find(TEXT("axe"))->Hand == EFarmerHand::Right);
	});

	Describe("OffHandGrip", [this]()
	{
		// The shaft runs along Z from the leading hand at the origin.
		It("lays the free hand on the shaft where it is nearest", [this]()
		{
			const FTransform Free(FQuat::Identity, FVector(8.0, 0.0, 15.0));
			TestEqual(TEXT("Point"), HeldItems::OffHandGrip(FTransform::Identity, Free).GetLocation(), FVector(0.0, 0.0, 15.0));
		});

		It("keeps it clear of the leading fist and within a spread of the arms", [this]()
		{
			const FTransform Below(FQuat::Identity, FVector(0.0, 0.0, -20.0));
			const FTransform Far(FQuat::Identity, FVector(0.0, 0.0, 80.0));
			TestEqual(TEXT("Nearest"), HeldItems::OffHandGrip(FTransform::Identity, Below).GetLocation().Z, 10.0);
			TestEqual(TEXT("Farthest"), HeldItems::OffHandGrip(FTransform::Identity, Far).GetLocation().Z, 22.0);
		});

		It("turns the knuckles along the shaft the short way", [this]()
		{
			const FTransform Free(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(150.0)), FVector(0.0, 0.0, 15.0));
			const auto Knuckles = HeldItems::OffHandGrip(FTransform::Identity, Free).GetUnitAxis(EAxis::Z);
			TestEqual(TEXT("Down the shaft"), Knuckles, -FVector::ZAxisVector);
		});
	});

	Describe("ReachWeight", [this]()
	{
		It("takes a reach the arm and wrist can make, and none that would stretch or wring them", [this]()
		{
			TestEqual(TEXT("Easy"), HeldItems::ReachWeight(0.7, 20.0), 1.f);
			TestEqual(TEXT("Straight arm"), HeldItems::ReachWeight(0.99, 0.0), 0.f);
			TestEqual(TEXT("Wrung wrist"), HeldItems::ReachWeight(0.7, 120.0), 0.f);
			const auto Fading = HeldItems::ReachWeight(0.94, 0.0);
			TestTrue(TEXT("Fading between"), Fading > 0.f && Fading < 1.f);
		});
	});

	Describe("RollToward", [this]()
	{
		It("turns the fist about the shaft to the side nearest the wrist's own", [this]()
		{
			const FQuat Neutral(FVector::ZAxisVector, FMath::DegreesToRadians(70.0));
			const auto Rolled = HeldItems::RollToward(FQuat::Identity, Neutral, FVector::ZAxisVector);
			TestTrue(TEXT("Onto it"), Rolled.Equals(Neutral, 1.e-4));
		});

		It("leaves the knuckles where they lie along the shaft", [this]()
		{
			const FQuat Neutral(FVector::XAxisVector, FMath::DegreesToRadians(50.0));
			const auto Rolled = HeldItems::RollToward(FQuat::Identity, Neutral, FVector::ZAxisVector);
			TestEqual(TEXT("Shaft"), Rolled.RotateVector(FVector::ZAxisVector), FVector::ZAxisVector);
		});
	});

	Describe("HangRotation", [this]()
	{
		It("swings the whole share about the bail", [this]()
		{
			// Down is +Y of the mesh; tipped 40 degrees about the bail, which runs along X.
			const auto Down = FVector::YAxisVector;
			const FQuat Tipped(FVector::XAxisVector, FMath::DegreesToRadians(40.0));
			const auto Hung = HeldItems::HangRotation(Tipped, FVector::XAxisVector, Down, 1.f);
			TestEqual(TEXT("Hangs"), Hung.RotateVector(FVector::YAxisVector), Down);
		});

		It("takes out half as much of a tip that would turn the bail", [this]()
		{
			const FQuat Tipped(FVector::ZAxisVector, FMath::DegreesToRadians(40.0));
			const auto Hung = HeldItems::HangRotation(Tipped, FVector::XAxisVector, FVector::YAxisVector, 1.f);
			const auto Left = FMath::RadiansToDegrees(FMath::Acos(Hung.RotateVector(FVector::YAxisVector).Y));
			TestTrue(FString::Printf(TEXT("%.1f degrees left"), Left), FMath::Abs(Left - 20.0) < 0.5);
		});
	});

	// The fingers in the evaluated pose, on a real body and anim blueprint.
	Describe("the evaluated pose", [this]()
	{
		const auto Check = [this](bool bInAction)
		{
			auto* Mesh = LoadObject<USkeletalMesh>(nullptr,
				TEXT("/Game/ChillFarmGame/Characters/TripoGirlFarmer/SK_GirlFarmer_Torso.SK_GirlFarmer_Torso"));
			auto* AnimClass = LoadClass<UAnimInstance>(nullptr,
				TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/ABP_Farmer_Stylized.ABP_Farmer_Stylized_C"));
			const auto* Clip = LoadObject<UAnimSequence>(nullptr,
				TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/A_Farmer_Grip_GirlFarmer.A_Farmer_Grip_GirlFarmer"));
			if (!TestNotNull(TEXT("Body"), Mesh) || !TestNotNull(TEXT("Anim blueprint"), AnimClass)
				|| !TestNotNull(TEXT("Grip clip"), Clip)) return;

			FFarmerTestWorld Test;
			auto* Actor = Test.World->SpawnActor<AActor>();
			auto* Body = NewObject<USkeletalMeshComponent>(Actor);
			Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Actor->SetRootComponent(Body);
			Body->SetSkeletalMeshAsset(Mesh);
			Body->SetAnimInstanceClass(AnimClass);
			Body->RegisterComponent();
			auto* Held = NewObject<UHeldToolComponent>(Actor);
			Held->SetupAttachment(Body);
			Held->RegisterComponent();
			Held->ForceItem(FName(TEXT("watering_can")));
			Test.Advance(0.5f);

			auto* Anim = Cast<UFarmerAnimInstance>(Body->GetAnimInstance());
			if (!TestNotNull(TEXT("Farmer anim instance"), Anim)) return;
			if (bInAction)
			{
				TestTrue(TEXT("Action plays"), Anim->PlayFarmAction(TileFarming::EFarmAction::Water));
				Test.Advance(0.4f);
				TestTrue(TEXT("Still playing"), Anim->GetActingTool().IsSet());
			}

			const auto Pose = Body->GetBoneSpaceTransforms();
			for (const auto* Name : { TEXT("index_01_r"), TEXT("index_02_r"), TEXT("middle_02_r") })
			{
				const int32 Index = Mesh->GetRefSkeleton().FindBoneIndex(Name);
				const int32 SkeletonIndex = Mesh->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(Name);
				if (!TestTrue(Name, Pose.IsValidIndex(Index) && SkeletonIndex != INDEX_NONE)) continue;

				FTransform Closed;
				Clip->GetBoneTransform(Closed, FSkeletonPoseBoneIndex(SkeletonIndex), FAnimExtractContext(0.0), false);
				const auto Off = FMath::RadiansToDegrees(Pose[Index].GetRotation().AngularDistance(Closed.GetRotation()));
				TestTrue(FString::Printf(TEXT("%s closed, %.1f degrees off"), Name, Off), Off < 1.0);
			}
		};

		It("closes the holding hand at rest", [Check]() { Check(false); });
		It("keeps it closed while an action clip plays", [Check]() { Check(true); });

		It("carries the basket clear of the clothes and legs at rest", [this]()
		{
			for (const auto* Model : { TEXT("YoungFarmer"), TEXT("GirlFarmer"), TEXT("BeardedFarmer") })
			{
				const auto Part = [Model](const TCHAR* InSlot)
				{
					return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(
						TEXT("/Game/ChillFarmGame/Characters/Tripo%s/SK_%s_%s.SK_%s_%s"), Model, Model, InSlot, Model, InSlot));
				};
				auto* AnimClass = LoadClass<UAnimInstance>(nullptr,
					TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/ABP_Farmer_Stylized.ABP_Farmer_Stylized_C"));
				if (!TestNotNull(TEXT("Torso"), Part(TEXT("Torso"))) || !TestNotNull(TEXT("Legs"), Part(TEXT("Legs")))
					|| !TestNotNull(TEXT("Anim blueprint"), AnimClass)) return;

				FFarmerTestWorld Test;
				auto* Actor = Test.World->SpawnActor<AActor>();
				auto* Body = NewObject<USkeletalMeshComponent>(Actor);
				Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				// As on the character: the mesh faces the actor's +Y, so it is turned, and the basket tips by the actor.
				auto* Root = NewObject<USceneComponent>(Actor);
				Actor->SetRootComponent(Root);
				Root->RegisterComponent();
				Body->SetupAttachment(Root);
				Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
				Body->SetSkeletalMeshAsset(Part(TEXT("Torso")));
				Body->SetAnimInstanceClass(AnimClass);
				Body->RegisterComponent();
				auto* Legs = NewObject<USkeletalMeshComponent>(Actor);
				Legs->SetupAttachment(Body);
				Legs->SetSkeletalMeshAsset(Part(TEXT("Legs")));
				Legs->RegisterComponent();
				Legs->SetLeaderPoseComponent(Body);
				auto* Held = NewObject<UHeldToolComponent>(Actor);
				Held->SetupAttachment(Body);
				Held->RegisterComponent();
				Held->ForceItem(FName(TEXT("harvest_basket")));
				// Long enough for the arm to have moved out.
				Test.Advance(1.f);

				USkeletalMeshComponent* Parts[] = { Body, Legs };
				const auto Gap = FarmerClearance::Gap(*Held, Parts, TEXT("_l"));
				const auto Where = FString::Printf(TEXT("%s: %.1f cm"), Model, FMath::Min(Gap, 100.f));
				AddInfo(Where);
				TestTrue(Where, Gap > 1.f);
			}
		});

		It("lays the free hand on the shaft through a hoe swing", [this]()
		{
			for (const auto* Model : { TEXT("YoungFarmer"), TEXT("GirlFarmer"), TEXT("BeardedFarmer") })
			{
				auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(
					TEXT("/Game/ChillFarmGame/Characters/Tripo%s/SK_%s_Torso.SK_%s_Torso"), Model, Model, Model));
				auto* AnimClass = LoadClass<UAnimInstance>(nullptr,
					TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/ABP_Farmer_Stylized.ABP_Farmer_Stylized_C"));
				if (!TestNotNull(TEXT("Body"), Mesh) || !TestNotNull(TEXT("Anim blueprint"), AnimClass)) return;

				for (const auto Share : { 0.35f, 0.6f })
				{
					FFarmerTestWorld Test;
					auto* Actor = Test.World->SpawnActor<AActor>();
					auto* Body = NewObject<USkeletalMeshComponent>(Actor);
					Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
					Actor->SetRootComponent(Body);
					Body->SetSkeletalMeshAsset(Mesh);
					Body->SetAnimInstanceClass(AnimClass);
					Body->RegisterComponent();
					auto* Held = NewObject<UHeldToolComponent>(Actor);
					Held->SetupAttachment(Body);
					Held->RegisterComponent();
					Held->ForceItem(FName(TEXT("hoe")));
					Test.Advance(0.5f);

					auto* Anim = Cast<UFarmerAnimInstance>(Body->GetAnimInstance());
					if (!TestNotNull(TEXT("Farmer anim instance"), Anim)) return;
					Anim->PlayFarmAction(TileFarming::EFarmAction::Till);
					auto* Montage = Anim->GetCurrentActiveMontage();
					if (!TestNotNull(TEXT("Swing"), Montage)) return;
					Anim->Montage_SetPosition(Montage, Montage->GetPlayLength() * Share);
					Anim->Montage_SetPlayRate(Montage, 0.0001f);
					Test.Advance(0.4f);

					const auto* Clip = LoadObject<UAnimSequence>(nullptr, *FString::Printf(
						TEXT("/Game/ChillFarmGame/Characters/Farmer/Animations/A_Farmer_Grip_%s.A_Farmer_Grip_%s"), Model, Model));
					if (!TestNotNull(TEXT("Grip clip"), Clip)) return;
					const auto Pose = Body->GetBoneSpaceTransforms();
					for (const auto* Name : { TEXT("index_01_r"), TEXT("index_02_r"), TEXT("pinky_02_r"),
						TEXT("index_01_l"), TEXT("index_02_l"), TEXT("pinky_02_l") })
					{
						const int32 Index = Mesh->GetRefSkeleton().FindBoneIndex(Name);
						const int32 SkeletonIndex = Mesh->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(Name);
						if (!TestTrue(Name, Pose.IsValidIndex(Index) && SkeletonIndex != INDEX_NONE)) continue;

						FTransform Closed;
						Clip->GetBoneTransform(Closed, FSkeletonPoseBoneIndex(SkeletonIndex), FAnimExtractContext(0.0), false);
						const auto Open = FMath::RadiansToDegrees(Pose[Index].GetRotation().AngularDistance(Closed.GetRotation()));
						TestTrue(FString::Printf(TEXT("%s at %.2f: %s %.1f degrees off"), Model, Share, Name, Open), Open < 1.0);
					}

					const auto Main = Body->GetSocketTransform(TEXT("hand_r_tool"), RTS_Component);
					const auto Free = Body->GetSocketTransform(TEXT("hand_l_tool"), RTS_Component);
					const auto Shaft = Main.GetUnitAxis(EAxis::Z);
					const auto Between = Free.GetLocation() - Main.GetLocation();
					const auto Along = FVector::DotProduct(Between, Shaft);
					const auto Off = (Between - Shaft * Along).Size();
					const auto Shoulder = Body->GetSocketTransform(TEXT("upperarm_l"), RTS_Component).GetLocation();
					const auto Elbow = Body->GetSocketTransform(TEXT("lowerarm_l"), RTS_Component).GetLocation();
					const auto Wrist = Body->GetSocketTransform(TEXT("hand_l"), RTS_Component).GetLocation();
					const auto Stretch = FVector::Dist(Shoulder, Wrist)
						/ (FVector::Dist(Shoulder, Elbow) + FVector::Dist(Elbow, Wrist));
					const auto Where = FString::Printf(TEXT("%s at %.2f: %.1f cm off the shaft, %.1f cm along, arm %.2f"),
						Model, Share, Off, Along, Stretch);
					AddInfo(Where);
					TestTrue(Where, Off < 1.0 && Along > 9.0 && Along < 23.0);
				}
			}
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
