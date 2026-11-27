#include "STileFarmSitesPanel.h"

#include "TileDebugSelectionEditorSubsystem.h"
#include "TileDebugRender/TileDebugHighlightSubsystem.h"
#include "TileDebugRender/TileOverlayData.h"
#include "TileWorldGenerator.h"
#include "TileWorldSubsystem.h"

#include "Editor.h"
#include "EngineUtils.h"
#include "ScopedTransaction.h"
#include "Engine/World.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TileFarmSites"

namespace TileFarmSitesPanel
{
	// Tiles drawn around the centre of a field overlay, each way. A whole 1024 x 1024 map would be a
	// million patches rebuilt every frame; a window of about 100 x 100 follows the selection instead.
	constexpr int32 FieldRadius = 48;

	// How far above the surface the overlay floats, in world units.
	constexpr double SurfaceOffset = 4.0;

	// Red for 0, through yellow, to green for 1.
	FColor Ramp(float InValue01)
	{
		return FLinearColor::LerpUsingHSV(FLinearColor(0.9f, 0.1f, 0.05f), FLinearColor(0.1f, 0.85f, 0.2f), FMath::Clamp(InValue01, 0.f, 1.f)).ToFColor(true);
	}

	const FColor WaterColor(40, 110, 230);
	const FColor RoadColor(70, 60, 50);
	const FColor NoneColor(120, 120, 120);
	const FColor ChosenColor(0, 230, 255);

	FText FormatDistance(int32 InDistance)
	{
		return InDistance == INDEX_NONE ? LOCTEXT("NoDistance", "none on the map") : FText::Format(LOCTEXT("Distance", "{0} tiles"), FText::AsNumber(InDistance));
	}

	FText FormatPercent(float InValue01)
	{
		return FText::AsPercent(InValue01, &FNumberFormattingOptions::DefaultNoGrouping());
	}
}


void STileFarmSitesPanel::Construct(const FArguments& InArgs)
{
	using namespace TileFarmSitesPanel;

	ChildSlot
	[
		SNew(SExpandableArea)
		.InitiallyCollapsed(false)
		.HeaderContent()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("Header", "Farm sites"))
			.Font(FAppStyle::GetFontStyle("BoldFont"))
		]
		.BodyContent()
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot().AutoHeight().Padding(2.f)
			[
				SNew(STextBlock).Text(this, &STileFarmSitesPanel::GetSummaryText).AutoWrapText(true)
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 6.f, 2.f, 2.f)
			[
				SNew(SSegmentedControl<ETileFarmOverlay>)
				.Value_Lambda([this]() { return OverlayMode; })
				.OnValueChanged(this, &STileFarmSitesPanel::SetOverlayMode)
				+ SSegmentedControl<ETileFarmOverlay>::Slot(ETileFarmOverlay::Off).Text(LOCTEXT("OverlayOff", "Off"))
				+ SSegmentedControl<ETileFarmOverlay>::Slot(ETileFarmOverlay::Sites).Text(LOCTEXT("OverlaySites", "Sites"))
					.ToolTip(LOCTEXT("OverlaySitesTip", "Outline every site, red (poor) to green (good). The chosen farm is cyan."))
				+ SSegmentedControl<ETileFarmOverlay>::Slot(ETileFarmOverlay::WaterDistance).Text(LOCTEXT("OverlayWater", "Water"))
					.ToolTip(LOCTEXT("OverlayWaterTip", "Distance to water around the selected tile: green near, red at the settings' WaterFar or more."))
				+ SSegmentedControl<ETileFarmOverlay>::Slot(ETileFarmOverlay::RoadDistance).Text(LOCTEXT("OverlayRoad", "Road"))
					.ToolTip(LOCTEXT("OverlayRoadTip", "Distance to a road around the selected tile: green near, red at the settings' RoadFar or more."))
				+ SSegmentedControl<ETileFarmOverlay>::Slot(ETileFarmOverlay::Fertility).Text(LOCTEXT("OverlayFertility", "Fertility"))
					.ToolTip(LOCTEXT("OverlayFertilityTip", "Fertility around the selected tile: red barren, green 100%."))
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 6.f, 2.f, 2.f)
			[
				SNew(STextBlock).Text(this, &STileFarmSitesPanel::GetSelectedTileText).AutoWrapText(true)
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SButton)
					.Text(LOCTEXT("Choose", "Choose this site as the farm"))
					.ToolTipText(LOCTEXT("ChooseTip", "The game starts the player in the middle of the chosen site. Saved with the level."))
					.IsEnabled_Lambda([this]() { return GetSiteAtSelection() != nullptr; })
					.OnClicked(this, &STileFarmSitesPanel::OnChooseClicked)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("Clear", "Clear"))
					.IsEnabled_Lambda([this]() { return CachedChosenSite != FIntPoint::NoneValue; })
					.OnClicked(this, &STileFarmSitesPanel::OnClearClicked)
				]
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(2.f)
			[
				SNew(STextBlock).Text(this, &STileFarmSitesPanel::GetChosenSiteText).AutoWrapText(true)
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 6.f, 2.f, 2.f)
			[
				SNew(SBox)
				.MaxDesiredHeight(320.f)
				[
					SAssignNew(SiteList, SListView<TSharedPtr<FTileFarmSiteRow>>)
					.ListItemsSource(&Rows)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow(this, &STileFarmSitesPanel::GenerateSiteRow)
					.OnMouseButtonClick(this, &STileFarmSitesPanel::OnSiteRowClicked)
				]
			]
		]
	];

	RegisterActiveTimer(0.2f, FWidgetActiveTimerDelegate::CreateSP(this, &STileFarmSitesPanel::Poll));
}

