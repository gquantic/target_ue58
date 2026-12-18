#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerrainGenerator.generated.h"

UCLASS()
class TARGET_API ATerrainGenerator : public AActor
{
    GENERATED_BODY()

public:
    ATerrainGenerator();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain")
    int32 Seed = 12345;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain", meta=(ClampMin="0", ClampMax="450"))
    float MountainHeightMeters = 360;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain", meta=(ClampMin="0", ClampMax="50"))
    float HillHeightMeters = 30;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain", meta=(ClampMin="400", ClampMax="3000"))
    float MountainSpacingMeters = 1400;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Terrain", meta=(ClampMin="-0.4", ClampMax="0.4"))
    float PlainThreshold = 0.05f;

    UFUNCTION(CallInEditor, Category="Terrain")
    void GenerateHeightmap();
};
