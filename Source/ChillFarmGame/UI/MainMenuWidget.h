#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "MainMenuWidget.generated.h"

class UButton;

// The main menu: the title and a column of buttons on the left, the 3D scene showing through on the right.
//
// Built in code from the properties below, so it needs no widget blueprint; a blueprint child can still
// restyle it. Continue is greyed out when there is no save; Settings waits for its own screen.
UCLASS()
class CHILLFARMGAME_API UMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UMainMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	UFUNCTION()
	void HandleContinue();

	UFUNCTION()
	void HandleNewGame();

	UFUNCTION()
	void HandleQuit();

	// Adds a button with a label to the column and returns it.
	UButton* AddButton(class UVerticalBox& InColumn, const FText& InLabel);

	void OpenGame(const FString& InOptions) const;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	FLinearColor PanelColor = FLinearColor(0.08f, 0.07f, 0.05f, 0.6f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	FLinearColor TextColor = FLinearColor(0.98f, 0.95f, 0.88f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	FSlateFontInfo TitleFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	FSlateFontInfo ButtonFont;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Main Menu|Look")
	float PanelWidth = 480.f;

private:
	UPROPERTY(Transient)
	TObjectPtr<UButton> ContinueButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> NewGameButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> QuitButton;
};
