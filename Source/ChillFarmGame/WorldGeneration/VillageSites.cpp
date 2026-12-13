#include "VillageSites.h"

namespace VillageSites
{
	TArray<FIntPoint> Pick(TConstArrayView<FVillageCandidate> InCandidates, int32 InCount, int32 InMinSpacing)
	{
		TArray<FVillageCandidate> Usable;
		Usable.Reserve(InCandidates.Num());
		for (const auto& Candidate : InCandidates) if (Candidate.Score > 0.f) Usable.Add(Candidate);

		// Highest score first; equal scores are ordered by smaller Y, then smaller X.
		Usable.Sort([](const FVillageCandidate& A, const FVillageCandidate& B)
		{
			if (A.Score != B.Score) return A.Score > B.Score;
			if (A.Tile.Y != B.Tile.Y) return A.Tile.Y < B.Tile.Y;
			return A.Tile.X < B.Tile.X;
		});

		const int64 Spacing = FMath::Max(InMinSpacing, 0);
		const int64 SpacingSquared = Spacing * Spacing;
		TArray<FIntPoint> Picked;
		for (const auto& Candidate : Usable)
		{
			if (Picked.Num() >= InCount) break;

			bool bTooClose = false;
			for (const auto& Site : Picked)
			{
				const int64 DX = static_cast<int64>(Candidate.Tile.X) - Site.X;
				const int64 DY = static_cast<int64>(Candidate.Tile.Y) - Site.Y;
				if (DX * DX + DY * DY < SpacingSquared)
				{
					bTooClose = true;
					break;
				}
			}
			if (!bTooClose) Picked.Add(Candidate.Tile);
		}
		return Picked;
	}
}
