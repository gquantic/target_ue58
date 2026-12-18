#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Camera/PlayerCameraProfile.h"
#include "PlayerCameraRigComponent.generated.h"

struct FInputActionValue;
class UInputAction;
class USpringArmComponent;

UCLASS(ClassGroup=(Camera), meta=(BlueprintSpawnableComponent))
class TARGET_API UPlayerCameraRigComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Camera")
	TObjectPtr<UPlayerCameraProfile> Profile;

	UFUNCTION(BlueprintCallable, Category="Camera")
	void SetCameraProfile(UPlayerCameraProfile* NewProfile);

	void InitializeRig(const FPlayerCameraSettings& Defaults, float Yaw);
	void BindInput(class UEnhancedInputComponent* EnhancedInput, UInputAction* CameraRotateHoldAction, UInputAction* CameraMouseDeltaAction, UInputAction* CameraZoomAction);
	void UpdateView(float DeltaTime, bool bIsAimingAtCursor);
	void RestartView();
	void FinishCameraRotation();
	void Aim(APlayerController& Player, const FVector& Direction, bool bStarted);
	void StopAim() { TargetAimOffset = FVector::ZeroVector; }
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	FPlayerCameraSettings Fallback;
	FPlayerCameraSettings Settings;
	float CameraYaw = 0;
	APlayerController* LocalPlayerController() const;
	void UpdateCursorPan(APlayerController& Player, const FVector& Direction, float MaxOffset);
	FVector CurrentAimOffset = FVector::ZeroVector;
	FVector TargetAimOffset = FVector::ZeroVector;
	// Camera components
	UPROPERTY()
	TObjectPtr<USpringArmComponent> CameraBoom;

	FVector InitialCameraSocketOffset = FVector::ZeroVector;
	void UpdateCameraFraming();
	// Camera state
	bool bIsCameraRotating = false;
	FDelegateHandle RotationActivationHandle;
#if PLATFORM_WINDOWS
	FDelegateHandle RotationLockHandle;
	FIntPoint RotationLockPoint = FIntPoint::ZeroValue;
	void MaintainRotationLock(float DeltaTime);
#endif
	void OnRotationActivationChanged(bool bActive);
	TWeakObjectPtr<APlayerController> RotationController;
	float TargetCameraDistance = 1200.0f;

	// Camera functions
	void StartCameraRotation(const FInputActionValue& Value);
	void StopCameraRotation(const FInputActionValue& Value);
	void RotateCamera(const FInputActionValue& Value);
	void ApplyCameraRotation();
	void ZoomCamera(const FInputActionValue& Value);
};
