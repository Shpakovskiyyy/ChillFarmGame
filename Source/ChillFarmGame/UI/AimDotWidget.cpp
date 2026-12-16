#include "AimDotWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"


UAimDotWidget::UAimDotWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

int32 UAimDotWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements,
		LayerId, InWidgetStyle, bParentEnabled);

	// A dark rim against the sky, a white centre against the ground.
	static const FSlateRoundedBoxBrush Dot(FLinearColor::White, 4.f, FLinearColor(0.f, 0.f, 0.f, 0.75f), 1.5f);
	const auto Size = FVector2f(8.f);
	const auto At = (FVector2f(AllottedGeometry.GetLocalSize()) - Size) * 0.5f;
	FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1,
		AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(At)), &Dot);
	return Layer + 1;
}
