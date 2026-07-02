using UnrealBuildTool;

public class MeshOptimizerRuntime : ModuleRules
{
	public MeshOptimizerRuntime(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			// Public: MeshOpt.h's templated functions call meshopt_* directly, so consumers need
			// the include path (and link dependency) too, not just this module's own translation units.
			"MeshOptimizerLib",
			// Public: MeshOptFlatMesh.h API takes FMeshDescription
			"MeshDescription",
			"StaticMeshDescription"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"CoreUObject",
			"Engine"
		});
	}
}
