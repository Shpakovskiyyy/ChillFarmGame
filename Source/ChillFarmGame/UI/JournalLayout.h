#pragma once

#include "CoreMinimal.h"
#include "Math/Box2D.h"


// Where things are in the journal, in the pixels of the notebook drawing (1536 x 1024), and how that fits a screen.
// The widget paints with these rects and finds what the mouse is over with the same ones.
namespace JournalLayout
{
	inline const FVector2f PictureSize(1536.f, 1024.f);
	// The notebook on its drawing.
	inline const FBox2f Notebook(FVector2f(48.f, 88.f), FVector2f(1488.f, 952.f));
	inline constexpr float TabY = 147.f;

	inline constexpr int32 SlotColumns = 6;
	inline constexpr int32 SlotRows = 4;
	inline constexpr int32 SlotsShown = SlotColumns * SlotRows;

	// The neighbours on the village page.
	inline constexpr int32 FriendRows = 6;
	inline constexpr float FriendTop = 340.f;
	inline constexpr float FriendStep = 96.f;

	inline const FBox2f MapArea(FVector2f(100.f, 212.f), FVector2f(1436.f, 856.f));

	// How large the drawing is on a screen, and where its corner goes, so the notebook is centred and fills most of it.
	struct FFit
	{
		float Scale = 1.f;
		FVector2f Offset = FVector2f::ZeroVector;

		FVector2f ToPicture(const FVector2f& InScreen) const { return (InScreen - Offset) / Scale; }
	};
	CHILLFARMGAME_API FFit Fit(const FVector2f& InScreen);

	CHILLFARMGAME_API FBox2f GetTab(int32 InPage);
	// A backpack slot on screen, 0 at the top left.
	CHILLFARMGAME_API FBox2f GetSlot(int32 InIndex);
	CHILLFARMGAME_API FBox2f GetDay(int32 InDayOfSeason);

	// INDEX_NONE beside all of them.
	CHILLFARMGAME_API int32 FindTab(const FVector2f& InPoint);
	CHILLFARMGAME_API int32 FindSlot(const FVector2f& InPoint);

	// The first row to show after scrolling, so that no more than the last row can be scrolled to.
	CHILLFARMGAME_API int32 ClampRow(int32 InRow, int32 InItems);

	// The first neighbour to show after scrolling, in the same way.
	CHILLFARMGAME_API int32 ClampFriend(int32 InFriend, int32 InFriends);

	// The item a step across (X) or down (Y) from another. Stays in its row and within the items; a step down into a
	// shorter last row goes to its end.
	CHILLFARMGAME_API int32 MoveSelection(int32 InItem, const FIntPoint& InStep, int32 InItems);
	// The first row to show so that an item is on the page, moving the list as little as possible.
	CHILLFARMGAME_API int32 GetRowShowing(int32 InItem, int32 InFirstRow, int32 InItems);

	// The dark part of the moon at a height on its disk: from and to across it. All in -1..1, up and left negative.
	// A waxing moon (phase 0 to 0.5) is lit on the right.
	CHILLFARMGAME_API FVector2f GetMoonShadow(float InPhase01, float InHeight);
}
