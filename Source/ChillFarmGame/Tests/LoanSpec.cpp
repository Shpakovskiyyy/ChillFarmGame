// A farm loan: borrow against a debt, then pay it back.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Loan.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FLoanSpec, "ChillFarmGame.Farming.Loan", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FLoanSpec)

void FLoanSpec::Define()
{
	Describe("Borrow", [this]()
	{
		It("takes 1000 for a debt of 1100 when there is no debt", [this]()
		{
			int32 Debt = 0;
			int32 Money = 0;
			TestTrue(TEXT("Borrow 1000"), Loan::Borrow(Debt, Money, 1000));
			TestEq(*this, TEXT("Money after borrowing"), Money, 1000);
			TestEq(*this, TEXT("Debt after borrowing"), Debt, 1100);
		});

		It("refuses a second loan while a debt stands", [this]()
		{
			int32 Debt = 0;
			int32 Money = 0;
			Loan::Borrow(Debt, Money, 1000);
			TestFalse(TEXT("Borrow again"), Loan::Borrow(Debt, Money, 1000));
			TestEq(*this, TEXT("Money unchanged"), Money, 1000);
			TestEq(*this, TEXT("Debt unchanged"), Debt, 1100);
		});

		It("refuses 0, MaxAmount + 1 and negative amounts", [this]()
		{
			int32 Debt = 0;
			int32 Money = 0;
			TestFalse(TEXT("Borrow 0"), Loan::Borrow(Debt, Money, 0));
			TestFalse(TEXT("Borrow MaxAmount + 1"), Loan::Borrow(Debt, Money, Loan::MaxAmount + 1));
			TestFalse(TEXT("Borrow -100"), Loan::Borrow(Debt, Money, -100));
			TestEq(*this, TEXT("Money untouched"), Money, 0);
			TestEq(*this, TEXT("Debt untouched"), Debt, 0);
		});

		It("rounds the interest up: 5 becomes a debt of 6", [this]()
		{
			int32 Debt = 0;
			int32 Money = 0;
			TestTrue(TEXT("Borrow 5"), Loan::Borrow(Debt, Money, 5));
			TestEq(*this, TEXT("Money"), Money, 5);
			TestEq(*this, TEXT("Debt"), Debt, 6);
		});

		It("takes the limits 1 and MaxAmount", [this]()
		{
			int32 Debt = 0;
			int32 Money = 0;
			TestTrue(TEXT("Borrow 1"), Loan::Borrow(Debt, Money, 1));
			TestEq(*this, TEXT("Debt of 1"), Debt, 2);
			TestEq(*this, TEXT("Money of 1"), Money, 1);

			Debt = 0;
			Money = 0;
			TestTrue(TEXT("Borrow MaxAmount"), Loan::Borrow(Debt, Money, Loan::MaxAmount));
			TestEq(*this, TEXT("Debt of MaxAmount"), Debt, Loan::MaxAmount + Loan::MaxAmount / 10);
			TestEq(*this, TEXT("Money of MaxAmount"), Money, Loan::MaxAmount);
		});
	});

	Describe("Repay", [this]()
	{
		It("pays at most the money on hand", [this]()
		{
			int32 Debt = 1100;
			int32 Money = 300;
			TestEq(*this, TEXT("Paid"), Loan::Repay(Debt, Money, 500), 300);
			TestEq(*this, TEXT("Debt"), Debt, 800);
			TestEq(*this, TEXT("Money"), Money, 0);
		});

		It("pays at most the debt", [this]()
		{
			int32 Debt = 100;
			int32 Money = 500;
			TestEq(*this, TEXT("Paid"), Loan::Repay(Debt, Money, 400), 100);
			TestEq(*this, TEXT("Debt"), Debt, 0);
			TestEq(*this, TEXT("Money"), Money, 400);
		});

		It("pays 0 for a negative amount", [this]()
		{
			int32 Debt = 1100;
			int32 Money = 300;
			TestEq(*this, TEXT("Paid"), Loan::Repay(Debt, Money, -5), 0);
			TestEq(*this, TEXT("Debt"), Debt, 1100);
			TestEq(*this, TEXT("Money"), Money, 300);
		});

		It("pays 0 when there is no debt or no money", [this]()
		{
			int32 Debt = 0;
			int32 Money = 300;
			TestEq(*this, TEXT("No debt"), Loan::Repay(Debt, Money, 100), 0);
			TestEq(*this, TEXT("Money untouched"), Money, 300);

			Debt = 100;
			Money = 0;
			TestEq(*this, TEXT("No money"), Loan::Repay(Debt, Money, 100), 0);
			TestEq(*this, TEXT("Debt untouched"), Debt, 100);
		});

		It("pays exactly the amount when it fits", [this]()
		{
			int32 Debt = 500;
			int32 Money = 500;
			TestEq(*this, TEXT("Paid"), Loan::Repay(Debt, Money, 400), 400);
			TestEq(*this, TEXT("Debt"), Debt, 100);
			TestEq(*this, TEXT("Money"), Money, 100);
		});
	});
}

#endif
