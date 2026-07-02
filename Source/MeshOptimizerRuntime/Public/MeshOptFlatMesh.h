#pragma once

#include "CoreMinimal.h"
#include "MeshOpt.h"

struct FMeshDescription;

namespace MeshOpt
{
	// One material section: a contiguous range of Indices that came from one polygon group.
	struct FFlatMeshSection
	{
		FName MaterialSlotName;
		int32 FirstIndex = 0;
		int32 NumIndices = 0;
	};

	// SoA snapshot of a static mesh, one entry per original vertex instance.
	// Positions of instances that shared an FVertexID stay bit-identical, so welding by binary
	// equality (and re-welding on rebuild) reconstructs the original connectivity exactly.
	struct FFlatMesh
	{
		TArray<FVector3f> Positions;
		TArray<FVector3f> Normals;
		TArray<FVector3f> Tangents;
		TArray<float> BinormalSigns;
		TArray<FVector4f> Colors; // empty when the source had no color attribute
		TArray<TArray<FVector2f>> UVChannels;

		TArray<uint32> Indices; // triangle list, grouped by section
		TArray<FFlatMeshSection> Sections;

		int32 NumVertices() const { return Positions.Num(); }
		int32 NumTriangles() const { return Indices.Num() / 3; }
	};

	enum class EOptimizePasses : uint8
	{
		None        = 0,
		Weld        = 1 << 0, // collapse binary-identical vertices (reindex)
		VertexCache = 1 << 1, // per-section index reorder for vertex shader reuse
		Overdraw    = 1 << 2, // per-section index reorder to reduce overdraw (runs after VertexCache)
		VertexFetch = 1 << 3, // vertex reorder for fetch locality; drops unused vertices
		AllLossless = (1 << 0) | (1 << 1) | (1 << 2) | (1 << 3),
	};
	ENUM_CLASS_FLAGS(EOptimizePasses)

	// Objective, GPU-model-independent quality metrics for one mesh (all: lower is better).
	// Meaningful mainly as a before/after delta, since absolute values depend on topology.
	struct FMeshAnalysis
	{
		float ACMR = 0.0f;      // avg cache miss ratio: transformed vertices / triangle
		float ATVR = 0.0f;      // avg transform vertex ratio: transformed vertices / vertex (best 1.0)
		float Overdraw = 0.0f;  // shaded / covered pixels (best 1.0)
		float Overfetch = 0.0f; // fetched bytes / vertex buffer size (best 1.0)
		int32 EffectiveVertexSize = 0; // per-vertex byte size used for the overfetch model
	};

	struct FOptimizeStats
	{
		int32 VertexCountBefore = 0; // raw input vertices, before welding
		int32 VertexCountAfter = 0;  // vertices after all passes (welding is what reduces this)
		int32 TriangleCount = 0;
		// Reorder metrics. Both are measured on the SAME (post-weld) vertex set so the delta is
		// honest: `Before` is taken after welding but before any index/vertex reordering; `After`
		// after all passes. The weld's own benefit is the VertexCountBefore -> VertexCountAfter drop.
		FMeshAnalysis Before;
		FMeshAnalysis After;
	};

	// FMeshDescription -> flat SoA buffers (one flat vertex per vertex instance,
	// triangles bucketed into contiguous per-polygon-group sections).
	MESHOPTIMIZERRUNTIME_API FFlatMesh ExtractFlatMesh(const FMeshDescription& MeshDescription);

	// Sum of per-vertex attribute bytes present in the mesh; used as the vertex-fetch model size.
	MESHOPTIMIZERRUNTIME_API int32 GetEffectiveVertexSize(const FFlatMesh& Mesh);

	// Whole-mesh quality metrics (vertex cache / overdraw / vertex fetch).
	MESHOPTIMIZERRUNTIME_API FMeshAnalysis AnalyzeFlatMesh(const FFlatMesh& Mesh);

	// Flat buffers -> FMeshDescription (replaces the contents of OutMeshDescription).
	// Shared FVertexIDs are recovered by welding bit-identical positions; triangles that became
	// degenerate (duplicate corner index) are skipped with a warning.
	MESHOPTIMIZERRUNTIME_API void BuildMeshDescription(const FFlatMesh& FlatMesh, FMeshDescription& OutMeshDescription);

	// Runs the selected lossless passes in place: Weld -> VertexCache -> Overdraw -> VertexFetch.
	MESHOPTIMIZERRUNTIME_API FOptimizeStats OptimizeFlatMesh(FFlatMesh& Mesh, EOptimizePasses Passes = EOptimizePasses::AllLossless, float OverdrawThreshold = 1.05f);
}
