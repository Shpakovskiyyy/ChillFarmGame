#include "FarmerHudWidget.h"

#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "PlaceableType.h"
#include "WeatherSubsystem.h"

#include "Engine/World.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "FarmerHud"


UFarmerHudWidget::UFarmerHudWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ToolFont = FCoreStyle::GetDefaultFontStyle("Bold", 16);
	SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 11);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UFarmerHudWidget::ShowMessage(const FText& InMessage, float InSeconds)
{
	Message = InMessage;
	MessageSecondsLeft = InSeconds;
}

void UFarmerHudWidget::ShowDaySummary(const FText& InTitle, const TArray<FText>& InLines, float InSeconds)
{
	SummaryTitle = InTitle;
	SummaryLines = InLines;
	SummarySecondsLeft = InSeconds;
}

void UFarmerHudWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// Real time: the message stays readable while a wheel slows the game down.
	if (MessageSecondsLeft > 0.f) MessageSecondsLeft -= InDeltaTime;
	if (SummarySecondsLeft > 0.f) SummarySecondsLeft -= InDeltaTime;
}

const UFarmerComponent* UFarmerHudWidget::GetFarmer() const
{
	const auto* Controller = GetOwningPlayer();
	return Controller ? Controller->FindComponentByClass<UFarmerComponent>() : nullptr;
}

