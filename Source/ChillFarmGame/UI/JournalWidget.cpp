#include "JournalWidget.h"

#include "ChillFarmGameGameMode.h"
#include "ChillFarmGamePlayerController.h"
#include "DayCycleSubsystem.h"
#include "FarmerComponent.h"
#include "MoneyText.h"
#include "ShippingSubsystem.h"
#include "TileWorldSubsystem.h"
#include "VillageLifeSubsystem.h"
#include "VillageSubsystem.h"
#include "WeatherRules.h"
#include "WeatherSubsystem.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "JournalWidget"


namespace JournalWidgetPrivate
{
	const FLinearColor Ink(FColor(66, 48, 35));
	const FLinearColor FaintInk(FColor(134, 114, 94));
	const FLinearColor Line(FColor(190, 172, 148));
	const FLinearColor Moss(FColor(91, 122, 34));
	const FLinearColor PaleMoss(FColor(91, 122, 34, 90));
	const FLinearColor Paper(FColor(251, 238, 223));
	const FLinearColor Cloth(FColor(58, 49, 41));
	const FLinearColor MoonShade(FColor(70, 62, 66, 215));

	// Text heights in pixels of the notebook drawing.
	constexpr float HeadingSize = 38.f;
	constexpr float TitleSize = 32.f;
	constexpr float BodySize = 27.f;
	constexpr float SmallSize = 23.f;

	// Layers over the widget's own.
	constexpr int32 PageLayer = 1;
	constexpr int32 FillLayer = 2;
	constexpr int32 PictureLayer = 3;
	constexpr int32 MarkLayer = 4;
	constexpr int32 TextLayer = 5;

	constexpr float LeftEdge = 105.f;
	constexpr float LeftEnd = 735.f;
	constexpr float RightEdge = 805.f;
	constexpr float RightEnd = 1431.f;

	FSlateFontInfo LoadFont(const TCHAR* InName, const TCHAR* InFallback)
	{
		const auto File = FPaths::ProjectContentDir() / TEXT("ChillFarmGame/UI/Fonts") / FString(InName) + TEXT(".ttf");
		if (!FPaths::FileExists(File)) return FCoreStyle::GetDefaultFontStyle(InFallback, BodySize);
		const TSharedRef<const FCompositeFont> Font = MakeShared<FStandaloneCompositeFont>(FName(InName), File, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		return FSlateFontInfo(Font, BodySize);
	}
}


// Draws in the pixels of the notebook drawing.
struct FJournalPainter
{
	FSlateWindowElementList& Out;
	const FGeometry Geometry;
	int32 Layer = 0;
	const TMap<FName, FSlateBrush>& Pictures;
	const FSlateBrush& Disc;
	const FSlateFontInfo& TextFont;
	const FSlateFontInfo& HeadingFont;

	void Brush(int32 InLayer, const FBox2f& InBox, const FSlateBrush& InBrush, const FLinearColor& InTint) const
	{
		FSlateDrawElement::MakeBox(Out, Layer + InLayer, Geometry.ToPaintGeometry(InBox.GetSize(), FSlateLayoutTransform(InBox.Min)),
			&InBrush, ESlateDrawEffect::None, InTint);
	}

	void Fill(const FBox2f& InBox, const FLinearColor& InColor, int32 InLayer = JournalWidgetPrivate::FillLayer) const
	{
		Brush(InLayer, InBox, *FCoreStyle::Get().GetBrush("WhiteBrush"), InColor);
	}

	void Lines(const TArray<FVector2f>& InPoints, const FLinearColor& InColor, float InThickness = 1.5f) const
	{
		FSlateDrawElement::MakeLines(Out, Layer + JournalWidgetPrivate::MarkLayer, Geometry.ToPaintGeometry(), InPoints,
			ESlateDrawEffect::None, InColor, true, InThickness);
	}

	void Outline(const FBox2f& InBox, const FLinearColor& InColor, float InThickness = 1.5f) const
	{
		Lines({ InBox.Min, FVector2f(InBox.Max.X, InBox.Min.Y), InBox.Max, FVector2f(InBox.Min.X, InBox.Max.Y), InBox.Min }, InColor, InThickness);
	}

	void Dot(const FVector2f& InCentre, float InRadius, const FLinearColor& InColor) const
	{
		Brush(JournalWidgetPrivate::MarkLayer, FBox2f(InCentre - InRadius, InCentre + InRadius), Disc, InColor);
	}

