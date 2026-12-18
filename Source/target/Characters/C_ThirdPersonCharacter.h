// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

class USpringArmComponent;
class UInputAction;
struct FInputActionValue;

#include "C_ThirdPersonCharacter.generated.h"

UCLASS()
class TARGET_API AC_ThirdPersonCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AC_ThirdPersonCharacter();

	/** Horizontal offset toward the top of the screen. Zero restores the original framing. */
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Rotation")
	float CameraYaw = 0.0f;

	// Camera components
	UPROPERTY()
	TObjectPtr<USpringArmComponent> CameraBoom;

	FVector InitialCameraSocketOffset = FVector::ZeroVector;
	void UpdateCameraFraming();

	// Camera input actions
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Input")
	TObjectPtr<UInputAction> CameraRotateHoldAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Input")
	TObjectPtr<UInputAction> CameraMouseDeltaAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Input")
	TObjectPtr<UInputAction> CameraZoomAction;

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
	void FinishCameraRotation();
	virtual void UnPossessed() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	float TargetCameraDistance = 1200.0f;

	// Camera functions
	void StartCameraRotation(const FInputActionValue& Value);
	void StopCameraRotation(const FInputActionValue& Value);
	void RotateCamera(const FInputActionValue& Value);
	void ApplyCameraRotation();
	void ZoomCamera(const FInputActionValue& Value);

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void PawnClientRestart() override;

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// Called to bind functionality to input
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

};
