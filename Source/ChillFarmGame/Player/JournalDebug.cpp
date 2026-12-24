// Console command for the journal: opens a page without the keyboard, for pictures and test runs.

#include "ChillFarmGamePlayerController.h"
#include "JournalPages.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

namespace JournalDebugPrivate
{
	void OpenPage(const TArray<FString>& InArgs, UWorld* InWorld)
	{
		auto* Controller = InWorld ? Cast<AChillFarmGamePlayerController>(InWorld->GetFirstPlayerController()) : nullptr;
		if (!Controller) return;
		const int32 Page = InArgs.IsEmpty() ? 0 : FCString::Atoi(*InArgs[0]);
		if (Page < 0) Controller->CloseJournal();
		else Controller->OpenJournal(static_cast<EJournalPage>(FMath::Min(Page, JournalPages::NumPages - 1)));
	}

	FAutoConsoleCommandWithWorldAndArgs OpenPageCommand(TEXT("CFG.Journal.Open"),
		TEXT("CFG.Journal.Open [Page]: 0 backpack, 1 calendar, 2 village, 3 farm book, 4 map; -1 closes it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&OpenPage));
}

#endif
