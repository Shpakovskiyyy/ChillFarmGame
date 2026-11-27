#pragma once

#include "CoreMinimal.h"
#include "EditorSubsystem.h"
#include "TickableEditorObject.h"
#include "TileStreamingEditorSubsystem.generated.h"


// Hands the level viewport's camera to the tile map's visual grids, so the drawn chunks follow the
// camera in the editor the way they follow the player in a game.
//
// The runtime module cannot ask the editor where its camera is, and the engine only records rendered
// view positions when the viewport redraws, which it skips while the editor is in the background.
UCLASS()
class UTileStreamingEditorSubsystem : public UEditorSubsystem, public FTickableEditorObject
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Always; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTileStreamingEditorSubsystem, STATGROUP_Tickables); }
};