STileFarmSitesPanel::~STileFarmSitesPanel()
{
	// The overlay belongs to the panel: closing the inspector removes it.
	if (UWorld* World = CachedWorld.Get())
	{
		if (auto* Highlight = World->GetSubsystem<UTileDebugHighlightSubsystem>())
		{
			Highlight->SetOverlay(FTileOverlayData());
		}
	}
}

EActiveTimerReturnType STileFarmSitesPanel::Poll(double InCurrentTime, float InDeltaTime)
{
	UWorld* World = GetEditorWorld();
	const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	const uint32 MapVersion = TileWorld ? TileWorld->GetMapVersion() : 0;
	const ATileWorldGenerator* Generator = FindGenerator(World);
	const FIntPoint Chosen = Generator ? Generator->GetChosenFarmSite() : FIntPoint::NoneValue;

	if (CachedWorld.Get() != World || CachedMapVersion != MapVersion)
	{
		// The overlay of a world that is going away stays behind otherwise.
		if (UWorld* OldWorld = CachedWorld.Get(); OldWorld && OldWorld != World)
		{
			if (auto* Highlight = OldWorld->GetSubsystem<UTileDebugHighlightSubsystem>()) Highlight->SetOverlay(FTileOverlayData());
		}

		CachedWorld = World;
		CachedMapVersion = MapVersion;
		CachedSelection = GetSelectedTile();
		CachedChosenSite = Chosen;
		RecomputeSites();
		RefreshOverlay();
	}
	else if (CachedSelection != GetSelectedTile() || CachedChosenSite != Chosen)
	{
		CachedSelection = GetSelectedTile();
		CachedChosenSite = Chosen;
		RefreshOverlay();
	}
	return EActiveTimerReturnType::Continue;
}

