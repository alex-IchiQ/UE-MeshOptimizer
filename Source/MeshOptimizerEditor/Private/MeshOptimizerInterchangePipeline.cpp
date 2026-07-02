#include "MeshOptimizerInterchangePipeline.h"

#include "MeshOptFlatMesh.h"
#include "MeshOptimizerRuntimeModule.h"
#include "MeshOptimizerSettings.h"

#include "Engine/StaticMesh.h"
#include "MeshDescription.h"

namespace
{
	// Signed percent change from Before to After (negative = improvement, since all metrics are lower-is-better)
	float PercentDelta(float Before, float After)
	{
		return Before > 0.0f ? (After - Before) / Before * 100.0f : 0.0f;
	}
}

void UMeshOptimizerInterchangePipeline::ExecutePostFactoryPipeline(const UInterchangeBaseNodeContainer* BaseNodeContainer, const FString& NodeKey, UObject* CreatedAsset, bool bIsAReimport)
{
	Super::ExecutePostFactoryPipeline(BaseNodeContainer, NodeKey, CreatedAsset, bIsAReimport);

	UStaticMesh* StaticMesh = Cast<UStaticMesh>(CreatedAsset);
	if (!StaticMesh)
	{
		return;
	}

	const UMeshOptimizerSettings* Settings = GetDefault<UMeshOptimizerSettings>();
	if (!Settings->bOptimizeOnImport)
	{
		return;
	}

	const MeshOpt::EOptimizePasses Passes = Settings->GetEnabledPasses();
	if (Passes == MeshOpt::EOptimizePasses::None)
	{
		return;
	}

	if (Settings->bSkipNaniteMeshes && StaticMesh->IsNaniteEnabled())
	{
		UE_LOG(LogMeshOptimizer, Verbose, TEXT("%s: skipped on import (Nanite mesh)"), *StaticMesh->GetName());
		return;
	}

	for (int32 LodIndex = 0; LodIndex < StaticMesh->GetNumSourceModels(); ++LodIndex)
	{
		if (!StaticMesh->IsMeshDescriptionValid(LodIndex))
		{
			continue;
		}
		FMeshDescription* MeshDescription = StaticMesh->GetMeshDescription(LodIndex);
		if (!MeshDescription)
		{
			continue;
		}

		MeshOpt::FFlatMesh FlatMesh = MeshOpt::ExtractFlatMesh(*MeshDescription);
		const MeshOpt::FOptimizeStats Stats = MeshOpt::OptimizeFlatMesh(FlatMesh, Passes, Settings->OverdrawThreshold);
		MeshOpt::BuildMeshDescription(FlatMesh, *MeshDescription);
		StaticMesh->CommitMeshDescription(LodIndex);

		const MeshOpt::FMeshAnalysis& Before = Stats.Before;
		const MeshOpt::FMeshAnalysis& After = Stats.After;
		UE_LOG(LogMeshOptimizer, Log, TEXT("%s LOD%d: optimized on %s | %d tris | weld: %d -> %d verts (%+.1f%%)"),
			*StaticMesh->GetName(), LodIndex, bIsAReimport ? TEXT("reimport") : TEXT("import"),
			Stats.TriangleCount, Stats.VertexCountBefore, Stats.VertexCountAfter,
			PercentDelta(Stats.VertexCountBefore, Stats.VertexCountAfter));
		// Reorder metrics are baselined post-weld, so before/after share the same vertex set.
		UE_LOG(LogMeshOptimizer, Log, TEXT("  reorder (post-weld):"));
		UE_LOG(LogMeshOptimizer, Log, TEXT("    ACMR   %.3f -> %.3f  (%+.1f%%)"), Before.ACMR, After.ACMR, PercentDelta(Before.ACMR, After.ACMR));
		UE_LOG(LogMeshOptimizer, Log, TEXT("    ATVR   %.3f -> %.3f  (%+.1f%%)"), Before.ATVR, After.ATVR, PercentDelta(Before.ATVR, After.ATVR));
		UE_LOG(LogMeshOptimizer, Log, TEXT("    Overdraw  %.3f -> %.3f  (%+.1f%%)"), Before.Overdraw, After.Overdraw, PercentDelta(Before.Overdraw, After.Overdraw));
		UE_LOG(LogMeshOptimizer, Log, TEXT("    Overfetch %.3f -> %.3f  (%+.1f%%)  [vtx %d B]"), Before.Overfetch, After.Overfetch, PercentDelta(Before.Overfetch, After.Overfetch), After.EffectiveVertexSize);
	}
}
