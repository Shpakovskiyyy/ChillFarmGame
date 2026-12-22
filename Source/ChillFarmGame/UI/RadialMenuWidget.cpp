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
	// With more slices than this the wheel grows, up to so many times its size.
	constexpr int32 RoomyEntries = 12;
	constexpr float MaxGrowth = 1.5f;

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
		const auto Size = MeasureText(InText, InFont);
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
	EmptyText = NSLOCTEXT("RadialMenu", "Empty", "Nothing to do here");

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
	const auto Center = FVector2D(GetWheelCenter(MyGeometry));
	Aim(CursorAt - Center, InnerRadius * 0.5f);
}

void URadialMenuWidget::CenterOnCursor()
{
	if (!FSlateApplication::IsInitialized()) return;
	CenterAbsolute = FVector2D(FSlateApplication::Get().GetCursorPos());
}

void URadialMenuWidget::SetInfo(const FText& InTitle, const TArray<FText>& InLines)
{
	InfoTitle = InTitle;
	InfoLines = InLines;
}

float URadialMenuWidget::GetOuterRadius() const
{
	return OuterRadius * FMath::Clamp(Entries.Num() / static_cast<float>(RadialMenuPrivate::RoomyEntries), 1.f, RadialMenuPrivate::MaxGrowth);
}

FVector2f URadialMenuWidget::GetWheelCenter(const FGeometry& InGeometry) const
{
	const auto Size = FVector2f(InGeometry.GetLocalSize());
	if (!CenterAbsolute.IsSet()) return Size * 0.5f;

	// Kept far enough from the edges that the wheel, the info panel above it and the description below
	// stay on screen.
	const auto Wanted = FVector2f(InGeometry.AbsoluteToLocal(CenterAbsolute.GetValue()));
	const auto Reach = GetOuterRadius() + HighlightGrow;
	const auto Above = Reach + 24.f + MeasureInfoPanel().Y;
	const auto Below = Reach + 48.f;
	return FVector2f(
		Size.X > Reach * 2.f ? FMath::Clamp(Wanted.X, Reach, Size.X - Reach) : Size.X * 0.5f,
		Size.Y > Above + Below ? FMath::Clamp(Wanted.Y, Above, Size.Y - Below) : Size.Y * 0.5f);
}

FVector2f URadialMenuWidget::MeasureInfoPanel() const
{
	using namespace RadialMenuPrivate;

	if (InfoTitle.IsEmpty() && InfoLines.IsEmpty()) return FVector2f::ZeroVector;

	auto Size = InfoTitle.IsEmpty() ? FVector2f::ZeroVector : MeasureText(InfoTitle, CenterFont);
	for (const auto& Line : InfoLines)
	{
		const auto LineSize = MeasureText(Line, DetailFont);
		Size.X = FMath::Max(Size.X, LineSize.X);
		Size.Y += LineSize.Y + InfoLineGap;
	}
	return Size + FVector2f(InfoPadding * 2.f);
}

void URadialMenuWidget::PaintInfoPanel(const FGeometry& InGeometry, FSlateWindowElementList& OutDrawElements, int32 InLayer, const FVector2f& InWheelCenter) const
{
	using namespace RadialMenuPrivate;

	const auto PanelSize = MeasureInfoPanel();
	if (PanelSize.IsZero()) return;

	// Centred above the wheel, its bottom just clear of a highlighted slice.
	const FVector2f PanelAt(InWheelCenter.X - PanelSize.X * 0.5f, InWheelCenter.Y - GetOuterRadius() - HighlightGrow - 16.f - PanelSize.Y);
	FSlateDrawElement::MakeBox(OutDrawElements, InLayer, InGeometry.ToPaintGeometry(PanelSize, FSlateLayoutTransform(PanelAt)),
		FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, SliceColor);

	auto Y = PanelAt.Y + InfoPadding;
	if (!InfoTitle.IsEmpty())
	{
		const auto TitleSize = MeasureText(InfoTitle, CenterFont);
		PaintCenteredText(InGeometry, OutDrawElements, InLayer + 1, InfoTitle, CenterFont, FVector2f(InWheelCenter.X, Y + TitleSize.Y * 0.5f), HighlightColor);
		Y += TitleSize.Y;
	}
	for (const auto& Line : InfoLines)
	{
		const auto LineSize = MeasureText(Line, DetailFont);
		Y += InfoLineGap;
		PaintCenteredText(InGeometry, OutDrawElements, InLayer + 1, Line, DetailFont, FVector2f(InWheelCenter.X, Y + LineSize.Y * 0.5f), TextColor);
		Y += LineSize.Y;
	}
}

