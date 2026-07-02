#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "MeshOptFlatMesh.h"
#include "MeshOptimizerSettings.generated.h"

UCLASS(config = Editor, defaultconfig, meta = (DisplayName = "Mesh Optimizer"))
class MESHOPTIMIZEREDITOR_API UMeshOptimizerSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return FName(TEXT("Plugins")); }

	MeshOpt::EOptimizePasses GetEnabledPasses() const;

	/** Apply the enabled lossless passes to static meshes imported through the Interchange pipeline. */
	UPROPERTY(EditAnywhere, config, Category = "Import Pass")
	bool bOptimizeOnImport = true;

	/** Skip meshes with Nanite enabled: Nanite runs its own clustered pipeline, so index/vertex reordering brings no benefit there. */
	UPROPERTY(EditAnywhere, config, Category = "Import Pass", meta = (EditCondition = "bOptimizeOnImport"))
	bool bSkipNaniteMeshes = true;

	/** Collapse binary-identical vertices (reindex/weld). */
	UPROPERTY(EditAnywhere, config, Category = "Lossless Passes", meta = (EditCondition = "bOptimizeOnImport"))
	bool bWeldVertices = true;

	/** Reorder indices to improve GPU vertex cache reuse. */
	UPROPERTY(EditAnywhere, config, Category = "Lossless Passes", meta = (EditCondition = "bOptimizeOnImport"))
	bool bOptimizeVertexCache = true;

	/** Reorder triangles to reduce pixel overdraw. */
	UPROPERTY(EditAnywhere, config, Category = "Lossless Passes", meta = (EditCondition = "bOptimizeOnImport"))
	bool bOptimizeOverdraw = true;

	/** How much vertex cache efficiency may degrade to reduce overdraw (1.05 = up to 5%). */
	UPROPERTY(EditAnywhere, config, Category = "Lossless Passes", meta = (EditCondition = "bOptimizeOnImport && bOptimizeOverdraw", ClampMin = "1.0", ClampMax = "3.0"))
	float OverdrawThreshold = 1.05f;

	/** Reorder vertices for GPU fetch locality and drop unused vertices. */
	UPROPERTY(EditAnywhere, config, Category = "Lossless Passes", meta = (EditCondition = "bOptimizeOnImport"))
	bool bOptimizeVertexFetch = true;
};
