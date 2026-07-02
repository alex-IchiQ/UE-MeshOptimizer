#include "MeshOptFlatMesh.h"
#include "MeshOptimizerRuntimeModule.h"

#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace MeshOpt
{
	FFlatMesh ExtractFlatMesh(const FMeshDescription& MeshDescription)
	{
		FFlatMesh Out;

		FStaticMeshConstAttributes Attributes(MeshDescription);
		TVertexAttributesConstRef<FVector3f> VertexPositions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesConstRef<FVector3f> InstanceNormals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesConstRef<FVector3f> InstanceTangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesConstRef<float> InstanceBinormalSigns = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesConstRef<FVector4f> InstanceColors = Attributes.GetVertexInstanceColors();
		TVertexInstanceAttributesConstRef<FVector2f> InstanceUVs = Attributes.GetVertexInstanceUVs();
		TPolygonGroupAttributesConstRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();

		const int32 NumInstances = MeshDescription.VertexInstances().Num();
		const int32 NumUVChannels = InstanceUVs.IsValid() ? InstanceUVs.GetNumChannels() : 0;
		const bool bHasColors = InstanceColors.IsValid();

		Out.Positions.Reserve(NumInstances);
		Out.Normals.Reserve(NumInstances);
		Out.Tangents.Reserve(NumInstances);
		Out.BinormalSigns.Reserve(NumInstances);
		if (bHasColors)
		{
			Out.Colors.Reserve(NumInstances);
		}
		Out.UVChannels.SetNum(NumUVChannels);
		for (TArray<FVector2f>& Channel : Out.UVChannels)
		{
			Channel.Reserve(NumInstances);
		}

		// Instance IDs can be sparse after edits, so map them to dense flat indices
		TArray<int32> InstanceToFlat;
		InstanceToFlat.Init(INDEX_NONE, MeshDescription.VertexInstances().GetArraySize());

		for (const FVertexInstanceID InstanceID : MeshDescription.VertexInstances().GetElementIDs())
		{
			InstanceToFlat[InstanceID.GetValue()] = Out.Positions.Num();

			const FVertexID VertexID = MeshDescription.GetVertexInstanceVertex(InstanceID);
			Out.Positions.Add(VertexPositions[VertexID]);
			Out.Normals.Add(InstanceNormals.IsValid() ? InstanceNormals[InstanceID] : FVector3f::ZAxisVector);
			Out.Tangents.Add(InstanceTangents.IsValid() ? InstanceTangents[InstanceID] : FVector3f::XAxisVector);
			Out.BinormalSigns.Add(InstanceBinormalSigns.IsValid() ? InstanceBinormalSigns[InstanceID] : 1.0f);
			if (bHasColors)
			{
				Out.Colors.Add(InstanceColors[InstanceID]);
			}
			for (int32 ChannelIndex = 0; ChannelIndex < NumUVChannels; ++ChannelIndex)
			{
				Out.UVChannels[ChannelIndex].Add(InstanceUVs.Get(InstanceID, ChannelIndex));
			}
		}

		// Bucket triangles by polygon group so each section is one contiguous index range
		TMap<FPolygonGroupID, int32> GroupToSection;
		TArray<TArray<uint32>> SectionIndices;
		for (const FPolygonGroupID GroupID : MeshDescription.PolygonGroups().GetElementIDs())
		{
			GroupToSection.Add(GroupID, Out.Sections.Num());
			FFlatMeshSection& Section = Out.Sections.AddDefaulted_GetRef();
			Section.MaterialSlotName = SlotNames.IsValid() ? SlotNames[GroupID] : NAME_None;
			SectionIndices.AddDefaulted();
		}

		for (const FTriangleID TriangleID : MeshDescription.Triangles().GetElementIDs())
		{
			const int32 SectionIndex = GroupToSection.FindChecked(MeshDescription.GetTrianglePolygonGroup(TriangleID));
			TArrayView<const FVertexInstanceID> TriInstances = MeshDescription.GetTriangleVertexInstances(TriangleID);
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				SectionIndices[SectionIndex].Add(static_cast<uint32>(InstanceToFlat[TriInstances[Corner].GetValue()]));
			}
		}

		Out.Indices.Reserve(MeshDescription.Triangles().Num() * 3);
		for (int32 SectionIndex = 0; SectionIndex < Out.Sections.Num(); ++SectionIndex)
		{
			FFlatMeshSection& Section = Out.Sections[SectionIndex];
			Section.FirstIndex = Out.Indices.Num();
			Section.NumIndices = SectionIndices[SectionIndex].Num();
			Out.Indices.Append(SectionIndices[SectionIndex]);
		}

		return Out;
	}

	void BuildMeshDescription(const FFlatMesh& FlatMesh, FMeshDescription& OutMeshDescription)
	{
		OutMeshDescription.Empty();

		FStaticMeshAttributes Attributes(OutMeshDescription);
		Attributes.Register();

		TVertexAttributesRef<FVector3f> VertexPositions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> InstanceNormals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> InstanceTangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> InstanceBinormalSigns = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector4f> InstanceColors = Attributes.GetVertexInstanceColors();
		TVertexInstanceAttributesRef<FVector2f> InstanceUVs = Attributes.GetVertexInstanceUVs();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();

		const int32 NumUVChannels = FlatMesh.UVChannels.Num();
		if (NumUVChannels > 0)
		{
			InstanceUVs.SetNumChannels(NumUVChannels);
		}

		const int32 NumFlat = FlatMesh.NumVertices();
		const bool bHasColors = FlatMesh.Colors.Num() == NumFlat;

		// Recover shared mesh vertices by welding bit-identical positions
		const FVertexRemap PositionRemap = GenerateVertexRemap<FVector3f>(FlatMesh.Indices, FlatMesh.Positions);

		OutMeshDescription.ReserveNewVertices(PositionRemap.UniqueVertexCount);
		TArray<FVertexID> UniqueVertexIDs;
		UniqueVertexIDs.Init(FVertexID(INDEX_NONE), PositionRemap.UniqueVertexCount);

		for (int32 FlatIndex = 0; FlatIndex < NumFlat; ++FlatIndex)
		{
			const uint32 UniqueIndex = PositionRemap.Remap[FlatIndex];
			if (UniqueIndex == ~0u) // vertex not referenced by any triangle
			{
				continue;
			}
			if (UniqueVertexIDs[UniqueIndex] == FVertexID(INDEX_NONE))
			{
				const FVertexID VertexID = OutMeshDescription.CreateVertex();
				VertexPositions[VertexID] = FlatMesh.Positions[FlatIndex];
				UniqueVertexIDs[UniqueIndex] = VertexID;
			}
		}

		// One vertex instance per flat vertex
		OutMeshDescription.ReserveNewVertexInstances(NumFlat);
		TArray<FVertexInstanceID> InstanceIDs;
		InstanceIDs.Init(FVertexInstanceID(INDEX_NONE), NumFlat);

		for (int32 FlatIndex = 0; FlatIndex < NumFlat; ++FlatIndex)
		{
			const uint32 UniqueIndex = PositionRemap.Remap[FlatIndex];
			if (UniqueIndex == ~0u)
			{
				continue;
			}

			const FVertexInstanceID InstanceID = OutMeshDescription.CreateVertexInstance(UniqueVertexIDs[UniqueIndex]);
			InstanceIDs[FlatIndex] = InstanceID;

			InstanceNormals[InstanceID] = FlatMesh.Normals[FlatIndex];
			InstanceTangents[InstanceID] = FlatMesh.Tangents[FlatIndex];
			InstanceBinormalSigns[InstanceID] = FlatMesh.BinormalSigns[FlatIndex];
			InstanceColors[InstanceID] = bHasColors ? FlatMesh.Colors[FlatIndex] : FVector4f(1.0f, 1.0f, 1.0f, 1.0f);
			for (int32 ChannelIndex = 0; ChannelIndex < NumUVChannels; ++ChannelIndex)
			{
				InstanceUVs.Set(InstanceID, ChannelIndex, FlatMesh.UVChannels[ChannelIndex][FlatIndex]);
			}
		}

		OutMeshDescription.ReserveNewPolygonGroups(FlatMesh.Sections.Num());
		OutMeshDescription.ReserveNewTriangles(FlatMesh.NumTriangles());

		int32 NumDegenerateSkipped = 0;
		for (const FFlatMeshSection& Section : FlatMesh.Sections)
		{
			const FPolygonGroupID GroupID = OutMeshDescription.CreatePolygonGroup();
			SlotNames[GroupID] = Section.MaterialSlotName;

			for (int32 Index = Section.FirstIndex; Index + 2 < Section.FirstIndex + Section.NumIndices; Index += 3)
			{
				const uint32 I0 = FlatMesh.Indices[Index];
				const uint32 I1 = FlatMesh.Indices[Index + 1];
				const uint32 I2 = FlatMesh.Indices[Index + 2];
				if (I0 == I1 || I1 == I2 || I0 == I2)
				{
					++NumDegenerateSkipped;
					continue;
				}

				const FVertexInstanceID TriInstances[3] = { InstanceIDs[I0], InstanceIDs[I1], InstanceIDs[I2] };
				OutMeshDescription.CreateTriangle(GroupID, MakeArrayView(TriInstances));
			}
		}

		if (NumDegenerateSkipped > 0)
		{
			UE_LOG(LogMeshOptimizer, Warning, TEXT("BuildMeshDescription: skipped %d degenerate triangle(s)"), NumDegenerateSkipped);
		}
	}

	int32 GetEffectiveVertexSize(const FFlatMesh& Mesh)
	{
		// Models a representative interleaved vertex: sum of the attribute streams actually present.
		int32 Size = sizeof(FVector3f);  // position
		Size += sizeof(FVector3f);       // normal
		Size += sizeof(FVector3f);       // tangent
		Size += sizeof(float);           // binormal sign
		if (Mesh.Colors.Num() > 0)
		{
			Size += sizeof(FVector4f);
		}
		Size += Mesh.UVChannels.Num() * sizeof(FVector2f);
		return Size;
	}

	FMeshAnalysis AnalyzeFlatMesh(const FFlatMesh& Mesh)
	{
		FMeshAnalysis Analysis;
		Analysis.EffectiveVertexSize = GetEffectiveVertexSize(Mesh);

		if (Mesh.Indices.Num() == 0 || Mesh.NumVertices() == 0)
		{
			return Analysis;
		}

		const FVertexCacheStats CacheStats = AnalyzeVertexCache(Mesh.Indices, Mesh.NumVertices());
		Analysis.ACMR = CacheStats.ACMR;
		Analysis.ATVR = CacheStats.ATVR;
		Analysis.Overdraw = AnalyzeOverdraw(Mesh.Indices, Mesh.Positions);
		Analysis.Overfetch = AnalyzeVertexFetch(Mesh.Indices, Mesh.NumVertices(), Analysis.EffectiveVertexSize);
		return Analysis;
	}

	static void ApplyRemapToVertexStreams(FFlatMesh& Mesh, const FVertexRemap& Remap)
	{
		Mesh.Positions = RemapVertexBuffer<FVector3f>(Mesh.Positions, Remap);
		Mesh.Normals = RemapVertexBuffer<FVector3f>(Mesh.Normals, Remap);
		Mesh.Tangents = RemapVertexBuffer<FVector3f>(Mesh.Tangents, Remap);
		Mesh.BinormalSigns = RemapVertexBuffer<float>(Mesh.BinormalSigns, Remap);
		if (Mesh.Colors.Num() > 0)
		{
			Mesh.Colors = RemapVertexBuffer<FVector4f>(Mesh.Colors, Remap);
		}
		for (TArray<FVector2f>& Channel : Mesh.UVChannels)
		{
			Channel = RemapVertexBuffer<FVector2f>(Channel, Remap);
		}
	}

	FOptimizeStats OptimizeFlatMesh(FFlatMesh& Mesh, EOptimizePasses Passes, float OverdrawThreshold)
	{
		FOptimizeStats Stats;
		Stats.VertexCountBefore = Mesh.NumVertices();
		Stats.VertexCountAfter = Stats.VertexCountBefore;
		Stats.TriangleCount = Mesh.NumTriangles();

		if (Mesh.Indices.Num() == 0 || Mesh.NumVertices() == 0)
		{
			return Stats;
		}

		// Weld first: it changes the vertex count, which is why the reorder metrics below must be
		// baselined *after* it (see the AnalyzeFlatMesh call following this block).
		if (EnumHasAnyFlags(Passes, EOptimizePasses::Weld))
		{
			TArray<FVertexStream, TInlineAllocator<16>> Streams;
			Streams.Add({ Mesh.Positions.GetData(), sizeof(FVector3f), sizeof(FVector3f) });
			Streams.Add({ Mesh.Normals.GetData(), sizeof(FVector3f), sizeof(FVector3f) });
			Streams.Add({ Mesh.Tangents.GetData(), sizeof(FVector3f), sizeof(FVector3f) });
			Streams.Add({ Mesh.BinormalSigns.GetData(), sizeof(float), sizeof(float) });
			if (Mesh.Colors.Num() > 0)
			{
				Streams.Add({ Mesh.Colors.GetData(), sizeof(FVector4f), sizeof(FVector4f) });
			}
			for (const TArray<FVector2f>& Channel : Mesh.UVChannels)
			{
				Streams.Add({ Channel.GetData(), sizeof(FVector2f), sizeof(FVector2f) });
			}

			const FVertexRemap Remap = GenerateVertexRemapMulti(
				Mesh.Indices, Mesh.NumVertices(), TConstArrayView<FVertexStream>(Streams.GetData(), Streams.Num()));

			Mesh.Indices = RemapIndexBuffer(Mesh.Indices, Remap);
			ApplyRemapToVertexStreams(Mesh, Remap);
		}

		// Baseline the reorder metrics AFTER welding so Before/After share the same vertex set.
		// ATVR and Overfetch are both divided by vertex count, so measuring across the weld (which
		// shrinks that count) would make them look like regressions even when the reorder helped.
		// The weld's own gain is reported separately as VertexCountBefore -> VertexCountAfter.
		Stats.Before = AnalyzeFlatMesh(Mesh);

		if (EnumHasAnyFlags(Passes, EOptimizePasses::VertexCache))
		{
			for (const FFlatMeshSection& Section : Mesh.Sections)
			{
				const TConstArrayView<uint32> Slice(Mesh.Indices.GetData() + Section.FirstIndex, Section.NumIndices);
				const TArray<uint32> Optimized = OptimizeVertexCache(Slice, Mesh.NumVertices());
				FMemory::Memcpy(Mesh.Indices.GetData() + Section.FirstIndex, Optimized.GetData(), Section.NumIndices * sizeof(uint32));
			}
		}

		if (EnumHasAnyFlags(Passes, EOptimizePasses::Overdraw))
		{
			for (const FFlatMeshSection& Section : Mesh.Sections)
			{
				const TConstArrayView<uint32> Slice(Mesh.Indices.GetData() + Section.FirstIndex, Section.NumIndices);
				const TArray<uint32> Optimized = OptimizeOverdraw(Slice, Mesh.Positions, OverdrawThreshold);
				FMemory::Memcpy(Mesh.Indices.GetData() + Section.FirstIndex, Optimized.GetData(), Section.NumIndices * sizeof(uint32));
			}
		}

		if (EnumHasAnyFlags(Passes, EOptimizePasses::VertexFetch))
		{
			const FVertexRemap Remap = OptimizeVertexFetchRemap(Mesh.Indices, Mesh.NumVertices());
			Mesh.Indices = RemapIndexBuffer(Mesh.Indices, Remap);
			ApplyRemapToVertexStreams(Mesh, Remap);
		}

		Stats.VertexCountAfter = Mesh.NumVertices();
		Stats.After = AnalyzeFlatMesh(Mesh);
		return Stats;
	}
}
