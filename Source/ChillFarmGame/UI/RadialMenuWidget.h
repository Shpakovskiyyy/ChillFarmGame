#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"

#include "RadialMenuWidget.generated.h"

class UTexture2D;


// One slice of a radial menu.
USTRUCT(BlueprintType)
struct FRadialMenuEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FText Label;

	// Short, shown in the middle under the label while the slice is highlighted (a count, a price).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FText Detail;

	// A sentence, shown under the wheel while the slice is highlighted.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	FText Description;

	// Optional. Drawn above the label.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	TObjectPtr<UTexture2D> Icon = nullptr;

	// A disabled slice is drawn greyed out and cannot be chosen.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radial Menu")
	bool bEnabled = true;
};


// The geometry of a radial menu, without any widget.
namespace RadialMenu
{
	// The slice a direction points at. Slice 0 is centred straight up and they go clockwise, in screen
	// space (Y down). INDEX_NONE inside the dead zone or without slices.
	CHILLFARMGAME_API int32 IndexFromDirection(const FVector2D& InDirection, int32 InNumSlices, float InDeadZone);

	// Centre angle of a slice in radians, 0 up, clockwise.
	CHILLFARMGAME_API float SliceCenterAngle(int32 InIndex, int32 InNumSlices);
}


// A wheel of choices around the screen centre, picked by pointing: the mouse direction from the
// centre, or a stick. Like a weapon wheel: the owner opens it while a button is held and reads the
// highlighted slice when the button is released.
//
// The widget draws itself in NativePaint, so it needs no widget blueprint; a blueprint subclass can
// still change the look through the properties below. It never takes input or focus: clicks go on to
// the game, which decides what to block while it is open.
UCLASS()
class CHILLFARMGAME_API URadialMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	URadialMenuWidget(const FObjectInitializer& ObjectInitializer);

	// Replaces the slices. The highlight starts on InHighlighted (none when invalid or disabled).
	void SetEntries(const TArray<FRadialMenuEntry>& InEntries, int32 InHighlighted = INDEX_NONE);

	// Optional panel above the wheel: a title and short lines (what the wheel is about).
	void SetInfo(const FText& InTitle, const TArray<FText>& InLines = TArray<FText>());

	// Centres the wheel where the cursor is now (kept on screen) instead of the screen centre, so it
	// opens over what it is about. ResetCenter goes back to the screen centre.
	void CenterOnCursor();
	void ResetCenter() { CenterAbsolute.Reset(); }

	// The highlighted slice, INDEX_NONE when nothing can be chosen.
	int32 GetHighlighted() const { return Highlighted; }

	// Aims with a stick (-1..1 each, Y up as Enhanced Input gives it). Wins over the mouse until the
	// stick goes back to the middle.
	void SetStickAim(const FVector2D& InStick);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Aim(const FVector2D& InDirection, float InDeadZone);
	void PaintSlice(int32 InIndex, const FGeometry& InGeometry, FSlateWindowElementList& OutDrawElements, int32 InLayer, const FVector2f& InCenter) const;
	void PaintInfoPanel(const FGeometry& InGeometry, FSlateWindowElementList& OutDrawElements, int32 InLayer, const FVector2f& InWheelCenter) const;
	FVector2f MeasureInfoPanel() const;
	// The wheel is larger when it has many slices.
	float GetOuterRadius() const;
	FVector2f GetWheelCenter(const FGeometry& InGeometry) const;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look", meta = (ClampMin = "10"))
	float OuterRadius = 230.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look", meta = (ClampMin = "0"))
	float InnerRadius = 95.f;

	// How far the highlighted slice reaches out past the others.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look", meta = (ClampMin = "0"))
	float HighlightGrow = 14.f;

	// Gap between slices, in degrees.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look", meta = (ClampMin = "0", ClampMax = "20"))
	float GapDegrees = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look")
	FLinearColor BackdropColor = FLinearColor(0.f, 0.f, 0.f, 0.35f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look")
	FLinearColor SliceColor = FLinearColor(0.08f, 0.07f, 0.05f, 0.78f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look")
	FLinearColor HighlightColor = FLinearColor(0.95f, 0.72f, 0.28f, 0.92f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look")
	FLinearColor DisabledColor = FLinearColor(0.05f, 0.05f, 0.05f, 0.5f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look")
	FLinearColor TextColor = FLinearColor(0.98f, 0.95f, 0.88f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look")
	FSlateFontInfo LabelFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look")
	FSlateFontInfo CenterFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look")
	FSlateFontInfo DetailFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look", meta = (ClampMin = "8"))
	float IconSize = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look", meta = (ClampMin = "0"))
	float InfoPadding = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu|Look", meta = (ClampMin = "0"))
	float InfoLineGap = 4.f;

	// Shown in the middle when there are no slices.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radial Menu")
	FText EmptyText;

private:
	UPROPERTY(Transient)
	TArray<FRadialMenuEntry> Entries;

	// One brush per entry with an icon, built when the entries are set.
	TArray<FSlateBrush> IconBrushes;

	FText InfoTitle;
	TArray<FText> InfoLines;
	TOptional<FVector2D> CenterAbsolute;
	int32 Highlighted = INDEX_NONE;
	FVector2D StickAim = FVector2D::ZeroVector;
};
