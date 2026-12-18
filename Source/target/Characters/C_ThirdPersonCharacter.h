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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Input")
	TObjectPtr<UInputAction> FastRunHoldAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Running", meta = (ClampMin = "0", Units = "cm/s"))
	float NormalRunSpeed = 300.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Movement|Running", meta = (ClampMin = "0", Units = "cm/s"))
	float FastRunSpeed = 600.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming|Input")
	TObjectPtr<UInputAction> AimAction;

	UPROPERTY(BlueprintReadOnly, Category = "Aiming")
	bool bIsAimingAtCursor = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming", meta = (ClampMin = "0", Units = "cm"))
	float AimDeadZone = 10.0f;

	/** Maximum yaw speed in degrees per second while aiming. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming|Rotation", meta = (ClampMin = "1.0"))
	float AimTurnRate = 500.0f;

	/** Remaining angle in degrees at which the turn begins to ease out. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming|Rotation", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float AimTurnEaseAngle = 30.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming|Camera", meta = (ClampMin = "0", Units = "cm"))
	float MaxAimCameraOffset = 500.0f;

	/** Fraction of MaxAimCameraOffset available without aiming. Zero disables free cursor pan. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera|Framing", meta = (ClampMin = "0", ClampMax = "1"))
	float FreeCursorPanRatio = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming|Camera", meta = (ClampMin = "0"))
	float AimCameraInterpSpeed = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming|Camera", meta = (ClampMin = "0"))
	float AimCameraReturnSpeed = 7.0f;

	/** Fraction of the distance from the neutral character position to the screen edge. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming|Camera", meta = (ClampMin = "0", ClampMax = "0.99"))
	float AimCameraDeadZone = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aiming|Movement", meta = (ClampMin = "0", ClampMax = "1"))
	float AimSpeedMultiplier = 0.5f;

	virtual FRotator GetBaseAimRotation() const override;

	UFUNCTION(BlueprintPure, Category = "Aiming")
	FVector GetWeaponAimDirection() const { return GetBaseAimRotation().Vector(); }

private:
	void UpdateCursorAim();
	void StopCursorAim();
	void UpdateCursorPan(APlayerController& Player, const FVector& Direction, float MaxOffset);
	FVector CurrentAimOffset = FVector::ZeroVector;
	FVector TargetAimOffset = FVector::ZeroVector;
	void StartFastRun();
	void StopFastRun();
	void UpdateRunSpeed();
	bool bFastRunHeld = false;
	float PreviousCrouchedSpeed = 0.0f;
	bool bPreviousOrientToMovement = false;
	bool bPreviousUseDesiredRotation = false;
	bool bPreviousUseControllerYaw = false;

public:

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
