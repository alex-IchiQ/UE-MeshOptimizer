#include "MeshOptimizerSettings.h"

MeshOpt::EOptimizePasses UMeshOptimizerSettings::GetEnabledPasses() const
{
	MeshOpt::EOptimizePasses Passes = MeshOpt::EOptimizePasses::None;
	if (bWeldVertices)
	{
		Passes |= MeshOpt::EOptimizePasses::Weld;
	}
	if (bOptimizeVertexCache)
	{
		Passes |= MeshOpt::EOptimizePasses::VertexCache;
	}
	if (bOptimizeOverdraw)
	{
		Passes |= MeshOpt::EOptimizePasses::Overdraw;
	}
	if (bOptimizeVertexFetch)
	{
		Passes |= MeshOpt::EOptimizePasses::VertexFetch;
	}
	return Passes;
}
