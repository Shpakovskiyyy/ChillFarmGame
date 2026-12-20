#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "MainMenuWidget.generated.h"

// The title of the main menu, in the top left corner. The menu entries are the planks of AMenuSign.
//
// Built in code from the properties below, so it needs no widget blueprint; a blueprint child can still
// restyle it.
UCLASS()
class CHILLFARMGAME_API UMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UMainMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	FLinearColor TextColor = FLinearColor(0.98f, 0.95f, 0.88f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	FSlateFontInfo TitleFont;
};
