#include "MeshOptimizerRuntimeModule.h"
#include "meshoptimizer.h"

DEFINE_LOG_CATEGORY(LogMeshOptimizer);

void FMeshOptimizerRuntimeModule::StartupModule()
{
	const size_t Bound = meshopt_encodeIndexBufferBound(0, 0);
	UE_LOG(LogMeshOptimizer, Log, TEXT("meshoptimizer %d linked (encodeIndexBufferBound(0,0)=%llu)"), MESHOPTIMIZER_VERSION, (uint64)Bound);
}

void FMeshOptimizerRuntimeModule::ShutdownModule()
{
}

IMPLEMENT_MODULE(FMeshOptimizerRuntimeModule, MeshOptimizerRuntime)
