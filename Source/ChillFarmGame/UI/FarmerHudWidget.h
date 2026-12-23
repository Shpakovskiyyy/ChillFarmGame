#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "FarmerHudWidget.generated.h"

class UFarmerComponent;


// The always-on corner of the screen: the tool in hand and its state, the farmer's level, money, the day and the
// energy bar; and the
// morning summary of what the night brought.
//
// What villagers say aloud stands over their heads.
//
// Drawn in NativePaint from the owning player's UFarmerComponent every frame, so it needs no bindings
// or widget blueprint. Clicks pass through it.
UCLASS()
class CHILLFARMGAME_API UFarmerHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFarmerHudWidget(const FObjectInitializer& ObjectInitializer);

	// Shown under the tool for a few seconds ("Too tired", "+3 Placeholder crop").
	void ShowMessage(const FText& InMessage, float InSeconds = 2.5f);

	// A panel at the top of the screen for a few seconds: the new day and what was sold overnight.
	void ShowDaySummary(const FText& InTitle, const TArray<FText>& InLines, float InSeconds = 6.f);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	const UFarmerComponent* GetFarmer() const;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer HUD|Look")
	FVector2D Margin = FVector2D(32.f, 32.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer HUD|Look")
	FVector2D EnergyBarSize = FVector2D(220.f, 14.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer HUD|Look")
	FLinearColor PanelColor = FLinearColor(0.08f, 0.07f, 0.05f, 0.7f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer HUD|Look")
	FLinearColor EnergyColor = FLinearColor(0.55f, 0.85f, 0.35f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer HUD|Look")
	FLinearColor LowEnergyColor = FLinearColor(0.9f, 0.35f, 0.25f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer HUD|Look")
	FLinearColor TextColor = FLinearColor(0.98f, 0.95f, 0.88f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer HUD|Look")
	FSlateFontInfo ToolFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Farmer HUD|Look")
	FSlateFontInfo SmallFont;

private:
	FText Message;
	float MessageSecondsLeft = 0.f;

	FText SummaryTitle;
	TArray<FText> SummaryLines;
	float SummarySecondsLeft = 0.f;
};
