#pragma once

#include "CoreMinimal.h"
#include "Async/ParallelFor.h"
#include "Generation/TileGenerationContext.h"
#include "TileAlgorithms.h"


// Loops over the whole map on several cores, for work where every tile is decided by itself. Results
// come out in tile order, so a map never depends on how the rows were shared out.
namespace ParallelTiles
{
	// Visit(Index) for every tile. It may write only what belongs to that tile.
	template <typename VisitType>
	void ForEach(const TCHAR* InName, const FTileGridLayout& InLayout, const VisitType& InVisit)
	{
		ParallelFor(InName, InLayout.Size.Y, TileAlgorithms::MinParallelRows, [&InLayout, &InVisit](int32 Y)
		{
			const int32 First = Y * InLayout.Size.X;
			for (int32 Index = First; Index < First + InLayout.Size.X; ++Index) InVisit(Index);
		});
	}

	// Visit(Index, OutItems) for every tile. Returns the added items in tile order.
	template <typename ItemType, typename VisitType>
	TArray<ItemType> Collect(const TCHAR* InName, const FTileGridLayout& InLayout, const VisitType& InVisit)
	{
		TArray<TArray<ItemType>> Rows;
		Rows.SetNum(InLayout.Size.Y);
		ParallelFor(InName, InLayout.Size.Y, TileAlgorithms::MinParallelRows, [&InLayout, &InVisit, &Rows](int32 Y)
		{
			const int32 First = Y * InLayout.Size.X;
			for (int32 Index = First; Index < First + InLayout.Size.X; ++Index) InVisit(Index, Rows[Y]);
		});

		int32 Num = 0;
		for (const TArray<ItemType>& Row : Rows) Num += Row.Num();
		TArray<ItemType> Items;
		Items.Reserve(Num);
		for (const TArray<ItemType>& Row : Rows) Items.Append(Row);
		return Items;
	}

	// Decide(Index, OutMutation) returns the reason for the change, or nullptr to leave the tile alone.
	// It may read the context and its own tile, but no other tile: those may be changing. Runs on one
	// core when someone records the changes, so they are reported in tile order.
	template <typename DecideType>
	void Mutate(const TCHAR* InName, FTileGenerationContext& Context, const DecideType& InDecide)
	{
		const FTileGridLayout& Layout = Context.GetLayout();
		if (Context.OnChange)
		{
			for (int32 Index = 0; Index < Layout.NumTiles(); ++Index)
			{
				FTileMutation Mutation;
				const TCHAR* Reason = InDecide(Index, Mutation);
				if (Reason) Context.Mutate(Layout.ToTile(Index), Mutation, Reason);
			}
			return;
		}

		ForEach(InName, Layout, [&Context, &Layout, &InDecide](int32 Index)
		{
			FTileMutation Mutation;
			if (InDecide(Index, Mutation)) Context.Grid.ApplyMutation(Layout.ToTile(Index), Mutation);
		});
	}
}
