#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

MESHOPTIMIZERRUNTIME_API DECLARE_LOG_CATEGORY_EXTERN(LogMeshOptimizer, Log, All);

class FMeshOptimizerRuntimeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