	// InAt is the text's middle line, and InAlign the share of it to the left of InAt. A text wider than InMaxWidth is
	// written smaller. Returns how wide it came out.
	float Text(const FString& InText, const FVector2f& InAt, float InSize, const FLinearColor& InColor, float InAlign = 0.f,
		float InMaxWidth = 0.f, bool bInHeading = false) const
	{
		if (InText.IsEmpty()) return 0.f;

		// Slate counts in points, 72 to an inch of 96 pixels.
		constexpr float PointsPerPixel = 0.75f;
		auto Font = bInHeading ? HeadingFont : TextFont;
		Font.Size = InSize * PointsPerPixel;
		const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		FVector2f Size = Measure->Measure(InText, Font);
		if (InMaxWidth > 0.f && Size.X > InMaxWidth)
		{
			Font.Size *= InMaxWidth / Size.X;
			Size = Measure->Measure(InText, Font);
		}
		const FVector2f At(InAt.X - Size.X * InAlign, InAt.Y - Size.Y * 0.5f);
		FSlateDrawElement::MakeText(Out, Layer + JournalWidgetPrivate::TextLayer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(At)),
			InText, Font, ESlateDrawEffect::None, InColor);
		return Size.X;
	}

	void Heading(const FText& InText, const FVector2f& InAt) const
	{
		Text(InText.ToString(), InAt, JournalWidgetPrivate::HeadingSize, JournalWidgetPrivate::Ink, 0.f, 0.f, true);
	}

	void Picture(FName InName, const FVector2f& InCentre, float InSide, float InOpacity = 1.f, int32 InLayer = JournalWidgetPrivate::PictureLayer) const
	{
		if (InName.IsNone()) return;
		const FBox2f Box(InCentre - InSide * 0.5f, InCentre + InSide * 0.5f);
		const auto* Found = Pictures.Find(InName);
		if (Found && Found->GetResourceObject())
		{
			Brush(InLayer, Box, *Found, FLinearColor(1.f, 1.f, 1.f, InOpacity));
			return;
		}
		constexpr float LetterShare = 0.6f;
		Text(InName.ToString().Left(1), InCentre, InSide * LetterShare, JournalWidgetPrivate::FaintInk, 0.5f, 0.f, true);
	}

	void Icon(const FJournalIcon& InIcon, const FVector2f& InCentre, float InSide, float InOpacity = 1.f) const
	{
		constexpr float BadgeShare = 0.45f;
		constexpr float BadgeOffset = 0.27f;
		Picture(InIcon.Picture, InCentre, InSide, InOpacity);
		Picture(InIcon.Badge, InCentre + InSide * BadgeOffset, InSide * BadgeShare, InOpacity, JournalWidgetPrivate::MarkLayer);
	}

	// A coin and an amount that ends at InEnd.
	void Money(const FString& InAmount, const FVector2f& InEnd, float InSize) const
	{
		const auto Width = Text(InAmount, InEnd, InSize, JournalWidgetPrivate::Ink, 1.f);
		Picture(JournalIcons::Coin, InEnd - FVector2f(Width + InSize * 0.75f, 0.f), InSize * 1.15f);
	}

	// Darkens the part of the moon that is not lit.
	void MoonShadow(const FVector2f& InCentre, float InRadius, float InPhase01) const
	{
		constexpr int32 Rows = 32;
		const auto Color = JournalWidgetPrivate::MoonShade.ToFColor(true);
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		for (int32 Row = 0; Row <= Rows; ++Row)
		{
			const auto Height = 2.f * Row / Rows - 1.f;
			const auto Dark = JournalLayout::GetMoonShadow(InPhase01, Height);
			for (const auto X : { Dark.X, Dark.Y })
			{
				Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
					InCentre + FVector2f(X, Height) * InRadius, FVector2f::ZeroVector, Color));
			}
			if (Row == Rows) break;
			const auto First = static_cast<SlateIndex>(Row * 2);
			for (const int32 Corner : { 0, 1, 2, 2, 1, 3 }) Indices.Add(static_cast<SlateIndex>(First + Corner));
		}
		const auto Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("GenericWhiteBox"));
		FSlateDrawElement::MakeCustomVerts(Out, Layer + JournalWidgetPrivate::MarkLayer, Handle, Vertices, Indices, nullptr, 0, 0);
	}
};


UJournalWidget::UJournalWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	using namespace JournalWidgetPrivate;

	// The controller passes the input on, so the game keeps the focus.
	SetVisibility(ESlateVisibility::HitTestInvisible);

	if (HasAnyFlags(RF_ClassDefaultObject) || IsRunningDedicatedServer() || !FSlateApplication::IsInitialized()) return;
	constexpr float RingWidth = 3.f;
	DiscBrush = FSlateRoundedBoxBrush(FLinearColor::White);
	RingBrush = FSlateRoundedBoxBrush(FLinearColor::Transparent, Moss, RingWidth);
	TextFont = LoadFont(TEXT("CrimsonText-Regular"), TEXT("Regular"));
	HeadingFont = LoadFont(TEXT("CrimsonText-SemiBold"), TEXT("Bold"));
}

void UJournalWidget::ShowPage(EJournalPage InPage)
{
	Page = InPage;
	ReadPage();
	FirstRow = JournalLayout::ClampRow(FirstRow, Backpack.Items.Num());
	FirstFriend = JournalLayout::ClampFriend(FirstFriend, Village.Friends.Num());
	SelectedItem = FMath::Clamp(SelectedItem, 0, FMath::Max(Backpack.Items.Num() - 1, 0));
}

