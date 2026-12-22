#include "MilkYield.h"

namespace MilkYield
{
	int32 Litres(int32 InHearts, bool bFed, bool bBrushed)
	{
		if (!bFed) return 0;
		const int32 Hearts = FMath::Clamp(InHearts, 0, MaxHearts);
		int32 LitresThisDay = BaseYield + Hearts / HeartsPerExtraLitre;
		if (bBrushed) ++LitresThisDay;
		return LitresThisDay;
	}
}