void STileFarmSitesPanel::RecomputeSites()
{
	UWorld* World = CachedWorld.Get();
	const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	const ATileWorldGenerator* Generator = FindGenerator(World);

	Settings = Generator ? Generator->GetFarmSiteSettings() : FFarmSiteSettings();
	SiteMap = FTileFarmSiteMap();
	Rows.Reset();

	if (TileWorld && TileWorld->HasTiles())
	{
		const double Start = FPlatformTime::Seconds();
		SiteMap = TileFarmSites::FindSites(TileWorld->GetGrid(), Settings);
		LastComputeSeconds = FPlatformTime::Seconds() - Start;

		for (int32 Index = 0; Index < SiteMap.Sites.Num(); ++Index)
		{
			TSharedPtr<FTileFarmSiteRow> Row = MakeShared<FTileFarmSiteRow>();
			Row->Rank = Index + 1;
			Row->Site = SiteMap.Sites[Index];
			Rows.Add(Row);
		}
	}

	if (SiteList.IsValid()) SiteList->RequestListRefresh();
}

void STileFarmSitesPanel::RefreshOverlay()
{
	UWorld* World = CachedWorld.Get();
	auto* Highlight = World ? World->GetSubsystem<UTileDebugHighlightSubsystem>() : nullptr;
	const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!Highlight) return;

	FTileOverlayData Overlay;
	if (TileWorld && TileWorld->HasTiles())
	{
		// Fields follow the selection; without one they show around the best site.
		FIntPoint Center = CachedSelection;
		if (!TileWorld->GetGrid().Contains(Center)) Center = SiteMap.Sites.IsEmpty() ? TileWorld->GetGrid().GetSize() / 2 : SiteMap.Sites[0].GetCenter();
		BuildOverlay(TileWorld->GetGrid(), SiteMap, Settings, OverlayMode, Center, TileFarmSitesPanel::FieldRadius, CachedChosenSite, Overlay);
	}
	Highlight->SetOverlay(MoveTemp(Overlay));
}