void UJournalWidget::Click()
{
	if (const int32 Tab = JournalLayout::FindTab(CursorAt); Tab != INDEX_NONE) ShowPage(static_cast<EJournalPage>(Tab));
}

void UJournalWidget::Scroll(int32 InRows)
{
	if (Page == EJournalPage::Village) FirstFriend = JournalLayout::ClampFriend(FirstFriend + InRows, Village.Friends.Num());
	if (Page != EJournalPage::Backpack) return;
	FirstRow = JournalLayout::ClampRow(FirstRow + InRows, Backpack.Items.Num());
	bCursorPicks = true;
}

void UJournalWidget::MoveSelection(const FIntPoint& InStep)
{
	if (Page == EJournalPage::Village) Scroll(InStep.Y);
	if (Page != EJournalPage::Backpack) return;
	SelectedItem = JournalLayout::MoveSelection(SelectedItem, InStep, Backpack.Items.Num());
	FirstRow = JournalLayout::GetRowShowing(SelectedItem, FirstRow, Backpack.Items.Num());
	bCursorPicks = false;
}

void UJournalWidget::LoadPicture(FName InName)
{
	if (InName.IsNone() || Pictures.Contains(InName)) return;

	auto& Brush = Pictures.Add(InName);
	const auto Path = PictureFolder / TEXT("T_") + InName.ToString();
	auto* Texture = FPackageName::DoesPackageExist(Path) ? LoadObject<UTexture2D>(nullptr, *Path) : nullptr;
	if (!Texture) return;
	Brush.SetResourceObject(Texture);
	Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
}

void UJournalWidget::LoadPicture(const FJournalIcon& InIcon)
{
	LoadPicture(InIcon.Picture);
	LoadPicture(InIcon.Badge);
}

void UJournalWidget::ReadPage()
{
	const auto* Controller = GetOwningPlayer<AChillFarmGamePlayerController>();
	const auto* Farmer = Controller ? Controller->GetFarmer() : nullptr;
	const auto* World = GetWorld();
	const auto* DayCycle = World ? World->GetSubsystem<UDayCycleSubsystem>() : nullptr;
	if (!Farmer || !DayCycle) return;

	const int32 Day = DayCycle->GetDay();
	const auto* Weather = World->GetSubsystem<UWeatherSubsystem>();
	const auto bWeather = Weather && Weather->HasSeed();
	LoadPicture(JournalIcons::Notebook);
	LoadPicture(JournalIcons::Coin);
	switch (Page)
	{
		case EJournalPage::Backpack:
			Backpack = JournalPages::MakeBackpack(*Farmer);
			for (const auto& Item : Backpack.Items) LoadPicture(Item.Icon);
			break;

		case EJournalPage::Calendar:
		{
			const auto Today = bWeather ? Weather->GetToday() : FDayWeather();
			const auto Tomorrow = bWeather ? Weather->GetTomorrow() : FDayWeather();
			const JournalPages::FCalendarWeather Days{ Today, Tomorrow, bWeather ? Weather->GetTemperature() : 0 };
			const auto* Life = World->GetSubsystem<UVillageLifeSubsystem>();
			const int32 Residents = Life ? Life->GetLife().Residents : VillageSchedule::VillagerCount;
			Calendar = JournalPages::MakeCalendar(Day, DayCycle->GetTimeOfDay01(), bWeather ? &Days : nullptr, Residents);
			for (const auto& Note : Calendar.Notes) LoadPicture(Note.Picture);
			break;
		}

		case EJournalPage::Village:
			if (const auto* Life = World->GetSubsystem<UVillageLifeSubsystem>())
			{
				Village = JournalPages::MakeVillage(Life->GetLife(), bWeather ? Weather->GetSeed() : 0, Day);
			}
			for (const auto& Friend : Village.Friends) LoadPicture(Friend.Picture);
			for (const auto& Wish : Village.Basket) LoadPicture(Wish.Icon);
			for (const auto& Wish : Village.Orders) LoadPicture(Wish.Icon);
			break;

		case EJournalPage::FarmBook:
		{
			const auto* Shipping = World->GetSubsystem<UShippingSubsystem>();
			FarmBook = JournalPages::MakeFarmBook(*Farmer, Day, Shipping ? Shipping->GetBinValue() : 0);
			for (const auto& Note : FarmBook.Catches) LoadPicture(Note.Picture);
			for (const auto& Note : FarmBook.Tools) LoadPicture(Note.Picture);
			break;
		}

		case EJournalPage::Map:
			LoadPicture(JournalIcons::Compass);
			ReadMap();
			break;
	}
}

