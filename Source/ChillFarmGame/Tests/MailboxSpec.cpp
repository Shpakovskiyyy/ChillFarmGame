// The mailbox: sending letters and taking the arrived ones.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "Mailbox.h"

using namespace TileTestUtils;

namespace MailboxSpecPrivate
{
	// The ids still in the box, in order, as one readable string: "a/c/b", "" when empty.
	FString IdsIn(const TArray<FMailLetter>& InBox)
	{
		FString Result;
		for (const auto& Letter : InBox)
		{
			if (!Result.IsEmpty()) Result += TEXT("/");
			Result += Letter.Id;
		}
		return Result;
	}

	TArray<FMailLetter> MakeExampleBox()
	{
		TArray<FMailLetter> Box;
		Mailbox::Send(Box, TEXT("b"), 3);
		Mailbox::Send(Box, TEXT("a"), 2);
		Mailbox::Send(Box, TEXT("c"), 2);
		Mailbox::Send(Box, TEXT("d"), 9);
		return Box;
	}
}

using namespace MailboxSpecPrivate;

BEGIN_DEFINE_SPEC(FMailboxSpec, "ChillFarmGame.Farming.Mailbox", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FMailboxSpec)

void FMailboxSpec::Define()
{
	Describe("Send", [this]()
	{
		It("keeps distinct letters in the order they were sent", [this]()
		{
			TArray<FMailLetter> Box;
			TestTrue(TEXT("b day 3"), Mailbox::Send(Box, TEXT("b"), 3));
			TestTrue(TEXT("a day 2"), Mailbox::Send(Box, TEXT("a"), 2));
			TestTrue(TEXT("c day 2"), Mailbox::Send(Box, TEXT("c"), 2));
			TestTrue(TEXT("d day 9"), Mailbox::Send(Box, TEXT("d"), 9));
			TestEq(*this, TEXT("Box"), IdsIn(Box), FString(TEXT("b/a/c/d")));
		});

		It("refuses an id already in the box", [this]()
		{
			TArray<FMailLetter> Box = MakeExampleBox();
			TestFalse(TEXT("a again"), Mailbox::Send(Box, TEXT("a"), 5));
			TestFalse(TEXT("d again"), Mailbox::Send(Box, TEXT("d"), 1));
			TestEq(*this, TEXT("Box unchanged"), IdsIn(Box), FString(TEXT("b/a/c/d")));
		});

		It("refuses an empty id", [this]()
		{
			TArray<FMailLetter> Box;
			TestFalse(TEXT("Empty id"), Mailbox::Send(Box, TEXT(""), 1));
			TestEq(*this, TEXT("Box empty"), IdsIn(Box), FString());
		});
	});

	Describe("CountArrived", [this]()
	{
		It("counts letters whose day is today or earlier", [this]()
		{
			const TArray<FMailLetter> Box = MakeExampleBox();
			TestEq(*this, TEXT("Today 3"), Mailbox::CountArrived(Box, 3), 3);
			TestEq(*this, TEXT("Today 2"), Mailbox::CountArrived(Box, 2), 2);
			TestEq(*this, TEXT("Today 1"), Mailbox::CountArrived(Box, 1), 0);
			TestEq(*this, TEXT("Today 9"), Mailbox::CountArrived(Box, 9), 4);
			TestEq(*this, TEXT("Today 0"), Mailbox::CountArrived(Box, 0), 0);
			TestEq(*this, TEXT("Today -1"), Mailbox::CountArrived(Box, -1), 0);
		});

		It("counts 0 in an empty box", [this]()
		{
			const TArray<FMailLetter> Box;
			TestEq(*this, TEXT("Empty box"), Mailbox::CountArrived(Box, 99), 0);
		});
	});

	Describe("TakeNext", [this]()
	{
		It("gives the arrived letters lowest day first, same day by send order", [this]()
		{
			TArray<FMailLetter> Box = MakeExampleBox();
			const int32 Today = 3;

			FString Taken;
			TestTrue(TEXT("First taken"), Mailbox::TakeNext(Box, Today, Taken));
			TestEq(*this, TEXT("First id"), Taken, FString(TEXT("a")));
			TestTrue(TEXT("Second taken"), Mailbox::TakeNext(Box, Today, Taken));
			TestEq(*this, TEXT("Second id"), Taken, FString(TEXT("c")));
			TestTrue(TEXT("Third taken"), Mailbox::TakeNext(Box, Today, Taken));
			TestEq(*this, TEXT("Third id"), Taken, FString(TEXT("b")));
			TestFalse(TEXT("Nothing left arrived"), Mailbox::TakeNext(Box, Today, Taken));
			TestEq(*this, TEXT("Only d stays"), IdsIn(Box), FString(TEXT("d")));
		});

		It("changes nothing when no letter has arrived", [this]()
		{
			TArray<FMailLetter> Box = MakeExampleBox();
			FString Taken = TEXT("untouched");
			TestFalse(TEXT("Today 1"), Mailbox::TakeNext(Box, 1, Taken));
			TestEq(*this, TEXT("Box unchanged"), IdsIn(Box), FString(TEXT("b/a/c/d")));
			TestEq(*this, TEXT("OutId untouched"), Taken, FString(TEXT("untouched")));
		});

		It("changes nothing in an empty box", [this]()
		{
			TArray<FMailLetter> Box;
			FString Taken = TEXT("untouched");
			TestFalse(TEXT("Empty box"), Mailbox::TakeNext(Box, 99, Taken));
			TestEq(*this, TEXT("Box empty"), IdsIn(Box), FString());
			TestEq(*this, TEXT("OutId untouched"), Taken, FString(TEXT("untouched")));
		});
	});
}

#endif