int32 UFarmerHudWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const auto* Farmer = GetFarmer();
	if (!Farmer) return Layer;

	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	auto Text = [&](const FText& InText, const FSlateFontInfo& InFont, const FVector2f& InAt, const FLinearColor& InColor, int32 InLayer)
	{
		const FVector2f Size = Measure->Measure(InText, InFont);
		FSlateDrawElement::MakeText(OutDrawElements, InLayer, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(InAt)), InText, InFont, ESlateDrawEffect::None, InColor);
		return Size;
	};
	auto Box = [&](const FVector2f& InAt, const FVector2f& InSize, const FLinearColor& InColor, int32 InLayer)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, InLayer, AllottedGeometry.ToPaintGeometry(InSize, FSlateLayoutTransform(InAt)), White, ESlateDrawEffect::None, InColor);
	};

	// What is in hand, with the count for seeds and things to place, the wear of the hoe and the water in the can.
	const auto& HeldSlot = Farmer->GetSelectedSlot();
	auto ToolText = FarmTools::GetToolName(HeldSlot);
	if (HeldSlot.Tool == EFarmTool::Seeds)
	{
		ToolText = FText::Format(LOCTEXT("ToolWithCount", "{0}  x{1}"), ToolText, FText::AsNumber(Farmer->GetInventory().Count(EItemKind::Seed, HeldSlot.Seed)));
	}
	if (HeldSlot.Tool == EFarmTool::Placeable)
	{
		ToolText = FText::Format(LOCTEXT("ToolWithCount", "{0}  x{1}"), ToolText, FText::AsNumber(Farmer->GetInventory().Count(FItemKey::OfGoods(HeldSlot.Item))));
	}
	int32 MeterNow = 0, MeterMax = 0;
	if (Farmer->GetToolMeter(HeldSlot.Tool, MeterNow, MeterMax))
	{
		ToolText = FText::Format(LOCTEXT("ToolWithMeter", "{0}  {1} / {2}"), ToolText, FText::AsNumber(MeterNow), FText::AsNumber(MeterMax));
	}

	const auto* DayCycle = GetWorld() ? GetWorld()->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	const auto* Weather = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr;
	auto DayText = DayCycle
		? FText::Format(LOCTEXT("DayAndMoney", "Day {0}   {1}g"), FText::AsNumber(DayCycle->GetDay()), FText::AsNumber(Farmer->GetMoney()))
		: FText::Format(LOCTEXT("Money", "{0}g"), FText::AsNumber(Farmer->GetMoney()));
	if (DayCycle && Weather && Weather->HasSeed())
	{
		DayText = FText::Format(LOCTEXT("DayWeatherMoney", "Day {0}   {1}   {2}g"),
			FText::AsNumber(DayCycle->GetDay()), WeatherRules::DescribeNow(Weather->GetNow()), FText::AsNumber(Farmer->GetMoney()));
	}
	DayText = FText::Format(LOCTEXT("LevelAndDay", "Level {0}   {1}"), FText::AsNumber(Farmer->GetLevel()), DayText);
	const auto EnergyText = FText::Format(LOCTEXT("Energy", "Energy {0} / {1}"),
		FText::AsNumber(FMath::FloorToInt32(Farmer->GetEnergy())), FText::AsNumber(FMath::FloorToInt32(Farmer->GetMaxEnergy())));

	// Bottom-left panel: tool, energy bar, day.
	const auto PanelPadding = 12.f;
	const auto LineGap = 6.f;
	const FVector2f ToolSize = Measure->Measure(ToolText, ToolFont);
	const FVector2f SmallSize = Measure->Measure(EnergyText, SmallFont);
	const FVector2f DaySize = Measure->Measure(DayText, SmallFont);
	const auto Bar = FVector2f(EnergyBarSize);
	// Energy and day share the bottom line, so the panel is at least as wide as both side by side.
	const auto BottomLineGap = 18.f;
	const auto Width = FMath::Max3(ToolSize.X, Bar.X, SmallSize.X + BottomLineGap + DaySize.X) + PanelPadding * 2.f;
	const auto Height = PanelPadding * 2.f + ToolSize.Y + LineGap + Bar.Y + LineGap + SmallSize.Y;
	const auto Screen = FVector2f(AllottedGeometry.GetLocalSize());
	const FVector2f Origin(static_cast<float>(Margin.X), Screen.Y - static_cast<float>(Margin.Y) - Height);

	Box(Origin, FVector2f(Width, Height), PanelColor, ++Layer);
	++Layer;

	auto At = Origin + FVector2f(PanelPadding, PanelPadding);
	Text(ToolText, ToolFont, At, TextColor, Layer);
	At.Y += ToolSize.Y + LineGap;

	const auto Fraction = Farmer->GetMaxEnergy() > 0.f ? FMath::Clamp(Farmer->GetEnergy() / Farmer->GetMaxEnergy(), 0.f, 1.f) : 0.f;
	Box(At, Bar, FLinearColor(0.f, 0.f, 0.f, 0.5f), Layer);
	Box(At, FVector2f(Bar.X * Fraction, Bar.Y), Fraction < 0.2f ? LowEnergyColor : EnergyColor, Layer + 1);
	At.Y += Bar.Y + LineGap;

	Text(EnergyText, SmallFont, At, TextColor.CopyWithNewOpacity(0.85f), Layer);
	Text(DayText, SmallFont, FVector2f(Origin.X + Width - PanelPadding - DaySize.X, At.Y), TextColor.CopyWithNewOpacity(0.85f), Layer);

	// A short message above the panel.
	if (MessageSecondsLeft > 0.f && !Message.IsEmpty())
	{
		const auto Alpha = FMath::Clamp(MessageSecondsLeft / 0.4f, 0.f, 1.f);
		// What villagers say can be longer than the screen is wide, so it wraps between words.
		constexpr float MaxMessageWidth = 720.f;
		const auto MessageWidth = FMath::Min(MaxMessageWidth, Screen.X - Origin.X * 2.f);
		TArray<FString> Words;
		Message.ToString().ParseIntoArrayWS(Words);
		TArray<FString> MessageLines;
		for (const auto& Word : Words)
		{
			const auto Longer = MessageLines.IsEmpty() ? Word : MessageLines.Last() + TEXT(" ") + Word;
			if (MessageLines.IsEmpty() || Measure->Measure(Longer, ToolFont).X > MessageWidth)
			{
				MessageLines.Add(Word);
			}
			else
			{
				MessageLines.Last() = Longer;
			}
		}

		// The last line sits right above the panel.
		auto MessageY = Origin.Y - 8.f;
		for (int32 Index = MessageLines.Num() - 1; Index >= 0; --Index)
		{
			const auto Line = FText::FromString(MessageLines[Index]);
			MessageY -= static_cast<float>(Measure->Measure(Line, ToolFont).Y);
			Text(Line, ToolFont, FVector2f(Origin.X, MessageY), TextColor.CopyWithNewOpacity(Alpha), Layer);
		}
	}
	// The morning summary, top centre, fading out at the end.
	if (SummarySecondsLeft > 0.f && !SummaryTitle.IsEmpty())
	{
		const auto Alpha = FMath::Clamp(SummarySecondsLeft / 0.6f, 0.f, 1.f);
		const FVector2f TitleSize = Measure->Measure(SummaryTitle, ToolFont);
		FVector2f Size = TitleSize;
		for (const auto& Line : SummaryLines)
		{
			const FVector2f LineSize = Measure->Measure(Line, SmallFont);
			Size.X = FMath::Max(Size.X, LineSize.X);
			Size.Y += LineGap + LineSize.Y;
		}
		Size += FVector2f(PanelPadding * 2.f);

		const FVector2f SummaryAt((Screen.X - Size.X) * 0.5f, static_cast<float>(Margin.Y));
		Box(SummaryAt, Size, PanelColor.CopyWithNewOpacity(PanelColor.A * Alpha), Layer + 1);
		auto LineAt = SummaryAt + FVector2f(PanelPadding);
		Text(SummaryTitle, ToolFont, FVector2f(SummaryAt.X + (Size.X - TitleSize.X) * 0.5f, LineAt.Y), EnergyColor.CopyWithNewOpacity(Alpha), Layer + 2);
		LineAt.Y += TitleSize.Y;
		for (const auto& Line : SummaryLines)
		{
			const FVector2f LineSize = Measure->Measure(Line, SmallFont);
			LineAt.Y += LineGap;
			Text(Line, SmallFont, FVector2f(SummaryAt.X + (Size.X - LineSize.X) * 0.5f, LineAt.Y), TextColor.CopyWithNewOpacity(Alpha), Layer + 2);
			LineAt.Y += LineSize.Y;
		}
	}
	return Layer + 3;
}

#undef LOCTEXT_NAMESPACE
