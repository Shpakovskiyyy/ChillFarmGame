#include "CompostBin.h"

namespace CompostBin
{
	int32 Add(FCompostBin& InOutBin, int32 InCount)
	{
		const int32 Room = MaxWaiting - InOutBin.Waiting;
		const int32 Accepted = FMath::Clamp(InCount, 0, Room);
		InOutBin.Waiting += Accepted;
		return Accepted;
	}

	void Night(FCompostBin& InOutBin)
	{
		if (InOutBin.Waiting < ItemsPerCompost)
		{
			InOutBin.Days = 0;
			return;
		}

		++InOutBin.Days;
		if (InOutBin.Days >= DaysPerBatch)
		{
			InOutBin.Waiting -= ItemsPerCompost;
			InOutBin.Ready += 1;
			InOutBin.Days = 0;
		}
	}

	int32 TakeAll(FCompostBin& InOutBin)
	{
		const int32 Taken = InOutBin.Ready;
		InOutBin.Ready = 0;
		return Taken;
	}
}
