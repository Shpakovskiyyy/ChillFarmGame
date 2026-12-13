// One jar of preserves: fill it, wait nights, take it out.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "PreserveJar.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FPreserveJarSpec, "ChillFarmGame.Farming.PreserveJar", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FPreserveJarSpec)

void FPreserveJarSpec::Define()
{
	Describe("Fill", [this]()
	{
		It("fills an empty jar with a price above 0, and only once", [this]()
		{
			auto Jar = FPreserveJar{};
			TestTrue(TEXT("First fill"), PreserveJar::Fill(Jar, 40));
			TestEq(*this, TEXT("Nights left"), Jar.NightsLeft, 3);
			TestFalse(TEXT("Second fill"), PreserveJar::Fill(Jar, 40));
			TestEq(*this, TEXT("Nights unchanged"), Jar.NightsLeft, 3);
		});

		It("refuses a jar with no base price", [this]()
		{
			auto Jar = FPreserveJar{};
			TestFalse(TEXT("Zero price"), PreserveJar::Fill(Jar, 0));
			TestFalse(TEXT("Jar stays empty"), Jar.bFull);
			TestEq(*this, TEXT("No nights left"), Jar.NightsLeft, 0);
		});
	});

	Describe("Ready and TakeOut", [this]()
	{
		It("needs the full 3 nights before a jar can be taken out", [this]()
		{
			auto Jar = FPreserveJar{};
			PreserveJar::Fill(Jar, 40);

			PreserveJar::PassNight(Jar);
			PreserveJar::PassNight(Jar);
			TestFalse(TEXT("After 2 nights"), PreserveJar::IsReady(Jar));
			TestEq(*this, TEXT("TakeOut before ready"), PreserveJar::TakeOut(Jar), 0);
			TestTrue(TEXT("Still full"), Jar.bFull);

			PreserveJar::PassNight(Jar);
			TestTrue(TEXT("After 3 nights"), PreserveJar::IsReady(Jar));
			TestEq(*this, TEXT("TakeOut ready"), PreserveJar::TakeOut(Jar), 130);

			TestFalse(TEXT("Jar is empty"), Jar.bFull);
			TestEq(*this, TEXT("TakeOut again"), PreserveJar::TakeOut(Jar), 0);
			TestTrue(TEXT("Refill after take out"), PreserveJar::Fill(Jar, 40));
		});

		It("never counts an empty jar down", [this]()
		{
			auto Jar = FPreserveJar{};
			PreserveJar::PassNight(Jar);
			PreserveJar::PassNight(Jar);
			TestFalse(TEXT("Not full"), Jar.bFull);
			TestEq(*this, TEXT("No nights left"), Jar.NightsLeft, 0);
			TestEq(*this, TEXT("TakeOut"), PreserveJar::TakeOut(Jar), 0);
		});

		It("does not count a night twice into the negative", [this]()
		{
			auto Jar = FPreserveJar{};
			PreserveJar::Fill(Jar, 10);
			for (int32 i = 0; i < 10; ++i) PreserveJar::PassNight(Jar);
			TestEq(*this, TEXT("Nights left"), Jar.NightsLeft, 0);
			TestTrue(TEXT("Ready"), PreserveJar::IsReady(Jar));
			TestEq(*this, TEXT("TakeOut"), PreserveJar::TakeOut(Jar), 70);
		});
	});
}

#endif
