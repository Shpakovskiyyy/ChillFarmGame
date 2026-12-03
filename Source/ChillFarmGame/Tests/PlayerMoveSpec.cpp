// Specs for switching between click paths, a held click and the movement keys (PlayerMoveRules), and
// for turning the keys into a direction relative to the camera. Pure logic, no world.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PlayerMoveRules.h"

using namespace PlayerMoveRules;

namespace PlayerMoveSpecPrivate
{
	constexpr float Short = 0.1f; // a click
	constexpr float Long = 0.6f;  // a held click
	const FVector2D KeysForward(0.0, 1.0);

	FMoveMachine Clicked()
	{
		FMoveMachine Machine(0.3f);
		Machine.OnClickStarted();
		Machine.OnClickHeld(Short);
		Machine.OnClickReleased(Short);
		return Machine;
	}

	FString ModeName(EMoveMode InMode)
	{
		switch (InMode)
		{
			case EMoveMode::Idle:         return TEXT("Idle");
			case EMoveMode::Path:         return TEXT("Path");
			case EMoveMode::FollowCursor: return TEXT("FollowCursor");
			case EMoveMode::Direct:       return TEXT("Direct");
		}
		return TEXT("?");
	}
}

BEGIN_DEFINE_SPEC(FPlayerMoveSpec, "ChillFarmGame.Player.Move", TileTestUtils::SpecFlags)
	void TestMode(const TCHAR* InWhat, const FMoveMachine& InMachine, EMoveMode InExpected)
	{
		TestEqual(InWhat, PlayerMoveSpecPrivate::ModeName(InMachine.GetMode()), PlayerMoveSpecPrivate::ModeName(InExpected));
	}
END_DEFINE_SPEC(FPlayerMoveSpec)