void UJournalWidget::ReadMap()
{
	MapMarks.Reset();
	MapWays.Reset();
	MapTexture = nullptr;

	const auto* World = GetWorld();
	const auto* Tiles = World->GetSubsystem<UTileWorldSubsystem>();
	const APawn* Pawn = GetOwningPlayerPawn();
	if (!Tiles || !Tiles->HasTiles() || !Pawn) return;

	const auto& Layout = Tiles->GetLayout();
	const auto FarmerTile = Layout.WorldToTile(Pawn->GetActorLocation());
	TArray<FIntPoint> Places;
	TArray<FText> Names;
	auto AddPlace = [&](const FText& InName, const FIntPoint& InTile)
	{
		Names.Add(InName);
		Places.Add(InTile);
		MapWays.Add(JournalPages::DescribeWay(InName, FarmerTile, InTile, Layout.TileSize));
	};

	FIntPoint Home;
	const auto* GameMode = World->GetAuthGameMode<AChillFarmGameGameMode>();
	if (GameMode && GameMode->FindHomeTile(GetOwningPlayer(), Home)) AddPlace(LOCTEXT("Farm", "Farm"), Home);
	const auto* VillagesOnMap = World->GetSubsystem<UVillageSubsystem>();
	// The first one is the village by the farm.
	if (VillagesOnMap && !VillagesOnMap->GetVillages().IsEmpty()) AddPlace(LOCTEXT("Village", "Village"), VillagesOnMap->GetVillages()[0].Centre);
	Names.Add(FText::GetEmpty());
	Places.Add(FarmerTile);

	const auto Area = JournalLayout::MapArea.GetSize();
	const auto Window = JournalMap::MakeWindow(Places, Area.X / Area.Y, Layout.Size);
	for (int32 Index = 0; Index < Places.Num(); ++Index) MapMarks.Add({ Names[Index], Window.ToShare(Places[Index]) });

	// Half the drawing's resolution: the ink lines come out two pixels wide.
	const FIntPoint Pixels(FMath::RoundToInt32(Area.X / 2.f), FMath::RoundToInt32(Area.Y / 2.f));
	const auto Colors = JournalMap::Paint(Tiles->GetGrid(), Window, Pixels);
	const TConstArrayView64<uint8> Bytes(reinterpret_cast<const uint8*>(Colors.GetData()), static_cast<int64>(Colors.Num()) * sizeof(FColor));
	MapTexture = UTexture2D::CreateTransient(Pixels.X, Pixels.Y, PF_B8G8R8A8, NAME_None, Bytes);
	MapBrush.SetResourceObject(MapTexture);
	MapBrush.ImageSize = FVector2D(Pixels);
}

void UJournalWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!FSlateApplication::IsInitialized()) return;

	// Polled: the game's viewport holds the mouse, so the widget gets no mouse events.
	const FVector2D CursorOnScreen(FSlateApplication::Get().GetCursorPos());
	const FVector2f Local(MyGeometry.AbsoluteToLocal(CursorOnScreen));
	CursorAt = JournalLayout::Fit(FVector2f(MyGeometry.GetLocalSize())).ToPicture(Local);
	bCursorPicks |= LastCursor.IsSet() && !CursorOnScreen.Equals(LastCursor.GetValue(), 1.0);
	LastCursor = CursorOnScreen;
	if (Page != EJournalPage::Backpack || !bCursorPicks) return;
	bCursorPicks = false;

	const int32 SlotIndex = JournalLayout::FindSlot(CursorAt);
	const int32 Item = SlotIndex + FirstRow * JournalLayout::SlotColumns;
	if (SlotIndex != INDEX_NONE && Backpack.Items.IsValidIndex(Item)) SelectedItem = Item;
}

int32 UJournalWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace JournalWidgetPrivate;

	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), FCoreStyle::Get().GetBrush("WhiteBrush"),
		ESlateDrawEffect::None, DimColor);

	const auto Fit = JournalLayout::Fit(FVector2f(AllottedGeometry.GetLocalSize()));
	const FJournalPainter Painter{ OutDrawElements, AllottedGeometry.MakeChild(JournalLayout::PictureSize, FSlateLayoutTransform(Fit.Scale, Fit.Offset)),
		LayerId, Pictures, DiscBrush, TextFont, HeadingFont };
	PaintFrame(Painter);
	switch (Page)
	{
		case EJournalPage::Backpack: PaintBackpack(Painter); break;
		case EJournalPage::Calendar: PaintCalendar(Painter); break;
		case EJournalPage::Village:  PaintVillage(Painter); break;
		case EJournalPage::FarmBook: PaintFarmBook(Painter); break;
		case EJournalPage::Map:      PaintMap(Painter); break;
	}
	return LayerId + TextLayer;
}

