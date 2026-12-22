#include "FieldNews.h"

#include "Heatwave.h"

#define LOCTEXT_NAMESPACE "FieldNews"


TArray<FText> FFieldNews::GetLines() const
{
	TArray<FText> Lines;
	if (StormHits > 0) Lines.Add(FText::Format(LOCTEXT("Storm", "The storm battered {0} {0}|plural(one=crop,other=crops). Fences shelter those near them"), StormHits));
	if (Overripe > 0) Lines.Add(FText::Format(LOCTEXT("Overripe", "{0} {0}|plural(one=crop is,other=crops are) overripe: harvest soon"), Overripe));
	if (Rotten > 0) Lines.Add(FText::Format(LOCTEXT("Rotten", "{0} {0}|plural(one=crop has,other=crops have) rotted: good for compost"), Rotten));
	if (Heatwave::IsHeatwave(HotDays)) Lines.Add(LOCTEXT("Heatwave", "Heatwave: the soil dries faster"));
	return Lines;
}

#undef LOCTEXT_NAMESPACE