void URadialMenuWidget::PaintSlice(int32 InIndex, const FGeometry& InGeometry, FSlateWindowElementList& OutDrawElements, int32 InLayer, const FVector2f& Center) const
{
	using namespace RadialMenuPrivate;

	const int32 Num = Entries.Num();
	const auto bHighlighted = InIndex == Highlighted;
	const auto& Entry = Entries[InIndex];

	const float Slice = UE_TWO_PI / Num;
	const auto Gap = FMath::Min(FMath::DegreesToRadians(GapDegrees), Slice * 0.25f);
	const auto Mid = RadialMenu::SliceCenterAngle(InIndex, Num);
	const auto Start = Mid - Slice * 0.5f + Gap * 0.5f;
	const auto End = Mid + Slice * 0.5f - Gap * 0.5f;
	const auto Outer = GetOuterRadius() + (bHighlighted ? HighlightGrow : 0.f);
	const auto Inner = FMath::Min(InnerRadius, Outer - 1.f);

	// The ring sector as a strip of quads: pairs of inner and outer points along the arc.
	const auto Fill = !Entry.bEnabled ? DisabledColor : bHighlighted ? HighlightColor : SliceColor;
	const auto VertexColor = Fill.ToFColor(true);
	const auto& Transform = InGeometry.GetAccumulatedRenderTransform();
	const int32 Segments = FMath::Max(4, 64 / Num);

	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;
	Vertices.Reserve((Segments + 1) * 2);
	Indices.Reserve(Segments * 6);
	for (int32 Step = 0; Step <= Segments; ++Step)
	{
		const auto Angle = FMath::Lerp(Start, End, Step / static_cast<float>(Segments));
		Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Polar(Center, Angle, Inner), FVector2f::ZeroVector, VertexColor));
		Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Polar(Center, Angle, Outer), FVector2f::ZeroVector, VertexColor));
		if (Step == Segments) continue;

		const SlateIndex Base = static_cast<SlateIndex>(Step * 2);
		Indices.Append({ Base, static_cast<SlateIndex>(Base + 1), static_cast<SlateIndex>(Base + 3) });
		Indices.Append({ Base, static_cast<SlateIndex>(Base + 3), static_cast<SlateIndex>(Base + 2) });
	}

	// A real white texture, so the vertex colour is what shows.
	const auto* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
	const auto Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White);
	FSlateDrawElement::MakeCustomVerts(OutDrawElements, InLayer, Handle, Vertices, Indices, nullptr, 0, 0);

	// Icon and label in the middle of the slice.
	// In a crowded wheel every other label sits further out, clear of its neighbours.
	const auto LabelShare = Num <= RoomyEntries ? 0.5f : InIndex % 2 == 0 ? 0.45f : 0.85f;
	const auto LabelCenter = Polar(Center, Mid, FMath::Lerp(Inner, Outer, LabelShare));
	const auto Text = Entry.bEnabled ? TextColor : TextColor.CopyWithNewOpacity(0.4f);
	auto LabelAt = LabelCenter;
	if (IconBrushes.IsValidIndex(InIndex) && IconBrushes[InIndex].GetResourceObject())
	{
		const auto IconAt = LabelCenter - FVector2f(IconSize * 0.5f, IconSize * 0.5f + 8.f);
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

	const auto Center = GetWheelCenter(AllottedGeometry);
	++Layer;
	for (int32 Index = 0; Index < Entries.Num(); ++Index) PaintSlice(Index, AllottedGeometry, OutDrawElements, Layer, Center);
	PaintInfoPanel(AllottedGeometry, OutDrawElements, Layer, Center);
	Layer += 2;

	// The middle tells what the highlighted slice is.
	if (Entries.IsEmpty())
	{
		PaintCenteredText(AllottedGeometry, OutDrawElements, Layer, EmptyText, DetailFont, Center, TextColor.CopyWithNewOpacity(0.8f));
	}
	else if (Entries.IsValidIndex(Highlighted))
	{
		const auto& Entry = Entries[Highlighted];
		const auto bHasDetail = !Entry.Detail.IsEmpty();
		PaintCenteredText(AllottedGeometry, OutDrawElements, Layer, Entry.Label, CenterFont, Center - FVector2f(0.f, bHasDetail ? 12.f : 0.f), TextColor);
		PaintCenteredText(AllottedGeometry, OutDrawElements, Layer, Entry.Detail, DetailFont, Center + FVector2f(0.f, 16.f), TextColor.CopyWithNewOpacity(0.8f));
		PaintCenteredText(AllottedGeometry, OutDrawElements, Layer, Entry.Description, DetailFont,
			Center + FVector2f(0.f, GetOuterRadius() + HighlightGrow + 28.f), TextColor);
	}
	return Layer;
}
