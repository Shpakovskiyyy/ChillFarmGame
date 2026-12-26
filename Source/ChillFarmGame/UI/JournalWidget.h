#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"

#include "JournalLayout.h"
#include "JournalMap.h"
#include "JournalPages.h"

#include "JournalWidget.generated.h"

class UTexture2D;
struct FJournalPainter;


// The farmer's journal: a field notebook with five pages, over the paused game.
//
// The controller opens it, turns its pages and passes on clicks and the mouse wheel. The contents are read from the
// game when a page is shown (JournalPages) and stay as they are until the next one, since nothing changes in a pause.
// Drawings are textures in PictureFolder, named T_<name of JournalIcons>; a missing one shows its first letter.
UCLASS()
class CHILLFARMGAME_API UJournalWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UJournalWidget(const FObjectInitializer& ObjectInitializer);

	void ShowPage(EJournalPage InPage);
	void TurnPages(int32 InSteps) { ShowPage(JournalPages::Step(Page, InSteps)); }
	EJournalPage GetPage() const { return Page; }

	// A click where the cursor is: opens the tab under it.
	void Click();
	// Moves the backpack or the neighbours on by rows.
	void Scroll(int32 InRows);
	// Selects the backpack item a step across or down from the selected one, for a gamepad. Scrolls the neighbours.
	void MoveSelection(const FIntPoint& InStep);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void ReadPage();
	void ReadMap();
	void LoadPicture(FName InName);
	void LoadPicture(const FJournalIcon& InIcon);

	void PaintFrame(const FJournalPainter& InPainter) const;
	void PaintBackpack(const FJournalPainter& InPainter) const;
	// How far a list is scrolled, once it is longer than the page. InTop and InBottom are the part of the page it takes.
	void PaintScrollBar(const FJournalPainter& InPainter, float InTop, float InBottom, int32 InFirst, int32 InShown, int32 InRows) const;
	void PaintCalendar(const FJournalPainter& InPainter) const;
	void PaintVillage(const FJournalPainter& InPainter) const;
	void PaintFarmBook(const FJournalPainter& InPainter) const;
	void PaintMap(const FJournalPainter& InPainter) const;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Journal|Look")
	FString PictureFolder = TEXT("/Game/ChillFarmGame/UI/Journal");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Journal|Look")
	FLinearColor DimColor = FLinearColor(0.f, 0.f, 0.f, 0.55f);

private:
	// By picture name. No resource: there is no such texture.
	UPROPERTY(Transient)
	TMap<FName, FSlateBrush> Pictures;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MapTexture;

	UPROPERTY(Transient)
	FSlateBrush MapBrush;

	FSlateBrush DiscBrush;
	FSlateBrush RingBrush;
	FSlateFontInfo TextFont;
	FSlateFontInfo HeadingFont;

	EJournalPage Page = EJournalPage::Backpack;
	FJournalBackpack Backpack;
	FJournalCalendar Calendar;
	FJournalVillage Village;
	FJournalFarmBook FarmBook;

	// Names and places on the map, 0..1 across it. The farmer is the last one and has no name.
	struct FMapMark
	{
		FText Name;
		FVector2f Share = FVector2f::ZeroVector;
	};
	TArray<FMapMark> MapMarks;
	TArray<FText> MapWays;

	int32 SelectedItem = 0;
	int32 FirstRow = 0;
	int32 FirstFriend = 0;
	// On the notebook drawing, from the last tick.
	FVector2f CursorAt = FVector2f::ZeroVector;
	// Whether the item under the cursor is to be selected: a cursor left lying there does not undo the gamepad's choice.
	bool bCursorPicks = false;
	TOptional<FVector2D> LastCursor;
};