void FPlayerMoveSpec::Define()
{
	using namespace PlayerMoveSpecPrivate;

	Describe("Clicks", [this]()
	{
		It("a short click starts a path once, on release", [this]()
		{
			FMoveMachine Machine(0.3f);
			TestTrue(TEXT("pressing does nothing yet"), Machine.OnClickStarted() == FMoveCommand{});
			TestTrue(TEXT("holding briefly does nothing yet"), Machine.OnClickHeld(Short) == FMoveCommand{});
			const FMoveCommand Release = Machine.OnClickReleased(Short);
			TestTrue(TEXT("releasing starts the path"), Release.bStartPath);
			TestFalse(TEXT("nothing to stop"), Release.bStopPath);
			TestMode(TEXT("pathing"), Machine, EMoveMode::Path);
		});

		It("a held click follows the cursor, stopping a path first, and goes idle on release", [this]()
		{
			FMoveMachine Machine = Clicked();
			Machine.OnClickStarted();
			const FMoveCommand Held = Machine.OnClickHeld(Long);
			TestTrue(TEXT("the path stops"), Held.bStopPath);
			TestMode(TEXT("following"), Machine, EMoveMode::FollowCursor);
			TestTrue(TEXT("holding on stops nothing more"), Machine.OnClickHeld(Long + 0.1f) == FMoveCommand{});
			const FMoveCommand Release = Machine.OnClickReleased(Long + 0.2f);
			TestFalse(TEXT("no path after a long press"), Release.bStartPath);
			TestMode(TEXT("idle"), Machine, EMoveMode::Idle);
		});

		It("a new click while pathing starts a new path", [this]()
		{
			FMoveMachine Machine = Clicked();
			Machine.OnClickStarted();
			TestTrue(TEXT("new path"), Machine.OnClickReleased(Short).bStartPath);
			TestMode(TEXT("still pathing"), Machine, EMoveMode::Path);
		});

		It("goes idle when the path ends, and only then", [this]()
		{
			FMoveMachine Machine = Clicked();
			Machine.OnPathEnded();
			TestMode(TEXT("arrived"), Machine, EMoveMode::Idle);

			Machine.OnKeys(KeysForward);
			Machine.OnPathEnded();
			TestMode(TEXT("a stale path end does not stop the keys"), Machine, EMoveMode::Direct);
		});

		It("a cancelled click ends a follow, and the next press does not walk at once", [this]()
		{
			FMoveMachine Machine(0.3f);
			Machine.OnClickStarted();
			Machine.OnClickHeld(Long);
			TestMode(TEXT("following"), Machine, EMoveMode::FollowCursor);
			TestTrue(TEXT("cancelling orders nothing"), Machine.OnClickCancelled() == FMoveCommand{});
			TestMode(TEXT("idle after the cancel"), Machine, EMoveMode::Idle);

			Machine.OnClickStarted();
			TestTrue(TEXT("a brief hold does nothing"), Machine.OnClickHeld(Short) == FMoveCommand{});
			TestMode(TEXT("not following yet"), Machine, EMoveMode::Idle);
		});

		It("a cancelled click leaves a path walking, and forgets a swallowed click", [this]()
		{
			FMoveMachine Machine = Clicked();
			Machine.OnClickStarted();
			TestTrue(TEXT("no stop, no new path"), Machine.OnClickCancelled() == FMoveCommand{});
			TestMode(TEXT("still pathing"), Machine, EMoveMode::Path);

			FMoveMachine Keys(0.3f);
			Keys.OnKeys(KeysForward);
			Keys.OnClickStarted();
			Keys.OnClickCancelled();
			Keys.OnKeys(FVector2D::ZeroVector);
			Keys.OnClickStarted();
			TestTrue(TEXT("the next click paths"), Keys.OnClickReleased(Short).bStartPath);
		});
	});

	Describe("Keys", [this]()
	{
		It("cancel a click path", [this]()
		{
			FMoveMachine Machine = Clicked();
			const FMoveCommand Command = Machine.OnKeys(KeysForward);
			TestTrue(TEXT("the path stops"), Command.bStopPath);
			TestMode(TEXT("walking directly"), Machine, EMoveMode::Direct);
			TestFalse(TEXT("held keys do not stop it again"), Machine.OnKeys(KeysForward).bStopPath);
		});

		It("take over from a held click without a path to stop", [this]()
		{
			FMoveMachine Machine(0.3f);
			Machine.OnClickStarted();
			Machine.OnClickHeld(Long);
			const FMoveCommand Command = Machine.OnKeys(KeysForward);
			TestFalse(TEXT("no path was running"), Command.bStopPath);
			TestMode(TEXT("walking directly"), Machine, EMoveMode::Direct);
			TestTrue(TEXT("the click's release does nothing"), Machine.OnClickReleased(Long) == FMoveCommand{});
			TestMode(TEXT("still direct"), Machine, EMoveMode::Direct);
		});

		It("go idle when released, and a click afterwards paths again", [this]()
		{
			FMoveMachine Machine = Clicked();
			Machine.OnKeys(KeysForward);
			Machine.OnKeys(FVector2D::ZeroVector);
			TestMode(TEXT("idle after release"), Machine, EMoveMode::Idle);

			Machine.OnClickStarted();
			TestTrue(TEXT("pathing resumes"), Machine.OnClickReleased(Short).bStartPath);
			TestMode(TEXT("pathing"), Machine, EMoveMode::Path);
		});

		It("win over a click made while they are down, even once they are released", [this]()
		{
			FMoveMachine Machine(0.3f);
			Machine.OnKeys(KeysForward);
			Machine.OnClickStarted();
			TestTrue(TEXT("holding is ignored"), Machine.OnClickHeld(Long) == FMoveCommand{});
			Machine.OnKeys(FVector2D::ZeroVector);
			TestTrue(TEXT("the release of that click is ignored"), Machine.OnClickReleased(Short) == FMoveCommand{});
			TestMode(TEXT("idle"), Machine, EMoveMode::Idle);
		});

		It("release without having been pressed changes nothing", [this]()
		{
			FMoveMachine Machine = Clicked();
			TestTrue(TEXT("no command"), Machine.OnKeys(FVector2D::ZeroVector) == FMoveCommand{});
			TestMode(TEXT("still pathing"), Machine, EMoveMode::Path);
		});
	});

	Describe("KeysToWorld", [this]()
	{
		It("walks along the camera's forward and right", [this]()
		{
			TestTrue(TEXT("yaw 0, forward is +X"), KeysToWorld(KeysForward, 0.f).Equals(FVector(1.0, 0.0, 0.0), 1e-5));
			TestTrue(TEXT("yaw 0, right is +Y"), KeysToWorld(FVector2D(1.0, 0.0), 0.f).Equals(FVector(0.0, 1.0, 0.0), 1e-5));
			TestTrue(TEXT("yaw 90, forward is +Y"), KeysToWorld(KeysForward, 90.f).Equals(FVector(0.0, 1.0, 0.0), 1e-5));
			TestTrue(TEXT("yaw 90, right is -X"), KeysToWorld(FVector2D(1.0, 0.0), 90.f).Equals(FVector(-1.0, 0.0, 0.0), 1e-5));
		});

		It("matches the camera's own forward and right vectors at any yaw", [this]()
		{
			for (float Yaw = -180.f; Yaw <= 180.f; Yaw += 15.f)
			{
				const FRotator Camera(0.f, Yaw, 0.f);
				if (!TestTrue(FString::Printf(TEXT("forward at %.0f"), Yaw), KeysToWorld(KeysForward, Yaw).Equals(Camera.Vector(), 1e-4))) break;
				if (!TestTrue(FString::Printf(TEXT("right at %.0f"), Yaw), KeysToWorld(FVector2D(1.0, 0.0), Yaw).Equals(FRotationMatrix(Camera).GetUnitAxis(EAxis::Y), 1e-4))) break;
			}
		});

		It("is no faster on a diagonal, and keeps a gentle stick gentle", [this]()
		{
			TestEqual(TEXT("diagonal length"), KeysToWorld(FVector2D(1.0, 1.0), 30.f).Size(), 1.0, 1e-5);
			TestEqual(TEXT("half stick"), KeysToWorld(FVector2D(0.0, 0.5), 30.f).Size(), 0.5, 1e-5);
			TestTrue(TEXT("flat on the ground"), FMath::IsNearlyZero(KeysToWorld(FVector2D(0.7, -0.3), 123.f).Z));
		});
	});
}

#endif