void UJournalWidget::PaintFrame(const FJournalPainter& InPainter) const
{
	using namespace JournalWidgetPrivate;

	const auto* Notebook = Pictures.Find(JournalIcons::Notebook);
	if (Notebook && Notebook->GetResourceObject())
	{
		InPainter.Brush(PageLayer, FBox2f(FVector2f::ZeroVector, JournalLayout::PictureSize), *Notebook, FLinearColor::White);
	}
	else
	{
		constexpr float Edge = 14.f;
		InPainter.Fill(JournalLayout::Notebook, Cloth, PageLayer);
		InPainter.Fill(JournalLayout::Notebook.ExpandBy(-Edge), Paper);
	}

	for (int32 Index = 0; Index < JournalPages::NumPages; ++Index)
	{
		constexpr float LineBelow = 26.f;
		const auto Each = static_cast<EJournalPage>(Index);
		const auto Centre = JournalLayout::GetTab(Index).GetCenter();
		const auto bOpen = Each == Page;
		const auto Width = InPainter.Text(JournalPages::GetTitle(Each).ToString(), Centre, TitleSize, bOpen ? Ink : FaintInk, 0.5f, 0.f, bOpen);
		if (!bOpen) continue;
		const FVector2f Half(Width * 0.5f, 0.f);
		const auto Below = Centre + FVector2f(0.f, LineBelow);
		InPainter.Lines({ Below - Half, Below + Half }, Moss, 3.f);
	}

	constexpr float HintY = 897.f;
	InPainter.Text(LOCTEXT("PagesHint", "Q / E  Pages").ToString(), FVector2f(LeftEdge, HintY), SmallSize, FaintInk);
	InPainter.Text(LOCTEXT("CloseHint", "J / Esc  Close").ToString(), FVector2f(RightEnd, HintY), SmallSize, FaintInk, 1.f);
}

void UJournalWidget::PaintScrollBar(const FJournalPainter& InPainter, float InTop, float InBottom, int32 InFirst, int32 InShown, int32 InRows) const
{
	if (InRows <= InShown) return;

	constexpr float BarX = 747.f;
	constexpr float BarWidth = 4.f;
	const auto RowHeight = (InBottom - InTop) / InRows;
	const auto From = InTop + RowHeight * InFirst;
	InPainter.Fill(FBox2f(FVector2f(BarX, From), FVector2f(BarX + BarWidth, From + RowHeight * InShown)), JournalWidgetPrivate::FaintInk);
}

void UJournalWidget::PaintBackpack(const FJournalPainter& InPainter) const
{
	using namespace JournalWidgetPrivate;

	constexpr float IconSide = 82.f;
	const int32 First = FirstRow * JournalLayout::SlotColumns;
	for (int32 SlotIndex = 0; SlotIndex < JournalLayout::SlotsShown; ++SlotIndex)
	{
		const auto Box = JournalLayout::GetSlot(SlotIndex);
		const int32 Index = First + SlotIndex;
		const auto bSelected = Index == SelectedItem && Backpack.Items.IsValidIndex(Index);
		InPainter.Outline(Box, bSelected ? Moss : Line, bSelected ? 3.f : 1.5f);
		if (!Backpack.Items.IsValidIndex(Index)) continue;
		const auto& Item = Backpack.Items[Index];
		InPainter.Icon(Item.Icon, Box.GetCenter() - FVector2f(0.f, 10.f), IconSide);
		InPainter.Text(Item.Count, Box.Max - FVector2f(8.f, 15.f), SmallSize, Ink, 1.f);
	}

	PaintScrollBar(InPainter, JournalLayout::GetSlot(0).Min.Y, JournalLayout::GetSlot(JournalLayout::SlotsShown - 1).Max.Y,
		FirstRow, JournalLayout::SlotRows, FMath::DivideAndRoundUp(Backpack.Items.Num(), JournalLayout::SlotColumns));

	const FBox2f Bar(FVector2f(122.f, 826.f), FVector2f(457.f, 842.f));
	InPainter.Text(LOCTEXT("Weight", "Weight").ToString(), FVector2f(Bar.Min.X, 802.f), SmallSize, FaintInk);
	InPainter.Text(Backpack.LoadPercent, FVector2f(Bar.Max.X, 802.f), SmallSize, FaintInk, 1.f);
	InPainter.Fill(FBox2f(Bar.Min, FVector2f(FMath::Lerp(Bar.Min.X, Bar.Max.X, Backpack.LoadShare), Bar.Max.Y)), Moss);
	InPainter.Outline(Bar, FaintInk);
	InPainter.Text(Backpack.Load, FVector2f(487.f, Bar.GetCenter().Y), BodySize, Ink, 0.f, LeftEnd - 487.f);
	InPainter.Money(Backpack.Money, FVector2f(RightEnd, Bar.GetCenter().Y), TitleSize);

	if (!Backpack.Items.IsValidIndex(SelectedItem))
	{
		InPainter.Text(LOCTEXT("Empty", "Your backpack is empty.").ToString(), FVector2f(RightEdge, 287.f), BodySize, FaintInk);
		return;
	}
	const auto& Item = Backpack.Items[SelectedItem];
	constexpr float PictureSide = 260.f;
	constexpr float TextX = 1175.f;
	InPainter.Icon(Item.Icon, FVector2f(980.f, 430.f), PictureSide);
	InPainter.Text(Item.Name.ToString(), FVector2f(TextX, 287.f), HeadingSize, Ink, 0.f, RightEnd - TextX, true);
	InPainter.Text(Item.Quality.ToString(), FVector2f(TextX, 370.f), BodySize, Ink);
	if (Item.Price > 0)
	{
		const auto Width = InPainter.Text(LOCTEXT("SellsFor", "Sells for").ToString(), FVector2f(TextX, 444.f), BodySize, Ink);
		const auto CoinX = TextX + Width + 26.f;
		InPainter.Picture(JournalIcons::Coin, FVector2f(CoinX, 444.f), BodySize * 1.15f);
		InPainter.Text(MoneyText::Format(Item.Price), FVector2f(CoinX + 24.f, 444.f), BodySize, Ink);
	}
	else
	{
		InPainter.Text(LOCTEXT("NotSold", "Nobody buys it").ToString(), FVector2f(TextX, 444.f), BodySize, FaintInk);
	}
	InPainter.Text(FText::Format(LOCTEXT("Weighs", "Weighs {0}"), FText::FromString(Item.Weight)).ToString(), FVector2f(TextX, 515.f), BodySize, Ink);
}

