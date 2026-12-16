#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "AimDotWidget.generated.h"


// Marks the centre ray used by the tool and the tile wheel. Clicks pass through it.
UCLASS()
class CHILLFARMGAME_API UAimDotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UAimDotWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
		const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};
