using System.IO;
using UnrealBuildTool;

public class MeshOptimizerLib : ModuleRules
{
	public MeshOptimizerLib(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		bUseRTTI = false;

		PublicIncludePaths.Add(Path.Combine(ModuleDirectory, "Source"));

		// meshoptimizer.h leaves MESHOPTIMIZER_API empty by default (#ifndef-guarded, meant to be
		// overridden by the consumer). Without an explicit export the symbols are invisible outside
		// this module's DLL/dylib/so in modular (editor) builds: LNK2019 on Windows, hidden
		// visibility on Mac/Linux.
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PrivateDefinitions.Add("MESHOPTIMIZER_API=__declspec(dllexport)");
		}
		else
		{
			PrivateDefinitions.Add("MESHOPTIMIZER_API=__attribute__((visibility(\"default\")))");
		}
	}
}
