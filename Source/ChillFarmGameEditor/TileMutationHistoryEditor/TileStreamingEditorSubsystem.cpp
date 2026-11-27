#include "TileStreamingEditorSubsystem.h"

#include "TileVisualGrid.h"

#include "EngineUtils.h"
#include "LevelEditorViewport.h"


void UTileStreamingEditorSubsystem::Tick(float DeltaTime)
{
	const FLevelEditorViewportClient* Client = GCurrentLevelEditingViewportClient;
	if (!Client || !Client->IsPerspective()) return;

	// Only the editor's own world: in a game the visual grid follows the player.
	UWorld* World = Client->GetWorld();
	if (!World || World->IsGameWorld()) return;

	for (TActorIterator<ATileVisualGrid> It(World); It; ++It)
	{
		It->SetViewFocus(Client->GetViewLocation());
	}
}
