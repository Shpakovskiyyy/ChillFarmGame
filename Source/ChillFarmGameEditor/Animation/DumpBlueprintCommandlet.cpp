#include "DumpBlueprintCommandlet.h"

#include "EdGraphUtilities.h"
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogCFGDumpBlueprint, Log, All);


namespace DumpBlueprintPrivate
{
	void DumpGraph(const UEdGraph& InGraph, const FString& InFilePrefix, int32 InIndex)
	{
		TSet<UObject*> Nodes;
		for (UEdGraphNode* Node : InGraph.Nodes)
		{
			if (Node) Nodes.Add(Node);
		}

		FString Text;
		FEdGraphUtilities::ExportNodesToText(Nodes, Text);

		const auto FilePath = FString::Printf(TEXT("%s.%03d.%s.txt"), *InFilePrefix, InIndex, *InGraph.GetName());
		FFileHelper::SaveStringToFile(Text, *FilePath);
		UE_LOG(LogCFGDumpBlueprint, Display, TEXT("%s: %d nodes"), *FilePath, Nodes.Num());
	}

	void DumpVariables(const UBlueprint& InBlueprint, const FString& InFilePrefix)
	{
		FString Text;
		for (const FBPVariableDescription& Variable : InBlueprint.NewVariables)
		{
			const auto TypeText = UEdGraphSchema_K2::TypeToText(Variable.VarType).ToString();
			Text += FString::Printf(TEXT("%s : %s = %s\n"), *Variable.VarName.ToString(), *TypeText, *Variable.DefaultValue);
		}
		FFileHelper::SaveStringToFile(Text, *(InFilePrefix + TEXT(".Variables.txt")));
	}
}


UDumpBlueprintCommandlet::UDumpBlueprintCommandlet()
{
	IsClient = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UDumpBlueprintCommandlet::Main(const FString& Params)
{
	using namespace DumpBlueprintPrivate;

	FString AssetList;
	FString OutFolder;
	if (!FParse::Value(*Params, TEXT("Assets="), AssetList, false) || !FParse::Value(*Params, TEXT("Out="), OutFolder))
	{
		UE_LOG(LogCFGDumpBlueprint, Error, TEXT("Usage: -run=DumpBlueprint -Assets=/Game/A,/Game/B -Out=<folder>"));
		return 1;
	}

	TArray<FString> AssetPaths;
	AssetList.ParseIntoArray(AssetPaths, TEXT(","));

	int32 Failures = 0;
	for (const FString& AssetPath : AssetPaths)
	{
		const auto* Blueprint = LoadObject<UBlueprint>(nullptr, *AssetPath);
		if (!Blueprint)
		{
			UE_LOG(LogCFGDumpBlueprint, Error, TEXT("Not a Blueprint: %s"), *AssetPath);
			++Failures;
			continue;
		}

		const auto FilePrefix = FPaths::Combine(OutFolder, Blueprint->GetName());
		DumpVariables(*Blueprint, FilePrefix);

		TArray<UEdGraph*> Graphs;
		Blueprint->GetAllGraphs(Graphs);
		for (int32 Index = 0; Index < Graphs.Num(); ++Index)
		{
			// GetAllGraphs also returns graphs nested inside others (state machines, their states and
			// transitions), many sharing a name, so each file is numbered.
			if (Graphs[Index]) DumpGraph(*Graphs[Index], FilePrefix, Index);
		}
	}

	return Failures;
}
