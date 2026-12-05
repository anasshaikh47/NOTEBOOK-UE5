using UnrealBuildTool;

public class NOTEBOOK : ModuleRules
{
	public NOTEBOOK(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"EnhancedInput",
			"InputCore",
			"Paper2D",
			"Slate",
			"SlateCore",
			"UMG"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"AssetRegistry",
				"AssetTools",
				"ImageWrapper",
				"Paper2DEditor",
				"RenderCore",
				"UnrealEd"
			});
		}
	}
}