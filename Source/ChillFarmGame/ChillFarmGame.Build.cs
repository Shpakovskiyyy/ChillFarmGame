using UnrealBuildTool;

public class ChillFarmGame : ModuleRules
{
	public ChillFarmGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// The same seed has to give the same land in the editor and the packaged game, and by default only the editor
		// is built with exact float maths (Docs/Architecture.md, D106).
		FPSemantics = FPSemanticsMode.Precise;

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
			"ChillFarmGame/Wildlife",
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
		// Thread and GPU frame times for CFG.Wildlife.Perf.
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI" });
    }
}