void UJournalWidget::PaintCalendar(const FJournalPainter& InPainter) const
{
	using namespace JournalWidgetPrivate;

	InPainter.Heading(Calendar.Title, FVector2f(LeftEdge, 255.f));
	for (int32 Index = 0; Index < Calendar.Days.Num(); ++Index)
	{
		const auto& Day = Calendar.Days[Index];
		const auto Box = JournalLayout::GetDay(Index + 1);
		const auto Opacity = Day.bPast ? 0.4f : 1.f;
		InPainter.Outline(Box, Line);

		const auto Number = Box.Min + FVector2f(27.f, 27.f);
		InPainter.Text(FString::FromInt(Index + 1), Number, BodySize, Day.bPast ? FaintInk : Ink, 0.5f, 0.f, Day.bToday);
		constexpr float RingRadius = 21.f;
		if (Day.bToday) InPainter.Brush(MarkLayer, FBox2f(Number - RingRadius, Number + RingRadius), RingBrush, FLinearColor::Transparent);

		constexpr float MarkSide = 42.f;
		const auto Bottom = Box.Max.Y - 32.f;
		if (Day.bFestival) InPainter.Picture(JournalIcons::Festival, FVector2f(Box.Min.X + 24.f, Bottom), MarkSide, Opacity);
		if (Day.bBirthday) InPainter.Picture(JournalIcons::Birthday, FVector2f(Box.Max.X - 24.f, Bottom), MarkSide, Opacity);
	}

	constexpr float FirstY = 270.f;
	constexpr float StepY = 126.f;
	constexpr float PictureSide = 104.f;
	constexpr float TextX = 950.f;
	for (int32 Index = 0; Index < Calendar.Notes.Num(); ++Index)
	{
		const auto& Note = Calendar.Notes[Index];
		const FVector2f Centre(870.f, FirstY + Index * StepY);
		InPainter.Picture(Note.Picture, Centre, PictureSide);
		// The disk of the drawing is this share of its side.
		constexpr float MoonShare = 0.92f;
		if (Note.MoonPhase.IsSet()) InPainter.MoonShadow(Centre, PictureSide * MoonShare * 0.5f, Note.MoonPhase.GetValue());
		InPainter.Text(Note.Title.ToString(), FVector2f(TextX, Centre.Y - 20.f), TitleSize, Ink, 0.f, RightEnd - TextX, true);
		InPainter.Text(Note.Line.ToString(), FVector2f(TextX, Centre.Y + 19.f), BodySize, Ink, 0.f, RightEnd - TextX);
	}
}

