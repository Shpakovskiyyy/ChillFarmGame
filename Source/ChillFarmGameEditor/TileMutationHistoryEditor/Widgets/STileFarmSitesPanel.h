#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

#include "TileFarmSites.h"

class ATileWorldGenerator;
class UWorld;
struct FTileOverlayData;


// What the panel draws over the map.
enum class ETileFarmOverlay : uint8
{
	Off,
	Sites,
	WaterDistance,
	RoadDistance,
	Fertility,
};


// One row of the site list.
struct FTileFarmSiteRow
{
	int32 Rank = 0;
	FTileFarmSite Site;
};


// The Tile Inspector's Farm Sites section: the prototype of the player's site selection screen.
//
// Finds the farm sites of the editor world's map (TileFarmSites::FindSites with the generator's
// settings) whenever the map is rebuilt, lists them best first, explains the score of the site under
// the selected tile, draws the sites and the per-tile fields they are scored from over the map, and
// picks a site as the farm (ATileWorldGenerator::ChosenFarmSite, where the game starts the player).
class STileFarmSitesPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STileFarmSitesPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~STileFarmSitesPanel() override;

	// Builds what an overlay mode draws. Public so it can be reasoned about apart from the widget.
	// Fields are drawn for the tiles within InRadius of InCenter; site outlines for the whole map.
	static void BuildOverlay(const FTileGrid& InGrid, const FTileFarmSiteMap& InSites, const FFarmSiteSettings& InSettings,
		ETileFarmOverlay InMode, const FIntPoint& InCenter, int32 InRadius, const FIntPoint& InChosenSite, FTileOverlayData& OutOverlay);

private:
	EActiveTimerReturnType Poll(double InCurrentTime, float InDeltaTime);
	void RecomputeSites();
	void RefreshOverlay();

	TSharedRef<ITableRow> GenerateSiteRow(TSharedPtr<FTileFarmSiteRow> InRow, const TSharedRef<STableViewBase>& OwnerTable);
	void OnSiteRowClicked(TSharedPtr<FTileFarmSiteRow> InRow);

	FText GetSummaryText() const;
	FText GetSelectedTileText() const;
	FText GetChosenSiteText() const;

	const FTileFarmSite* GetSiteAtSelection() const;
	FReply OnChooseClicked();
	FReply OnClearClicked();

	void SetOverlayMode(ETileFarmOverlay InMode);

	static UWorld* GetEditorWorld();
	static ATileWorldGenerator* FindGenerator(UWorld* InWorld);
	static FIntPoint GetSelectedTile();

private:
	ETileFarmOverlay OverlayMode = ETileFarmOverlay::Sites;

	// What the sites and the overlay were built from. Any difference triggers a rebuild.
	TWeakObjectPtr<UWorld> CachedWorld;
	uint32 CachedMapVersion = MAX_uint32;
	FIntPoint CachedSelection = FIntPoint::NoneValue;
	FIntPoint CachedChosenSite = FIntPoint::NoneValue;

	FFarmSiteSettings Settings;
	FTileFarmSiteMap SiteMap;
	double LastComputeSeconds = 0.0;

	TArray<TSharedPtr<FTileFarmSiteRow>> Rows;
	TSharedPtr<SListView<TSharedPtr<FTileFarmSiteRow>>> SiteList;
};
