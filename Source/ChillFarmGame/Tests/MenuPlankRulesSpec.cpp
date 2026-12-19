// How the planks of the main menu signpost move.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "MenuPlankRules.h"

using namespace MenuPlankRules;

BEGIN_DEFINE_SPEC(FMenuPlankRulesSpec, "ChillFarmGame.UI.MenuPlank", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMenuPlankRulesSpec)

void FMenuPlankRulesSpec::Define()
{
	Describe("GetState", [this]()
	{
		It("is disabled whatever the mouse does", [this]()
		{
			TestEqual(TEXT("Hovered"), GetState(false, true, true), EPlankState::Disabled);
			TestEqual(TEXT("Away"), GetState(false, false, false), EPlankState::Disabled);
		});

		It("is normal, hover or pressed for an enabled plank", [this]()
		{
			TestEqual(TEXT("Away"), GetState(true, false, false), EPlankState::Normal);
			TestEqual(TEXT("Over"), GetState(true, true, false), EPlankState::Hover);
			TestEqual(TEXT("Held"), GetState(true, true, true), EPlankState::Pressed);
		});

		It("is not pressed once the cursor leaves while the button is held", [this]()
		{
			TestEqual(TEXT("Left"), GetState(true, false, true), EPlankState::Normal);
		});
	});

	Describe("GetTargetPose", [this]()
	{
		It("rests in the normal and disabled states", [this]()
		{
			TestEqual(TEXT("Normal"), GetTargetPose(EPlankState::Normal), FPlankPose());
			TestEqual(TEXT("Disabled"), GetTargetPose(EPlankState::Disabled), FPlankPose());
		});

		It("tilts and swings out on hover", [this]()
		{
			const auto Pose = GetTargetPose(EPlankState::Hover);
			TestEqual(TEXT("Roll"), Pose.Roll, 4.f);
			TestEqual(TEXT("Push"), Pose.Push, -3.f);
			TestEqual(TEXT("Drop"), Pose.Drop, 0.f);
		});

		It("pushes in and lowers when pressed", [this]()
		{
			const auto Pose = GetTargetPose(EPlankState::Pressed);
			TestEqual(TEXT("Roll"), Pose.Roll, 0.f);
			TestEqual(TEXT("Push"), Pose.Push, 6.f);
			TestEqual(TEXT("Drop"), Pose.Drop, 4.f);
		});
	});

	Describe("Approach", [this]()
	{
		It("changes nothing without time", [this]()
		{
			const FPlankPose Start{ 1.f, 2.f, 3.f };
			TestEqual(TEXT("Zero"), Approach(Start, GetTargetPose(EPlankState::Pressed), 0.f), Start);
			TestEqual(TEXT("Negative"), Approach(Start, GetTargetPose(EPlankState::Pressed), -1.f), Start);
		});

		It("moves towards the target without overshooting", [this]()
		{
			const auto Target = GetTargetPose(EPlankState::Hover);
			auto Pose = FPlankPose();
			for (int32 Step = 0; Step < 200; ++Step)
			{
				Pose = Approach(Pose, Target, 1.f / 60.f);
				if (Pose.Roll < 0.f || Pose.Roll > Target.Roll + UE_KINDA_SMALL_NUMBER) { AddError(TEXT("Roll left its range")); return; }
				if (Pose.Push > 0.f || Pose.Push < Target.Push - UE_KINDA_SMALL_NUMBER) { AddError(TEXT("Push left its range")); return; }
			}
			TestEqual(TEXT("Roll arrived"), Pose.Roll, Target.Roll, 0.01f);
			TestEqual(TEXT("Push arrived"), Pose.Push, Target.Push, 0.01f);
		});

		It("covers the same way in one big step as in many small ones", [this]()
		{
			const auto Target = GetTargetPose(EPlankState::Pressed);
			const auto Once = Approach(FPlankPose(), Target, 0.1f);
			auto Many = FPlankPose();
			for (int32 Step = 0; Step < 10; ++Step) Many = Approach(Many, Target, 0.01f);
			TestEqual(TEXT("Roll"), Many.Roll, Once.Roll, 0.001f);
			TestEqual(TEXT("Push"), Many.Push, Once.Push, 0.001f);
			TestEqual(TEXT("Drop"), Many.Drop, Once.Drop, 0.001f);
		});

		It("gets most of the way in a tenth of a second", [this]()
		{
			const auto Pose = Approach(FPlankPose(), GetTargetPose(EPlankState::Pressed), 0.1f);
			TestTrue(TEXT("Over three quarters"), Pose.Push > 0.75f * PressedPush);
			TestTrue(TEXT("Not there yet"), Pose.Push < PressedPush);
		});
	});

	Describe("GetLadderPoses", [this]()
	{
		It("gives nothing for no planks and the own pose for one", [this]()
		{
			TestEqual(TEXT("None"), GetLadderPoses({}).Num(), 0);
			const FPlankPose Own{ 4.f, -3.f, 0.f };
			const TArray<FPlankPose> One{ Own };
			TestEqual(TEXT("One"), GetLadderPoses(One)[0], Own);
		});

		It("moves only the planks below a plank that is pressed", [this]()
		{
			const TArray<FPlankPose> Own{ FPlankPose(), FPlankPose(), GetTargetPose(EPlankState::Pressed), FPlankPose() };
			const auto Poses = GetLadderPoses(Own);
			TestEqual(TEXT("Top stays"), Poses[0], FPlankPose());
			TestEqual(TEXT("Second stays"), Poses[1], FPlankPose());
			TestEqual(TEXT("Third own pose"), Poses[2], Own[2]);
			TestEqual(TEXT("Fourth is dragged down in full"), Poses[3].Drop, 4.f);
			TestEqual(TEXT("Fourth is pushed in by half"), Poses[3].Push, 3.f);
		});

		It("tilts the planks below a hovered one by half, a quarter, and so on", [this]()
		{
			const TArray<FPlankPose> Own{ GetTargetPose(EPlankState::Hover), FPlankPose(), FPlankPose() };
			const auto Poses = GetLadderPoses(Own);
			TestEqual(TEXT("Hovered"), Poses[0].Roll, 4.f);
			TestEqual(TEXT("Next"), Poses[1].Roll, 2.f);
			TestEqual(TEXT("After"), Poses[2].Roll, 1.f);
		});

		It("adds the own pose to what is carried", [this]()
		{
			const TArray<FPlankPose> Own{ GetTargetPose(EPlankState::Pressed), GetTargetPose(EPlankState::Pressed) };
			const auto Poses = GetLadderPoses(Own);
			TestEqual(TEXT("Drop adds up"), Poses[1].Drop, 8.f);
			TestEqual(TEXT("Push adds half"), Poses[1].Push, 9.f);
		});
	});

	Describe("ShouldActivate", [this]()
	{
		It("clicks when pressed and released on the same enabled plank", [this]()
		{
			TestTrue(TEXT("Same"), ShouldActivate(2, 2, true));
		});

		It("does not click when released elsewhere, off the signpost or without a press", [this]()
		{
			TestFalse(TEXT("Other plank"), ShouldActivate(2, 1, true));
			TestFalse(TEXT("Off"), ShouldActivate(2, INDEX_NONE, true));
			TestFalse(TEXT("No press"), ShouldActivate(INDEX_NONE, INDEX_NONE, true));
		});

		It("does not click a disabled plank", [this]()
		{
			TestFalse(TEXT("Disabled"), ShouldActivate(0, 0, false));
		});
	});
}

#endif
