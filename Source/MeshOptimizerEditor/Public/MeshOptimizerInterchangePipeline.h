#pragma once

#include "CoreMinimal.h"
#include "InterchangePipelineBase.h"
#include "MeshOptimizerInterchangePipeline.generated.h"

/**
 * Post-import pass: applies the lossless meshoptimizer passes configured in
 * Project Settings -> Plugins -> Mesh Optimizer to imported static meshes.
 * Add this pipeline to a stack in Project Settings -> Interchange -> Pipeline Stacks.
 */
UCLASS(BlueprintType, editinlinenew, meta = (DisplayName = "Mesh Optimizer Pipeline"))
class MESHOPTIMIZEREDITOR_API UMeshOptimizerInterchangePipeline : public UInterchangePipelineBase
{
	GENERATED_BODY()

protected:
	// Runs on the game thread after the factory created the asset, before PostEditChange
	// (i.e. before render data is built) — the right moment to edit the MeshDescription.
	virtual void ExecutePostFactoryPipeline(const UInterchangeBaseNodeContainer* BaseNodeContainer, const FString& NodeKey, UObject* CreatedAsset, bool bIsAReimport) override;

	virtual bool IsScripted() override { return false; }
};
