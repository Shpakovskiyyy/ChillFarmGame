// The farmer's gold wallet.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Wallet.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FWalletSpec, "ChillFarmGame.Farmer.Wallet", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FWalletSpec)

void FWalletSpec::Define()
{
	Describe("Earn", [this]()
	{
		It("ignores an amount of 0 or less", [this]()
		{
			FWallet Wallet;
			Wallet.Earn(100);
			const int32 Before = Wallet.Gold;
			Wallet.Earn(0);
			TestEq(*this, TEXT("Earn(0)"), Wallet.Gold, Before);
			Wallet.Earn(-10);
			TestEq(*this, TEXT("Earn(-10)"), Wallet.Gold, Before);
		});

		It("caps the gold at the cap", [this]()
		{
			FWallet Wallet;
			Wallet.Earn(2000000000);
			TestEq(*this, TEXT("Capped earn"), Wallet.Gold, FWallet::GoldCap);
		});

		It("caps a sum past the cap without overflowing", [this]()
		{
			FWallet Wallet;
			Wallet.Earn(FWallet::GoldCap - 1);
			Wallet.Earn(FWallet::GoldCap);
			TestEq(*this, TEXT("Sum clamped"), Wallet.Gold, FWallet::GoldCap);
		});
	});

	Describe("Spend", [this]()
	{
		It("fails for an amount of 0 or less", [this]()
		{
			FWallet Wallet;
			Wallet.Earn(100);
			TestFalse(TEXT("Spend(0)"), Wallet.Spend(0));
			TestEq(*this, TEXT("Gold after Spend(0)"), Wallet.Gold, 100);
			TestFalse(TEXT("Spend(-5)"), Wallet.Spend(-5));
			TestEq(*this, TEXT("Gold after Spend(-5)"), Wallet.Gold, 100);
		});

		It("fails for an amount above the gold held", [this]()
		{
			FWallet Wallet;
			Wallet.Earn(100);
			Wallet.Spend(30);
			TestEq(*this, TEXT("Gold after Spend(30)"), Wallet.Gold, 70);
			TestFalse(TEXT("Spend(71)"), Wallet.Spend(71));
			TestEq(*this, TEXT("Gold after failed Spend"), Wallet.Gold, 70);
		});

		It("empties a capped wallet", [this]()
		{
			FWallet Wallet;
			Wallet.Earn(2000000000);
			TestTrue(TEXT("Spend all"), Wallet.Spend(999999999));
			TestEq(*this, TEXT("Gold after spending the cap"), Wallet.Gold, 0);
		});
	});

	Describe("The examples from the task hold together", [this]()
	{
		It("walks the whole example in order", [this]()
		{
			FWallet Wallet;
			Wallet.Earn(100);
			TestEq(*this, TEXT("Start"), Wallet.Gold, 100);
			TestTrue(TEXT("Spend(30)"), Wallet.Spend(30));
			TestEq(*this, TEXT("After Spend(30)"), Wallet.Gold, 70);
			TestFalse(TEXT("Spend(71)"), Wallet.Spend(71));
			TestEq(*this, TEXT("After failed Spend(71)"), Wallet.Gold, 70);
			TestFalse(TEXT("Spend(0)"), Wallet.Spend(0));
			TestFalse(TEXT("Spend(-5)"), Wallet.Spend(-5));
			Wallet.Earn(-10);
			TestEq(*this, TEXT("After Earn(-10)"), Wallet.Gold, 70);
			Wallet.Earn(2000000000);
			TestEq(*this, TEXT("Capped"), Wallet.Gold, FWallet::GoldCap);
			TestTrue(TEXT("Spend the cap"), Wallet.Spend(999999999));
			TestEq(*this, TEXT("Empty"), Wallet.Gold, 0);
		});
	});
}

#endif
