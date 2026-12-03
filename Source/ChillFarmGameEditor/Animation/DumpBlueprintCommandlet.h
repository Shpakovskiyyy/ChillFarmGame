#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DumpBlueprintCommandlet.generated.h"


// Writes Blueprints out as text, so their logic can be read and ported to C++ without the editor:
//   UnrealEditor-Cmd.exe ChillFarmGame.uproject -run=DumpBlueprint -Assets=/Game/A,/Game/B -Out=<folder>
//
// For each Blueprint: one file per graph (event graphs, functions, macros, the anim graph and its
// state machines), in the same text the editor copies to the clipboard, plus <name>.Variables.txt
// listing the Blueprint's own variables with their types and defaults.
UCLASS()
class UDumpBlueprintCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDumpBlueprintCommandlet();

	virtual int32 Main(const FString& Params) override;
};
