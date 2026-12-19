#include "Chill.h"

namespace Chill
{
	bool IsCold(float InCelsius, bool bInHasCoat)
	{
		const float Threshold = bInHasCoat ? ColdBelowWithCoat : ColdBelowNoCoat;
		return InCelsius < Threshold;
	}
}
