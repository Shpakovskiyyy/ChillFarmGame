#include "JournalLayout.h"

#include "JournalPages.h"


namespace JournalLayoutPrivate
{
	// The share of the screen the notebook takes.
	constexpr float ScreenShare = 0.96f;

	// Clear of the fold at 767.
	constexpr float TabCentres[JournalPages::NumPages] = { 205.f, 425.f, 645.f, 905.f, 1125.f };
	const FVector2f TabHalf(100.f, 34.f);

	// A grid of equal cells: its corner, the step from one to the next and the size of one.
	FBox2f GetCell(int32 InIndex, int32 InColumns, const FVector2f& InCorner, const FVector2f& InStep, const FVector2f& InSize)
	{
		const auto Min = InCorner + InStep * FVector2f(static_cast<float>(InIndex % InColumns), static_cast<float>(InIndex / InColumns));
		return FBox2f(Min, Min + InSize);
	}
}


namespace JournalLayout
{
	using namespace JournalLayoutPrivate;

	FFit Fit(const FVector2f& InScreen)
	{
		const auto Size = Notebook.GetSize();
		FFit Result;
		Result.Scale = FMath::Max(FMath::Min(InScreen.X / Size.X, InScreen.Y / Size.Y) * ScreenShare, UE_KINDA_SMALL_NUMBER);
		Result.Offset = InScreen * 0.5f - Notebook.GetCenter() * Result.Scale;
		return Result;
	}

	FBox2f GetTab(int32 InPage)
	{
		const FVector2f Centre(TabCentres[FMath::Clamp(InPage, 0, JournalPages::NumPages - 1)], TabY);
		return FBox2f(Centre - TabHalf, Centre + TabHalf);
	}

	FBox2f GetSlot(int32 InIndex)
	{
		return GetCell(InIndex, SlotColumns, FVector2f(113.f, 248.f), FVector2f(105.f, 126.f), FVector2f(99.f, 120.f));
	}

	FBox2f GetDay(int32 InDayOfSeason)
	{
		return GetCell(InDayOfSeason - 1, JournalPages::DaysPerWeek, FVector2f(101.f, 330.f), FVector2f(91.f, 122.f), FVector2f(91.f, 122.f));
	}

	int32 FindTab(const FVector2f& InPoint)
	{
		for (int32 Page = 0; Page < JournalPages::NumPages; ++Page) if (GetTab(Page).IsInside(InPoint)) return Page;
		return INDEX_NONE;
	}

	int32 FindSlot(const FVector2f& InPoint)
	{
		for (int32 Index = 0; Index < SlotsShown; ++Index) if (GetSlot(Index).IsInside(InPoint)) return Index;
		return INDEX_NONE;
	}

	int32 ClampRow(int32 InRow, int32 InItems)
	{
		const int32 Rows = FMath::DivideAndRoundUp(FMath::Max(InItems, 0), SlotColumns);
		return FMath::Clamp(InRow, 0, FMath::Max(Rows - SlotRows, 0));
	}

	int32 ClampFriend(int32 InFriend, int32 InFriends)
	{
		return FMath::Clamp(InFriend, 0, FMath::Max(InFriends - FriendRows, 0));
	}

	int32 MoveSelection(int32 InItem, const FIntPoint& InStep, int32 InItems)
	{
		if (InItems <= 0) return 0;
		const int32 Item = FMath::Clamp(InItem, 0, InItems - 1);
		const int32 LastRow = (InItems - 1) / SlotColumns;
		const int32 Column = FMath::Clamp(Item % SlotColumns + InStep.X, 0, SlotColumns - 1);
		const int32 Row = FMath::Clamp(Item / SlotColumns + InStep.Y, 0, LastRow);
		return FMath::Min(Row * SlotColumns + Column, InItems - 1);
	}

	int32 GetRowShowing(int32 InItem, int32 InFirstRow, int32 InItems)
	{
		const int32 Row = FMath::Max(InItem, 0) / SlotColumns;
		return ClampRow(FMath::Clamp(InFirstRow, Row - SlotRows + 1, Row), InItems);
	}

	FVector2f GetMoonShadow(float InPhase01, float InHeight)
	{
		const auto Phase = FMath::Frac(InPhase01);
		const auto Half = FMath::Sqrt(FMath::Max(1.f - FMath::Square(InHeight), 0.f));
		// The line between light and dark is half an ellipse that moves right to left over the cycle's half.
		const auto Line = FMath::Cos(Phase * UE_TWO_PI) * Half;
		return Phase <= 0.5f ? FVector2f(-Half, Line) : FVector2f(-Line, Half);
	}
}
