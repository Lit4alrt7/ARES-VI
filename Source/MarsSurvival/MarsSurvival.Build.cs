using UnrealBuildTool;

public class MarsSurvival : ModuleRules
{
	public MarsSurvival(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Allow includes like "Base/MarsBaseModule.h" from anywhere in the module.
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"HTTP",
			"Json",
			"JsonUtilities",
			"ProceduralMeshComponent",
			"MeshDescription",
			"StaticMeshDescription",
			"UMG",
			"Slate",
			"SlateCore",
			"AudioMixer"
		});

		// A.R.I.A.'s voice: the Windows speech API (SAPI 5) renders lines to PCM that the game mixes itself.
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.Add("sapi.lib");
			PublicSystemLibraries.Add("ole32.lib");
		}
	}
}
