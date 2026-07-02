#include "MeshOpt.h"

namespace MeshOpt
{
	static uint32 ToMeshoptOptions(ESimplifyOptions Options)
	{
		uint32 Result = 0;
		if (EnumHasAnyFlags(Options, ESimplifyOptions::LockBorder))      Result |= meshopt_SimplifyLockBorder;
		if (EnumHasAnyFlags(Options, ESimplifyOptions::Sparse))          Result |= meshopt_SimplifySparse;
		if (EnumHasAnyFlags(Options, ESimplifyOptions::ErrorAbsolute))   Result |= meshopt_SimplifyErrorAbsolute;
		if (EnumHasAnyFlags(Options, ESimplifyOptions::Prune))           Result |= meshopt_SimplifyPrune;
		if (EnumHasAnyFlags(Options, ESimplifyOptions::Regularize))      Result |= meshopt_SimplifyRegularize;
		if (EnumHasAnyFlags(Options, ESimplifyOptions::Permissive))      Result |= meshopt_SimplifyPermissive;
		if (EnumHasAnyFlags(Options, ESimplifyOptions::RegularizeLight)) Result |= meshopt_SimplifyRegularizeLight;
		return Result;
	}

	FVertexCacheStats AnalyzeVertexCache(TConstArrayView<uint32> Indices, int32 VertexCount, uint32 CacheSize)
	{
		// warp_size/primgroup_size = 0 selects meshoptimizer's simple FIFO model (matches its demo reporting)
		const meshopt_VertexCacheStatistics Raw = meshopt_analyzeVertexCache(
			Indices.GetData(), Indices.Num(), VertexCount, CacheSize, 0, 0);

		FVertexCacheStats Stats;
		Stats.ACMR = Raw.acmr;
		Stats.ATVR = Raw.atvr;
		Stats.VerticesTransformed = Raw.vertices_transformed;
		return Stats;
	}

	float AnalyzeOverdraw(TConstArrayView<uint32> Indices, TConstArrayView<FVector3f> VertexPositions)
	{
		const meshopt_OverdrawStatistics Raw = meshopt_analyzeOverdraw(
			Indices.GetData(), Indices.Num(),
			reinterpret_cast<const float*>(VertexPositions.GetData()), VertexPositions.Num(), sizeof(FVector3f));
		return Raw.overdraw;
	}

	float AnalyzeVertexFetch(TConstArrayView<uint32> Indices, int32 VertexCount, int32 VertexSize)
	{
		const meshopt_VertexFetchStatistics Raw = meshopt_analyzeVertexFetch(
			Indices.GetData(), Indices.Num(), VertexCount, VertexSize);
		return Raw.overfetch;
	}

	TArray<uint32> OptimizeVertexCache(TConstArrayView<uint32> Indices, int32 VertexCount)
	{
		TArray<uint32> Destination;
		Destination.SetNumUninitialized(Indices.Num());

		meshopt_optimizeVertexCache(Destination.GetData(), Indices.GetData(), Indices.Num(), VertexCount);
		return Destination;
	}

	TArray<uint32> OptimizeOverdraw(TConstArrayView<uint32> Indices, TConstArrayView<FVector3f> VertexPositions, float Threshold)
	{
		TArray<uint32> Destination;
		Destination.SetNumUninitialized(Indices.Num());

		meshopt_optimizeOverdraw(
			Destination.GetData(), Indices.GetData(), Indices.Num(),
			reinterpret_cast<const float*>(VertexPositions.GetData()), VertexPositions.Num(), sizeof(FVector3f), Threshold);
		return Destination;
	}

	TArray<uint32> RemapIndexBuffer(TConstArrayView<uint32> Indices, const FVertexRemap& Remap)
	{
		// For unindexed input the identity index buffer has one entry per original vertex
		const int32 IndexCount = Indices.Num() ? Indices.Num() : Remap.Remap.Num();

		TArray<uint32> Destination;
		Destination.SetNumUninitialized(IndexCount);

		meshopt_remapIndexBuffer(Destination.GetData(), Indices.Num() ? Indices.GetData() : nullptr, IndexCount, Remap.Remap.GetData());
		return Destination;
	}