void UJournalWidget::PaintVillage(const FJournalPainter& InPainter) const
{
	using namespace JournalWidgetPrivate;

	InPainter.Heading(LOCTEXT("Neighbours", "Neighbours"), FVector2f(LeftEdge, 255.f));
	constexpr float PictureSide = 82.f;
	constexpr float NameX = 215.f;
	constexpr float NameSize = 32.f;
	constexpr float JobGap = 12.f;
	constexpr float HeartsX = 480.f;
	constexpr float HeartStep = 25.f;
	constexpr float HeartRadius = 7.f;
	constexpr float HeartLine = 2.f;
	for (int32 Row = 0; Row < JournalLayout::FriendRows && Village.Friends.IsValidIndex(FirstFriend + Row); ++Row)
	{
		const auto& Friend = Village.Friends[FirstFriend + Row];
		const auto Y = JournalLayout::FriendTop + Row * JournalLayout::FriendStep;
		InPainter.Picture(Friend.Picture, FVector2f(LeftEdge + PictureSide * 0.5f, Y), PictureSide);
		const auto NameWidth = InPainter.Text(Friend.Name.ToString(), FVector2f(NameX, Y - 17.f), NameSize, Ink, 0.f, 0.f, true);
		InPainter.Text(Friend.Job.ToString(), FVector2f(NameX + NameWidth + JobGap, Y - 15.f), SmallSize, FaintInk);
		for (int32 Heart = 0; Heart < Friendship::MaxHearts; ++Heart)
		{
			const FVector2f Centre(HeartsX + Heart * HeartStep, Y + 18.f);
			InPainter.Dot(Centre, HeartRadius, Heart < Friend.Hearts ? Moss : Line);
			if (Heart >= Friend.Hearts) InPainter.Dot(Centre, HeartRadius - HeartLine, Paper);
		}
		InPainter.Text(Friend.Talked.ToString(), FVector2f(NameX, Y + 18.f), SmallSize, FaintInk, 0.f, HeartsX - HeartRadius * 2.f - NameX);
	}

	const auto ListTop = JournalLayout::FriendTop - JournalLayout::FriendStep * 0.5f;
	PaintScrollBar(InPainter, ListTop, ListTop + JournalLayout::FriendStep * JournalLayout::FriendRows, FirstFriend, JournalLayout::FriendRows, Village.Friends.Num());

	InPainter.Heading(Village.BasketName, FVector2f(RightEdge, 255.f));
	if (Village.bBasketDone) InPainter.Text(LOCTEXT("BasketDone", "Complete").ToString(), FVector2f(RightEnd, 255.f), BodySize, Moss, 1.f);
	const auto Column = (RightEnd - RightEdge) / FMath::Max(Village.Basket.Num(), 1);
	for (int32 Index = 0; Index < Village.Basket.Num(); ++Index)
	{
		const auto& Wish = Village.Basket[Index];
		const auto X = RightEdge + Column * (Index + 0.5f);
		InPainter.Icon(Wish.Icon, FVector2f(X, 345.f), 100.f);
		InPainter.Text(Wish.Name.ToString(), FVector2f(X, 420.f), SmallSize, Ink, 0.5f, Column - 8.f);
		InPainter.Text(Wish.Progress, FVector2f(X, 452.f), BodySize, Wish.bDone ? Moss : Ink, 0.5f);
	}

	InPainter.Heading(LOCTEXT("Orders", "Orders"), FVector2f(RightEdge, 540.f));
	constexpr float OrderY = 620.f;
	constexpr float OrderStep = 92.f;
	constexpr float OrderX = 905.f;
	constexpr float RewardWidth = 150.f;
	for (int32 Index = 0; Index < Village.Orders.Num(); ++Index)
	{
		const auto& Wish = Village.Orders[Index];
		const auto Y = OrderY + Index * OrderStep;
		InPainter.Icon(Wish.Icon, FVector2f(850.f, Y), 80.f, Wish.bDone ? 0.5f : 1.f);
		InPainter.Text(FString::Printf(TEXT("%s %s"), *Wish.Progress, *Wish.Name.ToString()), FVector2f(OrderX, Y - 16.f), BodySize, Ink, 0.f, RightEnd - RewardWidth - OrderX);
		InPainter.Text(Wish.bDone ? LOCTEXT("Delivered", "Delivered").ToString() : Wish.Due, FVector2f(OrderX, Y + 17.f), SmallSize, Wish.bDone ? Moss : FaintInk);
		InPainter.Money(MoneyText::Format(Wish.Reward), FVector2f(RightEnd, Y), BodySize);
	}
}

