using UnrealBuildTool;

public class ChillFarmGame : ModuleRules
{
	public ChillFarmGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.AddRange(new string[] {
			"ChillFarmGame/Crops",
			"ChillFarmGame/Farmer",
			"ChillFarmGame/Farming",
			"ChillFarmGame/Interfaces",
			"ChillFarmGame/Persistent",
			"ChillFarmGame/Player",
			"ChillFarmGame/Resources",
			"ChillFarmGame/Sky",
			"ChillFarmGame/UI",
			"ChillFarmGame/WorldGeneration",
			"ChillFarmGame/WorldFill"
		});
        PublicDependencyModuleNames.AddRange(new string[] { 
	        "Core",
	        "CoreUObject",
	        "Engine",
	        "AnimationCore",
	        "InputCore",
	        "NavigationSystem",
	        "AIModule",
	        "Niagara",
	        "EnhancedInput",
	        "UMG",
	        "Slate",
	        "SlateCore",
	        "DeveloperSettings",
	        "PCG",
	        "ProceduralMeshComponent",
	        "GameplayAbilities",
	        "GameplayTags",
	        "GameplayTasks",
        });
    }
}
