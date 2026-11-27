#include "RadialMenuWidget.h"

#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"


namespace RadialMenu
{
	int32 IndexFromDirection(const FVector2D& InDirection, int32 InNumSlices, float InDeadZone)
	{
		if (InNumSlices <= 0 || InDirection.Size() <= InDeadZone) return INDEX_NONE;

		// atan2(x, -y): 0 straight up, growing clockwise on a screen whose Y points down.
		float Angle = FMath::Atan2(InDirection.X, -InDirection.Y);
		if (Angle < 0.f) Angle += UE_TWO_PI;

		const float Slice = UE_TWO_PI / InNumSlices;
		// Shift by half a slice so slice 0 is centred on "up" rather than starting there.
		return FMath::FloorToInt32((Angle + Slice * 0.5f) / Slice) % InNumSlices;
	}

	float SliceCenterAngle(int32 InIndex, int32 InNumSlices)
	{
		return InNumSlices > 0 ? InIndex * UE_TWO_PI / InNumSlices : 0.f;
	}
}


namespace RadialMenuPrivate
{
	// A point at an angle (0 up, clockwise) and a distance from the centre, in screen space.
	FVector2f Polar(const FVector2f& InCenter, float InAngle, float InRadius)
	{
		return InCenter + FVector2f(FMath::Sin(InAngle), -FMath::Cos(InAngle)) * InRadius;
	}

	FVector2f MeasureText(const FText& InText, const FSlateFontInfo& InFont)
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(InText, InFont);
	}

	// Text centred on a point.
	void PaintCenteredText(const FGeometry& InGeometry, FSlateWindowElementList& OutDrawElements, int32 InLayer,
		const FText& InText, const FSlateFontInfo& InFont, const FVector2f& InCenter, const FLinearColor& InColor)
	{
		if (InText.IsEmpty()) return;
		const FVector2f Size = MeasureText(InText, InFont);
		FSlateDrawElement::MakeText(OutDrawElements, InLayer,
			InGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(InCenter - Size * 0.5f)), InText, InFont, ESlateDrawEffect::None, InColor);
	}
}


URadialMenuWidget::URadialMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	LabelFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	CenterFont = FCoreStyle::GetDefaultFontStyle("Bold", 16);
	DetailFont = FCoreStyle::GetDefaultFontStyle("Regular", 13);

	// Clicks pass through to the game; the wheel only reads where the cursor is.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void URadialMenuWidget::SetEntries(const TArray<FRadialMenuEntry>& InEntries, int32 InHighlighted)
{
	Entries = InEntries;

	IconBrushes.Reset();
	IconBrushes.SetNum(Entries.Num());
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		if (!Entries[Index].Icon) continue;
		IconBrushes[Index].SetResourceObject(Entries[Index].Icon);
		IconBrushes[Index].ImageSize = FVector2D(IconSize);
	}

	Highlighted = Entries.IsValidIndex(InHighlighted) && Entries[InHighlighted].bEnabled ? InHighlighted : INDEX_NONE;
	StickAim = FVector2D::ZeroVector;
}

void URadialMenuWidget::SetStickAim(const FVector2D& InStick)
{
	// Enhanced Input gives the stick with Y up; the wheel works in screen space with Y down.
	StickAim = FVector2D(InStick.X, -InStick.Y);
}

void URadialMenuWidget::Aim(const FVector2D& InDirection, float InDeadZone)
{
	// Inside the dead zone the last highlight stays, so letting go of the stick or resting the
	// mouse near the middle keeps the choice.
	const int32 Index = RadialMenu::IndexFromDirection(InDirection, Entries.Num(), InDeadZone);
	if (Index == INDEX_NONE) return;
	Highlighted = Entries[Index].bEnabled ? Index : INDEX_NONE;
}

void URadialMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (StickAim.SizeSquared() > 0.f)
	{
		Aim(StickAim, 0.35f);
		return;
	}

	if (!FSlateApplication::IsInitialized()) return;
	const FVector2D CursorAt = MyGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
	const FVector2D Center = MyGeometry.GetLocalSize() * 0.5;
	Aim(CursorAt - Center, InnerRadius * 0.5f);
}

