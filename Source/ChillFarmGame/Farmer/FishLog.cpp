#include "FishLog.h"


bool FFishLog::Add(const FSoftObjectPath& InFish, int32 InCm)
{
	auto* Entry = Entries.FindByPredicate([&InFish](const FFishLogEntry& InEntry) { return InEntry.Fish == InFish; });
	if (!Entry)
	{
		Entry = &Entries.AddDefaulted_GetRef();
		Entry->Fish = InFish;
	}

	++Entry->Count;
	if (InCm <= Entry->BiggestCm) return false;
	Entry->BiggestCm = InCm;
	return true;
}

const FFishLogEntry* FFishLog::Find(const FSoftObjectPath& InFish) const
{
	return Entries.FindByPredicate([&InFish](const FFishLogEntry& InEntry) { return InEntry.Fish == InFish; });
}
