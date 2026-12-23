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

	Describe("Swing", [this]()
	{
		It("changes nothing without time", [this]()
		{
			const FPlankSpring Start{ { 1.f, 2.f, 3.f }, { 4.f, 5.f, 6.f } };
			const auto Target = GetTargetPose(EPlankState::Pressed);
			TestEqual(TEXT("Zero"), Swing(Start, Target, 0.f).Pose, Start.Pose);
			TestEqual(TEXT("Negative"), Swing(Start, Target, -1.f).Velocity, Start.Velocity);
		});

		It("swings past the target and settles on it", [this]()
		{
			const auto Target = GetTargetPose(EPlankState::Hover);
			FPlankSpring Spring;
			auto MaxRoll = 0.f;
			for (auto Step = 0; Step < 200; ++Step)
			{
				Spring = Swing(Spring, Target, 1.f / 60.f);
				MaxRoll = FMath::Max(MaxRoll, Spring.Pose.Roll);
			}
			TestTrue(TEXT("Went past"), MaxRoll > Target.Roll + 0.5f);
			TestTrue(TEXT("Not wildly"), MaxRoll < Target.Roll * 1.5f);
			TestEqual(TEXT("Roll arrived"), Spring.Pose.Roll, Target.Roll, 0.01f);
			TestEqual(TEXT("Push arrived"), Spring.Pose.Push, Target.Push, 0.01f);
		});

		It("covers the same way in one big step as in many small ones", [this]()
		{
			const FPlankSpring Start{ {}, { 40.f, -25.f, 0.f } };
			const auto Target = GetTargetPose(EPlankState::Hover);
			const auto Once = Swing(Start, Target, 0.1f);
			auto Many = Start;
			for (auto Step = 0; Step < 10; ++Step) Many = Swing(Many, Target, 0.01f);
			TestEqual(TEXT("Roll"), Many.Pose.Roll, Once.Pose.Roll, 0.001f);
			TestEqual(TEXT("Push"), Many.Pose.Push, Once.Pose.Push, 0.001f);
			TestEqual(TEXT("Roll speed"), Many.Velocity.Roll, Once.Velocity.Roll, 0.01f);
		});
	});

	Describe("GetKick", [this]()
	{
		It("tips and swings out when the cursor arrives", [this]()
		{
			const auto Kick = GetKick(EPlankState::Normal, EPlankState::Hover, { 0.f, 0.f, 0.5f });
			TestEqual(TEXT("Roll"), Kick.Roll, 40.f);
			TestEqual(TEXT("Push"), Kick.Push, -25.f);
		});

		It("varies in strength and can tip the other way", [this]()
		{
			TestEqual(TEXT("Strong"), GetKick(EPlankState::Normal, EPlankState::Hover, { 1.f, 0.f, 0.5f }).Roll, 52.f, 0.001f);
			TestEqual(TEXT("Weak"), GetKick(EPlankState::Normal, EPlankState::Hover, { -1.f, 0.f, 0.5f }).Roll, 28.f, 0.001f);
			TestEqual(TEXT("Reversed"), GetKick(EPlankState::Normal, EPlankState::Hover, { 0.f, 0.f, 0.1f }).Roll, -40.f);
		});

		It("twists towards either end on a press", [this]()
		{
			const auto Kick = GetKick(EPlankState::Hover, EPlankState::Pressed, { 0.f, -1.f, 1.f });
			TestEqual(TEXT("Roll"), Kick.Roll, -45.f);
			TestEqual(TEXT("Push"), Kick.Push, 20.f);
		});

		It("gives nothing on release or when the cursor leaves", [this]()
		{
			TestEqual(TEXT("Release"), GetKick(EPlankState::Pressed, EPlankState::Hover, { 1.f, 1.f, 0.f }), FPlankPose());
			TestEqual(TEXT("Leave"), GetKick(EPlankState::Hover, EPlankState::Normal, { 1.f, 1.f, 0.f }), FPlankPose());
		});
	});

	Describe("StepLadder", [this]()
	{
		// Long enough for every carried swing to die out.
		const auto Settle = [](const TArray<FPlankPose>& InOwn)
		{
			TArray<FPlankSpring> Carried;
			TArray<FPlankPose> Poses;
			for (auto Step = 0; Step < 300; ++Step) Poses = StepLadder(InOwn, Carried, 1.f / 60.f);
			return Poses;
		};

		It("gives nothing for no planks and the own pose for one", [this]()
		{
			TArray<FPlankSpring> Carried;
			TestEqual(TEXT("None"), StepLadder({}, Carried, 0.1f).Num(), 0);
			const TArray<FPlankPose> One{ { 4.f, -3.f, 0.f } };
			TestEqual(TEXT("One"), StepLadder(One, Carried, 0.1f)[0], One[0]);
		});

		It("drops the planks below at once and swings them later", [this]()
		{
			TArray<FPlankSpring> Carried;
			const TArray<FPlankPose> Own{ GetTargetPose(EPlankState::Pressed), FPlankPose() };
			const auto Poses = StepLadder(Own, Carried, 1.f / 60.f);
			TestEqual(TEXT("Drop"), Poses[1].Drop, 4.f);
			TestTrue(TEXT("Push lags"), Poses[1].Push > 0.f && Poses[1].Push < 1.f);
		});

		It("leaves the planks above a pressed one alone", [this, Settle]()
		{
			const auto Poses = Settle({ FPlankPose(), GetTargetPose(EPlankState::Pressed), FPlankPose() });
			TestEqual(TEXT("Top stays"), Poses[0], FPlankPose());
			TestEqual(TEXT("Below is pushed by half"), Poses[2].Push, 3.f, 0.01f);
		});

		It("settles at half, a quarter, and so on below a hovered plank", [this, Settle]()
		{
			const auto Poses = Settle({ GetTargetPose(EPlankState::Hover), FPlankPose(), FPlankPose() });
			TestEqual(TEXT("Next"), Poses[1].Roll, 2.f, 0.01f);
			TestEqual(TEXT("After"), Poses[2].Roll, 1.f, 0.01f);
		});
	});

	Describe("GetTargetLook", [this]()
	{
		It("leaves a plank at rest as painted", [this]()
		{
			TestTrue(TEXT("Normal"), GetTargetLook(EPlankState::Normal) == FPlankLook());
		});

		It("lights a hovered plank and darkens a pressed one", [this]()
		{
			const auto Hover = GetTargetLook(EPlankState::Hover);
			TestTrue(TEXT("Lighter"), Hover.Tint.R > 1.f && Hover.Glow > 0.f);
			TestEqual(TEXT("Taut"), Hover.Slack, 0.f);

			const auto Pressed = GetTargetLook(EPlankState::Pressed);
			TestTrue(TEXT("Darker"), Pressed.Tint.R < 1.f);
			TestTrue(TEXT("Tipped"), Pressed.Pitch > 0.f && Pressed.Slack > 0.f);
		});

		It("greys a disabled plank and slackens its ropes the most", [this]()
		{
			const auto Look = GetTargetLook(EPlankState::Disabled);
			TestTrue(TEXT("Grey"), Look.Grey > 0.5f);
			TestTrue(TEXT("Slack"), Look.Slack > GetTargetLook(EPlankState::Pressed).Slack);
		});
	});

	Describe("FadeLook", [this]()
	{
		It("ends at the target and does not depend on the step", [this]()
		{
			const auto Target = GetTargetLook(EPlankState::Pressed);
			const auto Once = FadeLook(FPlankLook(), Target, 0.1f);
			auto Stepped = FPlankLook();
			for (auto Step = 0; Step < 10; ++Step) Stepped = FadeLook(Stepped, Target, 0.01f);
			TestEqual(TEXT("Same"), Stepped.Pitch, Once.Pitch, 0.001f);
			TestEqual(TEXT("End"), FadeLook(FPlankLook(), Target, 5.f).Pitch, Target.Pitch, 0.001f);
		});

		It("does nothing without time passing", [this]()
		{
			const auto Look = FadeLook(FPlankLook(), GetTargetLook(EPlankState::Hover), 0.f);
			TestTrue(TEXT("Unchanged"), Look == FPlankLook());
		});
	});

	Describe("GetRopeTangents", [this]()
	{
		const FVector From(0.0, 0.0, 20.0);
		const FVector To(0.0, 0.0, 0.0);

		It("is straight without slack", [this, From, To]()
		{
			const auto Tangents = GetRopeTangents(From, To, FVector::RightVector, 0.f);
			TestEqual(TEXT("Start"), Tangents.Start, To - From);
			TestEqual(TEXT("End"), Tangents.End, To - From);
		});

		It("puts the middle of the rope off the straight line by the slack", [this, From, To]()
		{
			const auto Tangents = GetRopeTangents(From, To, FVector(0.0, 2.0, 0.0), 3.f);
			const auto Middle = FMath::CubicInterp(From, Tangents.Start, To, Tangents.End, 0.5);
			TestEqual(TEXT("Middle"), Middle, FVector(0.0, 3.0, 10.0));
		});

		It("bows a short rope by no more than a share of its length", [this, From, To]()
		{
			const auto Tangents = GetRopeTangents(From, To, FVector::RightVector, 100.f);
			const auto Middle = FMath::CubicInterp(From, Tangents.Start, To, Tangents.End, 0.5);
			TestEqual(TEXT("Middle"), Middle, FVector(0.0, 5.0, 10.0));
		});
	});

	Describe("GetSound", [this]()
	{
		It("knocks on a press and thuds on a disabled plank", [this]()
		{
			TestEqual(TEXT("Press"), GetSound(EPlankState::Hover, EPlankState::Pressed, true, 0.f), EPlankSound::Knock);
			TestEqual(TEXT("Dead"), GetSound(EPlankState::Disabled, EPlankState::Disabled, true, 0.f), EPlankSound::Thud);
		});

		It("creaks when the cursor arrives, but not again at once", [this]()
		{
			TestEqual(TEXT("Arrived"), GetSound(EPlankState::Normal, EPlankState::Hover, false, 1.f), EPlankSound::Creak);
			TestEqual(TEXT("Soon"), GetSound(EPlankState::Normal, EPlankState::Hover, false, 0.05f), EPlankSound::None);
		});

		It("is silent when the cursor stays, leaves, releases or is over a disabled plank", [this]()
		{
			TestEqual(TEXT("Stays"), GetSound(EPlankState::Hover, EPlankState::Hover, false, 1.f), EPlankSound::None);
			TestEqual(TEXT("Leaves"), GetSound(EPlankState::Hover, EPlankState::Normal, false, 1.f), EPlankSound::None);
			TestEqual(TEXT("Releases"), GetSound(EPlankState::Pressed, EPlankState::Hover, false, 1.f), EPlankSound::None);
			TestEqual(TEXT("Disabled"), GetSound(EPlankState::Disabled, EPlankState::Disabled, false, 1.f),
				EPlankSound::None);
		});

		It("varies the pitch a little", [this]()
		{
			TestEqual(TEXT("Middle"), GetSoundPitch(0.f), 1.f);
			TestEqual(TEXT("Low"), GetSoundPitch(-1.f), 0.93f, 0.001f);
			TestEqual(TEXT("High"), GetSoundPitch(1.f), 1.07f, 0.001f);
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