void STileFarmSitesPanel::BuildOverlay(const FTileGrid& InGrid, const FTileFarmSiteMap& InSites, const FFarmSiteSettings& InSettings,
	ETileFarmOverlay InMode, const FIntPoint& InCenter, int32 InRadius, const FIntPoint& InChosenSite, FTileOverlayData& OutOverlay)
{
	using namespace TileFarmSitesPanel;
	if (InMode == ETileFarmOverlay::Off) return;

	const FTileGridLayout& Layout = InGrid.GetLayout();
	const auto CornerPosition = [&Layout](int32 InX, int32 InY, int32 InLevel)
	{
		return FVector(Layout.Origin.X + InX * Layout.TileSize, Layout.Origin.Y + InY * Layout.TileSize, Layout.LevelToZ(static_cast<uint8>(InLevel)) + SurfaceOffset);
	};

	// Per-tile fields in a window around the centre.
	if (InMode != ETileFarmOverlay::Sites)
	{
		const FIntPoint Min(FMath::Max(0, InCenter.X - InRadius), FMath::Max(0, InCenter.Y - InRadius));
		const FIntPoint Max(FMath::Min(Layout.Size.X - 1, InCenter.X + InRadius), FMath::Min(Layout.Size.Y - 1, InCenter.Y + InRadius));
		OutOverlay.Quads.Reserve((Max.X - Min.X + 1) * (Max.Y - Min.Y + 1));

		for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
		{
			for (int32 X = Min.X; X <= Max.X; ++X)
			{
				const int32 Index = Layout.ToIndex(FIntPoint(X, Y));
				const FTileData& Tile = InGrid.GetTiles()[Index];
				if (!Tile.IsGenerated()) continue;

				FColor Color = NoneColor;
				switch (InMode)
				{
					case ETileFarmOverlay::WaterDistance:
					{
						const int32 Distance = InSites.WaterDistance.IsValidIndex(Index) ? InSites.WaterDistance[Index] : INDEX_NONE;
						Color = Distance == 0 ? WaterColor : Distance == INDEX_NONE ? NoneColor
							: Ramp(TileFarmSites::DistanceScore(Distance, InSettings.WaterNear, InSettings.WaterFar));
						break;
					}
					case ETileFarmOverlay::RoadDistance:
					{
						const int32 Distance = InSites.RoadDistance.IsValidIndex(Index) ? InSites.RoadDistance[Index] : INDEX_NONE;
						Color = Tile.IsWater() ? WaterColor : Distance == 0 ? RoadColor : Distance == INDEX_NONE ? NoneColor
							: Ramp(TileFarmSites::DistanceScore(Distance, InSettings.RoadNear, InSettings.RoadFar));
						break;
					}
					case ETileFarmOverlay::Fertility:
						Color = Tile.IsWater() ? WaterColor : Ramp(Tile.Fertility / 100.f);
						break;
					default:
						break;
				}

				FTileOverlayQuad& Quad = OutOverlay.Quads.AddDefaulted_GetRef();
				Quad.Color = Color;
				Quad.Corners[0] = CornerPosition(X, Y, TileData::GetCornerLevel(Tile, ETileCorner::NorthWest));
				Quad.Corners[1] = CornerPosition(X + 1, Y, TileData::GetCornerLevel(Tile, ETileCorner::NorthEast));
				Quad.Corners[2] = CornerPosition(X + 1, Y + 1, TileData::GetCornerLevel(Tile, ETileCorner::SouthEast));
				Quad.Corners[3] = CornerPosition(X, Y + 1, TileData::GetCornerLevel(Tile, ETileCorner::SouthWest));
			}
		}
	}

	// Site outlines everywhere, the chosen farm on top.
	const auto AddRectangle = [&OutOverlay, &CornerPosition](const FIntPoint& InMin, int32 InSize, int32 InLevel, const FColor& InColor, float InThickness, double InLift)
	{
		FVector Corners[4] = {
			CornerPosition(InMin.X, InMin.Y, InLevel), CornerPosition(InMin.X + InSize, InMin.Y, InLevel),
			CornerPosition(InMin.X + InSize, InMin.Y + InSize, InLevel), CornerPosition(InMin.X, InMin.Y + InSize, InLevel) };
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			FTileOverlayLine& Line = OutOverlay.Lines.AddDefaulted_GetRef();
			Line.Start = Corners[Corner] + FVector(0.0, 0.0, InLift);
			Line.End = Corners[(Corner + 1) % 4] + FVector(0.0, 0.0, InLift);
			Line.Color = InColor;
			Line.Thickness = InThickness;
		}
	};

	for (const FTileFarmSite& Site : InSites.Sites)
	{
		const bool bGood = Site.IsGood(InSettings);
		AddRectangle(Site.Min, Site.Size, Site.Level, Ramp(Site.Score / 100.f), bGood ? 6.f : 2.f, 2.0);
	}

	if (InChosenSite != FIntPoint::NoneValue)
	{
		if (const FTileData* Tile = InGrid.FindTile(InChosenSite))
		{
			const int32 Size = FMath::Max(2, InSettings.PlotSize);
			AddRectangle(InChosenSite, Size, Tile->Height, ChosenColor, 12.f, 6.0);
		}
	}
}

TSharedRef<ITableRow> STileFarmSitesPanel::GenerateSiteRow(TSharedPtr<FTileFarmSiteRow> InRow, const TSharedRef<STableViewBase>& OwnerTable)
{
	using namespace TileFarmSitesPanel;
	const FTileFarmSite& Site = InRow->Site;

	const FText Text = FText::Format(LOCTEXT("SiteRow", "#{0}   score {1}   at ({2}, {3})   fertility {4}%   water {5}   road {6}"),
		FText::AsNumber(InRow->Rank), FText::AsNumber(Site.Score), FText::AsNumber(Site.Min.X), FText::AsNumber(Site.Min.Y),
		FText::AsNumber(FMath::RoundToInt32(Site.Fertility)),
		Site.WaterDistance == INDEX_NONE ? LOCTEXT("RowNone", "-") : FText::AsNumber(Site.WaterDistance),
		Site.RoadDistance == INDEX_NONE ? LOCTEXT("RowNone", "-") : FText::AsNumber(Site.RoadDistance));

	return SNew(STableRow<TSharedPtr<FTileFarmSiteRow>>, OwnerTable)
	.Padding(FMargin(2.f, 1.f))
	[
		SNew(STextBlock)
		.Text(Text)
		.ColorAndOpacity(FSlateColor(FLinearColor(Ramp(Site.Score / 100.f))))
		.ToolTipText(LOCTEXT("SiteRowTip", "Select the middle of this site and move the camera to it."))
	];
}