void URadialMenuWidget::PaintSlice(int32 InIndex, const FGeometry& InGeometry, FSlateWindowElementList& OutDrawElements, int32 InLayer) const
{
	using namespace RadialMenuPrivate;

	const int32 Num = Entries.Num();
	const FVector2f Center = FVector2f(InGeometry.GetLocalSize()) * 0.5f;
	const bool bHighlighted = InIndex == Highlighted;
	const FRadialMenuEntry& Entry = Entries[InIndex];

	const float Slice = UE_TWO_PI / Num;
	const float Gap = FMath::Min(FMath::DegreesToRadians(GapDegrees), Slice * 0.25f);
	const float Mid = RadialMenu::SliceCenterAngle(InIndex, Num);
	const float Start = Mid - Slice * 0.5f + Gap * 0.5f;
	const float End = Mid + Slice * 0.5f - Gap * 0.5f;
	const float Outer = OuterRadius + (bHighlighted ? HighlightGrow : 0.f);
	const float Inner = FMath::Min(InnerRadius, Outer - 1.f);

	// The ring sector as a strip of quads: pairs of inner and outer points along the arc.
	const FLinearColor Fill = !Entry.bEnabled ? DisabledColor : bHighlighted ? HighlightColor : SliceColor;
	const FColor VertexColor = Fill.ToFColor(true);
	const FSlateRenderTransform& Transform = InGeometry.GetAccumulatedRenderTransform();
	const int32 Segments = FMath::Max(4, 64 / Num);

	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;
	Vertices.Reserve((Segments + 1) * 2);
	Indices.Reserve(Segments * 6);
	for (int32 Step = 0; Step <= Segments; ++Step)
	{
		const float Angle = FMath::Lerp(Start, End, Step / static_cast<float>(Segments));
		Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Polar(Center, Angle, Inner), FVector2f::ZeroVector, VertexColor));
		Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Polar(Center, Angle, Outer), FVector2f::ZeroVector, VertexColor));
		if (Step == Segments) continue;

		const SlateIndex Base = static_cast<SlateIndex>(Step * 2);
		Indices.Append({ Base, static_cast<SlateIndex>(Base + 1), static_cast<SlateIndex>(Base + 3) });
		Indices.Append({ Base, static_cast<SlateIndex>(Base + 3), static_cast<SlateIndex>(Base + 2) });
	}

	// A real white texture, so the vertex colour is what shows.
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
	const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White);
	FSlateDrawElement::MakeCustomVerts(OutDrawElements, InLayer, Handle, Vertices, Indices, nullptr, 0, 0);

	// Icon and label in the middle of the slice.
	const FVector2f LabelCenter = Polar(Center, Mid, (Inner + Outer) * 0.5f);
	const FLinearColor Text = Entry.bEnabled ? TextColor : TextColor.CopyWithNewOpacity(0.4f);
	FVector2f LabelAt = LabelCenter;
	if (IconBrushes.IsValidIndex(InIndex) && IconBrushes[InIndex].GetResourceObject())
	{
		const FVector2f IconAt = LabelCenter - FVector2f(IconSize * 0.5f, IconSize * 0.5f + 8.f);
		FSlateDrawElement::MakeBox(OutDrawElements, InLayer + 1,
			InGeometry.ToPaintGeometry(FVector2f(IconSize), FSlateLayoutTransform(IconAt)), &IconBrushes[InIndex], ESlateDrawEffect::None, Text);
		LabelAt.Y += IconSize * 0.5f;
	}
	PaintCenteredText(InGeometry, OutDrawElements, InLayer + 1, Entry.Label, LabelFont, LabelAt, Text);
}

int32 URadialMenuWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace RadialMenuPrivate;

	int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	FSlateDrawElement::MakeBox(OutDrawElements, ++Layer, AllottedGeometry.ToPaintGeometry(),
		FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, BackdropColor);

	++Layer;
	for (int32 Index = 0; Index < Entries.Num(); ++Index) PaintSlice(Index, AllottedGeometry, OutDrawElements, Layer);
	Layer += 2;

	// The middle tells what the highlighted slice is.
	const FVector2f Center = FVector2f(AllottedGeometry.GetLocalSize()) * 0.5f;
	if (Entries.IsValidIndex(Highlighted))
	{
		const FRadialMenuEntry& Entry = Entries[Highlighted];
		const bool bHasDetail = !Entry.Detail.IsEmpty();
		PaintCenteredText(AllottedGeometry, OutDrawElements, Layer, Entry.Label, CenterFont, Center - FVector2f(0.f, bHasDetail ? 12.f : 0.f), TextColor);
		PaintCenteredText(AllottedGeometry, OutDrawElements, Layer, Entry.Detail, DetailFont, Center + FVector2f(0.f, 16.f), TextColor.CopyWithNewOpacity(0.8f));
		PaintCenteredText(AllottedGeometry, OutDrawElements, Layer, Entry.Description, DetailFont,
			Center + FVector2f(0.f, OuterRadius + HighlightGrow + 28.f), TextColor);
	}

	PaintCenteredText(AllottedGeometry, OutDrawElements, Layer, Title, CenterFont, Center - FVector2f(0.f, OuterRadius + HighlightGrow + 32.f), TextColor);
	return Layer;
}
