#include "MainMenuWidget.h"

#include "FarmSaveSubsystem.h"
#include "MenuGameMode.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "MainMenu"

UMainMenuWidget::UMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Title = LOCTEXT("Title", "Chill Farm");
	TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 52);
	ButtonFont = FCoreStyle::GetDefaultFontStyle("Bold", 24);
}

TSharedRef<SWidget> UMainMenuWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		WidgetTree->RootWidget = Root;

		// A dark strip on the left; the scene shows on the rest of the screen.
		auto* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Panel->SetBrushColor(PanelColor);
		Panel->SetPadding(FMargin(48.f, 0.f));
		auto* PanelSlot = Root->AddChildToOverlay(Panel);
		PanelSlot->SetHorizontalAlignment(HAlign_Left);
		PanelSlot->SetVerticalAlignment(VAlign_Fill);

		auto* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Panel->SetContent(Column);

		auto* TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		TitleText->SetText(Title);
		TitleText->SetFont(TitleFont);
		TitleText->SetColorAndOpacity(FSlateColor(TextColor));
		auto* TitleSlot = Column->AddChildToVerticalBox(TitleText);
		TitleSlot->SetPadding(FMargin(0.f, 120.f, 0.f, 48.f));

		ContinueButton = AddButton(*Column, LOCTEXT("Continue", "Continue"));
		NewGameButton = AddButton(*Column, LOCTEXT("NewGame", "New Game"));
		SettingsButton = AddButton(*Column, LOCTEXT("Settings", "Settings"));
		QuitButton = AddButton(*Column, LOCTEXT("Quit", "Quit"));

		ContinueButton->OnClicked.AddDynamic(this, &UMainMenuWidget::HandleContinue);
		NewGameButton->OnClicked.AddDynamic(this, &UMainMenuWidget::HandleNewGame);
		QuitButton->OnClicked.AddDynamic(this, &UMainMenuWidget::HandleQuit);

		ContinueButton->SetIsEnabled(UGameplayStatics::DoesSaveGameExist(UFarmSaveSubsystem::DefaultSlot, 0));
		SettingsButton->SetIsEnabled(false);
	}
	return Super::RebuildWidget();
}

UButton* UMainMenuWidget::AddButton(UVerticalBox& InColumn, const FText& InLabel)
{
	auto* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	auto* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetText(InLabel);
	Label->SetFont(ButtonFont);
	Label->SetColorAndOpacity(FSlateColor(TextColor));
	Button->SetContent(Label);

	auto* ButtonSlot = InColumn.AddChildToVerticalBox(Button);
	ButtonSlot->SetPadding(FMargin(0.f, 8.f));
	ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
	return Button;
}

void UMainMenuWidget::HandleContinue()
{
	// The game mode loads the saved farm by itself when the game map starts.
	OpenGame(FString());
}

void UMainMenuWidget::HandleNewGame()
{
	OpenGame(TEXT("NewGame=1"));
}

void UMainMenuWidget::HandleQuit()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UMainMenuWidget::OpenGame(const FString& InOptions) const
{
	const auto* Mode = Cast<AMenuGameMode>(UGameplayStatics::GetGameMode(this));
	if (!ensureMsgf(Mode, TEXT("The main menu needs the menu game mode"))) return;

	const auto Map = Mode->GetGameMap().GetLongPackageName();
	UGameplayStatics::OpenLevel(this, FName(*Map), true, InOptions);
}

#undef LOCTEXT_NAMESPACE