void UJournalWidget::PaintFarmBook(const FJournalPainter& InPainter) const
{
	using namespace JournalWidgetPrivate;

	InPainter.Heading(LOCTEXT("Week", "Earned this week"), FVector2f(LeftEdge, 255.f));
	constexpr float BarStep = 90.f;
	constexpr float BarWidth = 52.f;
	constexpr float BarBottom = 570.f;
	constexpr float BarHeight = 230.f;
	int32 Most = 1;
	for (const auto& Bar : FarmBook.Week) Most = FMath::Max(Most, Bar.Money);
	for (int32 Index = 0; Index < FarmBook.Week.Num(); ++Index)
	{
		const auto& Bar = FarmBook.Week[Index];
		const auto X = LeftEdge + BarStep * (Index + 0.5f);
		const auto Top = BarBottom - BarHeight * FMath::Max(Bar.Money, 0) / Most;
		InPainter.Fill(FBox2f(FVector2f(X - BarWidth * 0.5f, Top), FVector2f(X + BarWidth * 0.5f, BarBottom)), Bar.bToday ? Moss : PaleMoss);
		InPainter.Text(Bar.Label, FVector2f(X, Top - 16.f), SmallSize, Ink, 0.5f);
		InPainter.Text(Bar.Day, FVector2f(X, BarBottom + 22.f), BodySize, Bar.bToday ? Ink : FaintInk, 0.5f, 0.f, Bar.bToday);
	}
	InPainter.Lines({ FVector2f(LeftEdge, BarBottom), FVector2f(LeftEnd, BarBottom) }, FaintInk);

	auto Row = [&InPainter](const FText& InLabel, const FString& InAmount, float InY)
	{
		InPainter.Text(InLabel.ToString(), FVector2f(LeftEdge, InY), BodySize, Ink);
		InPainter.Money(InAmount, FVector2f(LeftEnd, InY), BodySize);
	};
	Row(LOCTEXT("InBin", "In the bin today"), FarmBook.Today, 655.f);
	Row(LOCTEXT("Savings", "Savings"), FarmBook.Savings, 705.f);
	Row(LOCTEXT("Debt", "Debt"), FarmBook.Debt, 755.f);
	InPainter.Text(FarmBook.Tax.ToString(), FVector2f(LeftEdge, 815.f), BodySize, FaintInk, 0.f, LeftEnd - LeftEdge);

	InPainter.Heading(LOCTEXT("Catches", "Best catches"), FVector2f(RightEdge, 255.f));
	if (FarmBook.Catches.IsEmpty()) InPainter.Text(LOCTEXT("NoCatch", "Nothing caught yet.").ToString(), FVector2f(RightEdge, 330.f), BodySize, FaintInk);
	constexpr int32 MaxCatches = 3;
	constexpr float CatchX = 960.f;
	for (int32 Index = 0; Index < FMath::Min(FarmBook.Catches.Num(), MaxCatches); ++Index)
	{
		const auto& Note = FarmBook.Catches[Index];
		const auto Y = 345.f + Index * 90.f;
		InPainter.Picture(Note.Picture, FVector2f(870.f, Y), 100.f);
		InPainter.Text(Note.Title.ToString(), FVector2f(CatchX, Y - 17.f), BodySize, Ink, 0.f, RightEnd - CatchX, true);
		InPainter.Text(Note.Line.ToString(), FVector2f(CatchX, Y + 17.f), BodySize, FaintInk, 0.f, RightEnd - CatchX);
	}

	InPainter.Heading(LOCTEXT("Tools", "Tools"), FVector2f(RightEdge, 630.f));
	const auto Column = (RightEnd - RightEdge) / FMath::Max(FarmBook.Tools.Num(), 1);
	for (int32 Index = 0; Index < FarmBook.Tools.Num(); ++Index)
	{
		const auto& Tool = FarmBook.Tools[Index];
		const auto X = RightEdge + Column * (Index + 0.5f);
		InPainter.Picture(Tool.Picture, FVector2f(X, 725.f), 104.f);
		InPainter.Text(Tool.Title.ToString(), FVector2f(X, 800.f), SmallSize, Ink, 0.5f, Column - 8.f);
		InPainter.Text(Tool.Line.ToString(), FVector2f(X, 832.f), BodySize, FaintInk, 0.5f);
	}
}

void UJournalWidget::PaintMap(const FJournalPainter& InPainter) const
{
	using namespace JournalWidgetPrivate;

	const auto& Area = JournalLayout::MapArea;
	if (!MapTexture)
	{
		InPainter.Text(LOCTEXT("NoMap", "There is no map of this place.").ToString(), Area.GetCenter(), BodySize, FaintInk, 0.5f);
		return;
	}
	InPainter.Brush(FillLayer, Area, MapBrush, FLinearColor::White);
	InPainter.Picture(JournalIcons::Compass, FVector2f(Area.Max.X - 70.f, Area.Min.Y + 70.f), 120.f);

	// Names stand on a strip of paper, or they would be lost among the marks.
	constexpr float StripHeight = 34.f;
	for (const auto& Mark : MapMarks)
	{
		const auto At = Area.Min + Mark.Share * Area.GetSize();
		if (Mark.Name.IsEmpty())
		{
			InPainter.Dot(At, 12.f, Paper);
			InPainter.Dot(At, 9.f, Moss);
			continue;
		}
		// Above the place, or below it where the name would leave the map.
		constexpr float NameDistance = 30.f;
		const auto bAbove = At.Y - NameDistance - StripHeight * 0.5f > Area.Min.Y;
		constexpr float RoomAside = 60.f;
		const FVector2f NameAt(FMath::Clamp(At.X, Area.Min.X + RoomAside, Area.Max.X - RoomAside), At.Y + (bAbove ? -NameDistance : NameDistance));
		const auto Width = InPainter.Text(Mark.Name.ToString(), NameAt, BodySize, Ink, 0.5f, 0.f, true);
		const FVector2f Half(Width * 0.5f + 10.f, StripHeight * 0.5f);
		InPainter.Fill(FBox2f(NameAt - Half, NameAt + Half), Paper.CopyWithNewOpacity(0.8f), PictureLayer);
	}
	for (int32 Index = 0; Index < MapWays.Num(); ++Index)
	{
		const FVector2f End(Area.Max.X - 16.f, Area.Max.Y - 24.f - (MapWays.Num() - 1 - Index) * StripHeight);
		const auto Width = InPainter.Text(MapWays[Index].ToString(), End, BodySize, Ink, 1.f);
		InPainter.Fill(FBox2f(End - FVector2f(Width + 10.f, StripHeight * 0.5f), End + FVector2f(10.f, StripHeight * 0.5f)),
			Paper.CopyWithNewOpacity(0.8f), PictureLayer);
	}
}

#undef LOCTEXT_NAMESPACE
