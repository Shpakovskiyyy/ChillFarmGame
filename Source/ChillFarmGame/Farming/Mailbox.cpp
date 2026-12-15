#include "Mailbox.h"

namespace Mailbox
{
	bool Send(TArray<FMailLetter>& InOutBox, const FString& InId, int32 InDay)
	{
		if (InId.IsEmpty()) return false;
		for (const auto& Letter : InOutBox) if (Letter.Id == InId) return false;
		InOutBox.Add(FMailLetter{ InId, InDay });
		return true;
	}

	int32 CountArrived(const TArray<FMailLetter>& InBox, int32 InToday)
	{
		int32 Count = 0;
		for (const auto& Letter : InBox) if (Letter.Day <= InToday) ++Count;
		return Count;
	}

	bool TakeNext(TArray<FMailLetter>& InOutBox, int32 InToday, FString& OutId)
	{
		int32 BestIndex = INDEX_NONE;
		for (int32 i = 0; i < InOutBox.Num(); ++i)
		{
			if (InOutBox[i].Day > InToday) continue;
			if (BestIndex == INDEX_NONE || InOutBox[i].Day < InOutBox[BestIndex].Day) BestIndex = i;
		}
		if (BestIndex == INDEX_NONE) return false;

		OutId = InOutBox[BestIndex].Id;
		// The box is kept in the order letters were sent, so the first with the lowest day
		// is the one sent first.
		InOutBox.RemoveAt(BestIndex);
		return true;
	}
}