void STileFarmSitesPanel::OnSiteRowClicked(TSharedPtr<FTileFarmSiteRow> InRow)
{
	UWorld* World = CachedWorld.Get();
	const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!InRow.IsValid() || !TileWorld || !GEditor) return;

	const FTileFarmSite& Site = InRow->Site;
	if (auto* Selection = GEditor->GetEditorSubsystem<UTileDebugSelectionEditorSubsystem>())
	{
		Selection->SelectTile(World, Site.GetCenter());
	}

	// Frame the site with a margin of its own size around it.
	const FTileGridLayout& Layout = TileWorld->GetLayout();
	const FVector Min = Layout.TileCenter(Site.Min - FIntPoint(Site.Size, Site.Size), Site.Level);
	const FVector Max = Layout.TileCenter(Site.GetMax() + FIntPoint(Site.Size, Site.Size), Site.Level + 2);
	GEditor->MoveViewportCamerasToBox(FBox(Min, Max), /*bActiveViewportOnly*/ true);
}

FText STileFarmSitesPanel::GetSummaryText() const
{
	if (!CachedWorld.IsValid() || SiteMap.WaterDistance.IsEmpty())
	{
		return LOCTEXT("NoMap", "No generated map in the editor world.");
	}
	if (SiteMap.Sites.IsEmpty())
	{
		return FText::Format(LOCTEXT("NoSites", "No flat place holds a {0} x {0} plot."), FText::AsNumber(Settings.PlotSize));
	}
	return FText::Format(LOCTEXT("Summary", "{0} sites of {1} x {1} tiles, {2} good (score {3} or more), best {4}. Found in {5} s."),
		FText::AsNumber(SiteMap.Sites.Num()), FText::AsNumber(Settings.PlotSize), FText::AsNumber(SiteMap.CountGood(Settings)),
		FText::AsNumber(Settings.GoodScore), FText::AsNumber(SiteMap.Sites[0].Score),
		FText::AsNumber(LastComputeSeconds, &FNumberFormattingOptions().SetMaximumFractionalDigits(2)));
}

FText STileFarmSitesPanel::GetSelectedTileText() const
{
	using namespace TileFarmSitesPanel;

	UWorld* World = CachedWorld.Get();
	const auto* TileWorld = World ? World->GetSubsystem<UTileWorldSubsystem>() : nullptr;
	if (!TileWorld || !TileWorld->GetGrid().Contains(CachedSelection) || SiteMap.WaterDistance.IsEmpty())
	{
		return LOCTEXT("NoSelection", "Click a tile to see how far it is from water and roads, and the site it is part of.");
	}

	const int32 Index = TileWorld->GetLayout().ToIndex(CachedSelection);
	const FText Distances = FText::Format(LOCTEXT("TileDistances", "Selected tile: water {0}, road {1}."),
		FormatDistance(SiteMap.WaterDistance[Index]), FormatDistance(SiteMap.RoadDistance[Index]));

	const FTileFarmSite* Site = GetSiteAtSelection();
	if (!Site) return FText::Format(LOCTEXT("NotOnSite", "{0}\nNot on a farm site."), Distances);

	const int32 Rank = SiteMap.Sites.IndexOfByPredicate([Site](const FTileFarmSite& Other) { return &Other == Site; }) + 1;
	return FText::Format(LOCTEXT("OnSite",
		"{0}\nSite #{1} at ({2}, {3}), score {4}{5}:\n"
		"   fertility {6} (mean {7}%), weight {8}\n"
		"   water {9} ({10} from its edge), weight {11}\n"
		"   road {12} ({13} from its edge), weight {14}\n"
		"   room {15} ({16} tiles in its flat area), weight {17}"),
		Distances, FText::AsNumber(Rank), FText::AsNumber(Site->Min.X), FText::AsNumber(Site->Min.Y), FText::AsNumber(Site->Score),
		Site->IsGood(Settings) ? LOCTEXT("Good", ", a good one") : FText::GetEmpty(),
		FormatPercent(Site->FertilityScore), FText::AsNumber(FMath::RoundToInt32(Site->Fertility)), FText::AsNumber(Settings.FertilityWeight),
		FormatPercent(Site->WaterScore), FormatDistance(Site->WaterDistance), FText::AsNumber(Settings.WaterWeight),
		FormatPercent(Site->RoadScore), FormatDistance(Site->RoadDistance), FText::AsNumber(Settings.RoadWeight),
		FormatPercent(Site->RoomScore), FText::AsNumber(Site->AreaTiles), FText::AsNumber(Settings.RoomWeight));
}

