#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "PlayerCameraProfile.generated.h"

USTRUCT(BlueprintType)
struct TARGET_API FPlayerCameraSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aiming|Camera", meta = (ClampMin = "0", Units = "cm"))
	float MaxAimCameraOffset = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera|Framing", meta = (ClampMin = "0", ClampMax = "1"))
	float FreeCursorPanRatio = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aiming|Camera", meta = (ClampMin = "0"))
	float AimCameraInterpSpeed = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aiming|Camera", meta = (ClampMin = "0"))
	float AimCameraReturnSpeed = 7.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aiming|Camera", meta = (ClampMin = "0", ClampMax = "0.99"))
	float AimCameraDeadZone = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Framing", meta = (Units = "cm"))
	float CameraForwardOffset = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotation")
	float CameraSensitivity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float CameraZoomStep = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Zoom")
	float CameraZoomSmoothness = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Distance")
	float DefaultCameraDistance = 1200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Distance")
	float MaxCameraDistance = 1400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Distance")
	float MinimalCameraDistance = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotation")
	float CameraPitch = -55.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Camera|Rotation")
	bool bAllowRotation = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Aiming|Camera")
	bool bResetZoomOnAim = true;
};

UCLASS(BlueprintType)
class TARGET_API UPlayerCameraProfile : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Camera")
	FPlayerCameraSettings Settings;
};
