// Rotten crops turn into compost in the bin.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "TileTestUtils.h"
#include "CompostBin.h"

using namespace TileTestUtils;

BEGIN_DEFINE_SPEC(FCompostBinSpec, "ChillFarmGame.Farming.CompostBin", TileTestUtils::SpecFlags)
END_DEFINE_SPEC(FCompostBinSpec)

void FCompostBinSpec::Define()
{
	Describe("Add", [this]()
	{
		It("never fills the bin past MaxWaiting", [this]()
		{
			FCompostBin Bin;
			TestEq(*this, TEXT("40 in an empty bin"), CompostBin::Add(Bin, 40), 30);
			TestEq(*this, TEXT("Waiting"), Bin.Waiting, 30);
			TestEq(*this, TEXT("Add to a full bin"), CompostBin::Add(Bin, 5), 0);
			TestEq(*this, TEXT("Waiting unchanged"), Bin.Waiting, 30);
		});

		It("counts a negative amount as none", [this]()
		{
			FCompostBin Bin;
			TestEq(*this, TEXT("Negative"), CompostBin::Add(Bin, -2), 0);
			TestEq(*this, TEXT("Waiting stays 0"), Bin.Waiting, 0);
		});
	});

	Describe("Night", [this]()
	{
		It("turns a batch into compost after DaysPerBatch nights", [this]()
		{
			FCompostBin Bin;
			CompostBin::Add(Bin, 3);
			CompostBin::Night(Bin);
			TestEq(*this, TEXT("First night Days"), Bin.Days, 1);
			TestEq(*this, TEXT("First night Ready"), Bin.Ready, 0);
			CompostBin::Night(Bin);
			TestEq(*this, TEXT("Second night Ready"), Bin.Ready, 1);
			TestEq(*this, TEXT("Second night Waiting"), Bin.Waiting, 0);
			TestEq(*this, TEXT("Second night Days"), Bin.Days, 0);
		});

		It("makes a batch every DaysPerBatch nights, at most one a night", [this]()
		{
			FCompostBin Bin;
			CompostBin::Add(Bin, 7);
			for (int32 Night = 0; Night < 4; ++Night) CompostBin::Night(Bin);
			TestEq(*this, TEXT("Ready after 4 nights"), Bin.Ready, 2);
			TestEq(*this, TEXT("Waiting after 4 nights"), Bin.Waiting, 1);
			TestEq(*this, TEXT("Days after 4 nights"), Bin.Days, 0);
			CompostBin::Night(Bin);
			TestEq(*this, TEXT("Ready after 5 nights"), Bin.Ready, 2);
			// The fifth night sees one waiting crop, below ItemsPerCompost, so Days drops to 0.
			TestEq(*this, TEXT("Days after 5 nights"), Bin.Days, 0);
		});

		It("keeps Days at 0 below ItemsPerCompost", [this]()
		{
			FCompostBin Bin;
			CompostBin::Add(Bin, 2);
			CompostBin::Night(Bin);
			TestEq(*this, TEXT("Days"), Bin.Days, 0);
			TestEq(*this, TEXT("Ready"), Bin.Ready, 0);
			TestEq(*this, TEXT("Waiting untouched"), Bin.Waiting, 2);
			CompostBin::Night(Bin);
			TestEq(*this, TEXT("Days after a second night"), Bin.Days, 0);
		});
	});

	Describe("TakeAll", [this]()
	{
		It("hands over the Ready count and empties it", [this]()
		{
			FCompostBin Bin;
			CompostBin::Add(Bin, 7);
			for (int32 Night = 0; Night < 4; ++Night) CompostBin::Night(Bin);
			TestEq(*this, TEXT("TakeAll gives Ready"), CompostBin::TakeAll(Bin), 2);
			TestEq(*this, TEXT("Ready is 0"), Bin.Ready, 0);
			TestEq(*this, TEXT("TakeAll again"), CompostBin::TakeAll(Bin), 0);
		});
	});
}

#endif