FText STileFarmSitesPanel::GetChosenSiteText() const
{
	if (CachedChosenSite == FIntPoint::NoneValue) return LOCTEXT("NoChoice", "No farm chosen: the game starts at the PlayerStart.");

	const FTileFarmSite* Site = SiteMap.Sites.FindByPredicate([this](const FTileFarmSite& Other) { return Other.Min == CachedChosenSite; });
	return Site
		? FText::Format(LOCTEXT("Chosen", "Farm: the site at ({0}, {1}), score {2}. Play starts there."), FText::AsNumber(CachedChosenSite.X), FText::AsNumber(CachedChosenSite.Y), FText::AsNumber(Site->Score))
		: FText::Format(LOCTEXT("ChosenElsewhere", "Farm: the plot at ({0}, {1}), which is not one of the sites on this map any more."), FText::AsNumber(CachedChosenSite.X), FText::AsNumber(CachedChosenSite.Y));
}

const FTileFarmSite* STileFarmSitesPanel::GetSiteAtSelection() const
{
	return CachedSelection == FIntPoint::NoneValue ? nullptr : SiteMap.FindSiteAt(CachedSelection);
}

FReply STileFarmSitesPanel::OnChooseClicked()
{
	const FTileFarmSite* Site = GetSiteAtSelection();
	ATileWorldGenerator* Generator = FindGenerator(CachedWorld.Get());
	if (Site && Generator)
	{
		const FScopedTransaction Transaction(LOCTEXT("ChooseTransaction", "Choose Farm Site"));
		Generator->SetChosenFarmSite(Site->Min);
	}
	return FReply::Handled();
}

FReply STileFarmSitesPanel::OnClearClicked()
{
	if (ATileWorldGenerator* Generator = FindGenerator(CachedWorld.Get()))
	{
		const FScopedTransaction Transaction(LOCTEXT("ClearTransaction", "Clear Farm Site"));
		Generator->SetChosenFarmSite(FIntPoint::NoneValue);
	}
	return FReply::Handled();
}

void STileFarmSitesPanel::SetOverlayMode(ETileFarmOverlay InMode)
{
	OverlayMode = InMode;
	RefreshOverlay();
}

UWorld* STileFarmSitesPanel::GetEditorWorld()
{
	return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
}

ATileWorldGenerator* STileFarmSitesPanel::FindGenerator(UWorld* InWorld)
{
	if (!InWorld) return nullptr;
	for (TActorIterator<ATileWorldGenerator> It(InWorld); It; ++It) return *It;
	return nullptr;
}

FIntPoint STileFarmSitesPanel::GetSelectedTile()
{
	const auto* Selection = GEditor ? GEditor->GetEditorSubsystem<UTileDebugSelectionEditorSubsystem>() : nullptr;
	return Selection ? Selection->GetSelectedTile() : FIntPoint::NoneValue;
}

#undef LOCTEXT_NAMESPACE
