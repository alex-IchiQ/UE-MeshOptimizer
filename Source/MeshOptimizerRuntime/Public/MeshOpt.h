#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "Misc/EnumClassFlags.h"
#include "meshoptimizer.h"

namespace MeshOpt
{
	enum class ESimplifyOptions : uint32
	{
		None            = 0,
		LockBorder      = 1 << 0,
		Sparse          = 1 << 1,
		ErrorAbsolute   = 1 << 2,
		Prune           = 1 << 3,
		Regularize      = 1 << 4,
		Permissive      = 1 << 5,
		RegularizeLight = 1 << 6,
	};
	ENUM_CLASS_FLAGS(ESimplifyOptions)

	struct FSimplifyResult
	{
		TArray<uint32> Indices;
		float ResultError = 0.0f;
	};

	struct FVertexRemap
	{
		TArray<uint32> Remap;
		int32 UniqueVertexCount = 0;
	};

	// One vertex attribute stream for multi-stream operations (mirrors meshopt_Stream).
	struct FVertexStream
	{
		const void* Data = nullptr;
		SIZE_T Size = 0;   // bytes compared per element
		SIZE_T Stride = 0; // bytes between successive elements (>= Size)
	};

	struct FVertexCacheStats
	{
		float ACMR = 0.0f; // transformed vertices / triangle; best 0.5, worst 3.0 (lower is better)
		float ATVR = 0.0f; // transformed vertices / vertex; best 1.0, worst 6.0 (lower is better)
		uint32 VerticesTransformed = 0;
	};

	// Overdraw analysis (software rasterizer): shaded / covered pixels, best case 1.0 (lower is better).
	// Vertex fetch overfetch: fetched bytes / vertex buffer size, best case 1.0 (lower is better).

	// Simplified FIFO cache model. Cache size 16 matches meshoptimizer's own reporting default.
	MESHOPTIMIZERRUNTIME_API FVertexCacheStats AnalyzeVertexCache(TConstArrayView<uint32> Indices, int32 VertexCount, uint32 CacheSize = 16);
	MESHOPTIMIZERRUNTIME_API float AnalyzeOverdraw(TConstArrayView<uint32> Indices, TConstArrayView<FVector3f> VertexPositions);
	MESHOPTIMIZERRUNTIME_API float AnalyzeVertexFetch(TConstArrayView<uint32> Indices, int32 VertexCount, int32 VertexSize);

	// Reorders indices to reduce GPU vertex shader invocations. Lossless.
	MESHOPTIMIZERRUNTIME_API TArray<uint32> OptimizeVertexCache(TConstArrayView<uint32> Indices, int32 VertexCount);

	// Reorders indices to reduce pixel overdraw. Must run on the *output* of OptimizeVertexCache
	// (not the original indices) per meshoptimizer's own requirement. Lossless.
	MESHOPTIMIZERRUNTIME_API TArray<uint32> OptimizeOverdraw(TConstArrayView<uint32> Indices, TConstArrayView<FVector3f> VertexPositions, float Threshold = 1.05f);

	// Remaps an index buffer using a remap table from GenerateVertexRemap. Lossless.
	MESHOPTIMIZERRUNTIME_API TArray<uint32> RemapIndexBuffer(TConstArrayView<uint32> Indices, const FVertexRemap& Remap);

	// Multi-stream weld: vertices are equivalent when all streams compare equal (up to 16 streams).
	// Pass empty Indices for unindexed (triangle soup) input. Lossless.
	MESHOPTIMIZERRUNTIME_API FVertexRemap GenerateVertexRemapMulti(TConstArrayView<uint32> Indices, int32 VertexCount, TConstArrayView<FVertexStream> Streams);

	// Generates a vertex-fetch-locality remap for SoA vertex data; apply it with
	// RemapVertexBuffer per stream and RemapIndexBuffer. Drops unused vertices. Lossless.
	MESHOPTIMIZERRUNTIME_API FVertexRemap OptimizeVertexFetchRemap(TConstArrayView<uint32> Indices, int32 VertexCount);

	// Simplifies a mesh to (approximately) TargetIndexCount indices. Changes geometry — do not
	// apply silently to LOD0, gate behind an explicit LOD-generation step.
	MESHOPTIMIZERRUNTIME_API FSimplifyResult Simplify(TConstArrayView<uint32> Indices, TConstArrayView<FVector3f> VertexPositions, int32 TargetIndexCount, float TargetError, ESimplifyOptions Options = ESimplifyOptions::None);

	// Like Simplify, but incorporates extra per-vertex attributes (UVs, normals, ...) into the error
	// metric. VertexAttributes is tightly packed as AttributeCount floats per vertex. Changes geometry.
	MESHOPTIMIZERRUNTIME_API FSimplifyResult SimplifyWithAttributes(
		TConstArrayView<uint32> Indices,
		TConstArrayView<FVector3f> VertexPositions,
		TConstArrayView<float> VertexAttributes,
		int32 AttributeCount,
		TConstArrayView<float> AttributeWeights,
		TConstArrayView<uint8> VertexLock,
		int32 TargetIndexCount,
		float TargetError,
		ESimplifyOptions Options = ESimplifyOptions::None);

	// Reorders Vertices and remaps Indices in place to improve GPU vertex fetch locality; drops
	// unused vertices. Returns the resulting (unique) vertex count. Lossless.
	template <typename VertexType>
	int32 OptimizeVertexFetch(TArray<VertexType>& Vertices, TArray<uint32>& Indices)
	{
		TArray<VertexType> Destination;
		Destination.SetNumUninitialized(Vertices.Num());

		const size_t UniqueVertexCount = meshopt_optimizeVertexFetch(
			Destination.GetData(), Indices.GetData(), Indices.Num(),
			Vertices.GetData(), Vertices.Num(), sizeof(VertexType));

		Destination.SetNum(static_cast<int32>(UniqueVertexCount), EAllowShrinking::No);
		Vertices = MoveTemp(Destination);
		return static_cast<int32>(UniqueVertexCount);
	}

	// Generates a remap table collapsing binary-equivalent vertices (weld). Lossless.
	// Pass empty Indices for unindexed (triangle soup) input.
	template <typename VertexType>
	FVertexRemap GenerateVertexRemap(TConstArrayView<uint32> Indices, TConstArrayView<VertexType> Vertices)
	{
		FVertexRemap Result;
		Result.Remap.SetNumUninitialized(Vertices.Num());

		// meshoptimizer requires index_count == vertex_count for unindexed input
		const int32 IndexCount = Indices.Num() ? Indices.Num() : Vertices.Num();
		const size_t UniqueVertexCount = meshopt_generateVertexRemap(
			Result.Remap.GetData(), Indices.Num() ? Indices.GetData() : nullptr, IndexCount,
			Vertices.GetData(), Vertices.Num(), sizeof(VertexType));

		Result.UniqueVertexCount = static_cast<int32>(UniqueVertexCount);
		return Result;
	}

	template <typename VertexType>
	TArray<VertexType> RemapVertexBuffer(TConstArrayView<VertexType> Vertices, const FVertexRemap& Remap)
	{
		TArray<VertexType> Destination;
		Destination.SetNumUninitialized(Remap.UniqueVertexCount);

		meshopt_remapVertexBuffer(Destination.GetData(), Vertices.GetData(), Vertices.Num(), sizeof(VertexType), Remap.Remap.GetData());
		return Destination;
	}
}