	FVertexRemap GenerateVertexRemapMulti(TConstArrayView<uint32> Indices, int32 VertexCount, TConstArrayView<FVertexStream> Streams)
	{
		check(Streams.Num() > 0 && Streams.Num() <= 16);

		TArray<meshopt_Stream, TInlineAllocator<16>> RawStreams;
		for (const FVertexStream& Stream : Streams)
		{
			RawStreams.Add({ Stream.Data, Stream.Size, Stream.Stride });
		}

		FVertexRemap Result;
		Result.Remap.SetNumUninitialized(VertexCount);

		// meshoptimizer requires index_count == vertex_count for unindexed input
		const int32 IndexCount = Indices.Num() ? Indices.Num() : VertexCount;
		const size_t UniqueVertexCount = meshopt_generateVertexRemapMulti(
			Result.Remap.GetData(), Indices.Num() ? Indices.GetData() : nullptr, IndexCount,
			VertexCount, RawStreams.GetData(), RawStreams.Num());

		Result.UniqueVertexCount = static_cast<int32>(UniqueVertexCount);
		return Result;
	}

	FVertexRemap OptimizeVertexFetchRemap(TConstArrayView<uint32> Indices, int32 VertexCount)
	{
		FVertexRemap Result;
		Result.Remap.SetNumUninitialized(VertexCount);

		const size_t UniqueVertexCount = meshopt_optimizeVertexFetchRemap(
			Result.Remap.GetData(), Indices.GetData(), Indices.Num(), VertexCount);

		Result.UniqueVertexCount = static_cast<int32>(UniqueVertexCount);
		return Result;
	}

	FSimplifyResult Simplify(TConstArrayView<uint32> Indices, TConstArrayView<FVector3f> VertexPositions, int32 TargetIndexCount, float TargetError, ESimplifyOptions Options)
	{
		FSimplifyResult Result;
		Result.Indices.SetNumUninitialized(Indices.Num());

		const size_t OutIndexCount = meshopt_simplify(
			Result.Indices.GetData(), Indices.GetData(), Indices.Num(),
			reinterpret_cast<const float*>(VertexPositions.GetData()), VertexPositions.Num(), sizeof(FVector3f),
			static_cast<size_t>(TargetIndexCount), TargetError, ToMeshoptOptions(Options), &Result.ResultError);

		Result.Indices.SetNum(static_cast<int32>(OutIndexCount), EAllowShrinking::No);
		return Result;
	}

	FSimplifyResult SimplifyWithAttributes(
		TConstArrayView<uint32> Indices,
		TConstArrayView<FVector3f> VertexPositions,
		TConstArrayView<float> VertexAttributes,
		int32 AttributeCount,
		TConstArrayView<float> AttributeWeights,
		TConstArrayView<uint8> VertexLock,
		int32 TargetIndexCount,
		float TargetError,
		ESimplifyOptions Options)
	{
		FSimplifyResult Result;
		Result.Indices.SetNumUninitialized(Indices.Num());

		const size_t OutIndexCount = meshopt_simplifyWithAttributes(
			Result.Indices.GetData(), Indices.GetData(), Indices.Num(),
			reinterpret_cast<const float*>(VertexPositions.GetData()), VertexPositions.Num(), sizeof(FVector3f),
			VertexAttributes.GetData(), AttributeCount * sizeof(float),
			AttributeWeights.GetData(), AttributeCount,
			VertexLock.Num() ? VertexLock.GetData() : nullptr,
			static_cast<size_t>(TargetIndexCount), TargetError, ToMeshoptOptions(Options), &Result.ResultError);

		Result.Indices.SetNum(static_cast<int32>(OutIndexCount), EAllowShrinking::No);
		return Result;
	}
}
