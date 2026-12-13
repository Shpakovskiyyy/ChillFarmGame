using UnrealBuildTool;

public class ChillFarmGameEditor : ModuleRules
{
	public ChillFarmGameEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		OverridePackageType = PackageOverrideType.EditorOnly;
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		
		PublicIncludePaths.AddRange(new [] 
		{
			"ChillFarmGameEditor/TileMutationHistoryEditor",
			"ChillFarmGameEditor/TileMutationHistoryEditor/Widgets",
			"ChillFarmGameEditor/Setup",
			"ChillFarmGameEditor/Animation"
		});
		
		PublicDependencyModuleNames.AddRange(new []
		{
			"Core",
			"CoreUObject",
			"Engine"
		});
		
        PrivateDependencyModuleNames.AddRange(new [] 
        { 
	        "UnrealEd",
	        "BlueprintGraph",
	        "EditorSubsystem",
	        "Slate",
	        "SlateCore",
	        "ToolMenus",
	        "LevelEditor",
	        "InputCore",
	        "MaterialEditor",
	        "RHI",
	        "MeshDescription",
	        "StaticMeshDescription",
	        "AssetRegistry",
	        "DataValidation",
	        "DeveloperSettings",
	        "ChillFarmGame",
        });
    }
}
