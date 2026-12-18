// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/C_ThirdPersonCharacter.h"

#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "Camera/CameraComponent.h"
#include "EnhancedInputSubsystems.h"

// Sets default values
AC_ThirdPersonCharacter::AC_ThirdPersonCharacter()
{
 	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

	bUseControllerRotationYaw = false;

}

// Called when the game starts or when spawned
void AC_ThirdPersonCharacter::BeginPlay()
{
	Super::BeginPlay();

	CameraBoom = FindComponentByClass<USpringArmComponent>();

	if (CameraBoom)
	{
		TargetCameraDistance = DefaultCameraDistance;
		CameraBoom->TargetArmLength = DefaultCameraDistance;

		CameraBoom->SetUsingAbsoluteRotation(true);

		ApplyCameraRotation();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("CameraBoom not found on %s"), *GetName());
	
	}
}

// Called every frame
void AC_ThirdPersonCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (CameraBoom)
	{
		CameraBoom->TargetArmLength = FMath::FInterpTo(
			CameraBoom->TargetArmLength,
			TargetCameraDistance,
			DeltaTime,
			CameraZoomSmoothness
		);
	}
}

void AC_ThirdPersonCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);

	if (!EnhancedInput)
	{
		UE_LOG(LogTemp, Warning, TEXT("EnhancedInputComponent not found on %s"), *GetName());
		return;
	}

	if (CameraRotateHoldAction)
	{
		EnhancedInput->BindAction(
			CameraRotateHoldAction,
			ETriggerEvent::Started,
			this,
			&AC_ThirdPersonCharacter::StartCameraRotation
		);

		EnhancedInput->BindAction(
			CameraRotateHoldAction,
			ETriggerEvent::Completed,
			this,
			&AC_ThirdPersonCharacter::StopCameraRotation
		);

		EnhancedInput->BindAction(
			CameraRotateHoldAction,
			ETriggerEvent::Canceled,
			this,
			&AC_ThirdPersonCharacter::StopCameraRotation
		);
	}

	if (CameraMouseDeltaAction)
	{
		EnhancedInput->BindAction(
			CameraMouseDeltaAction,
			ETriggerEvent::Triggered,
			this,
			&AC_ThirdPersonCharacter::RotateCamera
		);
	}

	if (CameraZoomAction)
	{
		EnhancedInput->BindAction(
			CameraZoomAction,
			ETriggerEvent::Triggered,
			this,
			&AC_ThirdPersonCharacter::ZoomCamera
		);
	}
}

void AC_ThirdPersonCharacter::StartCameraRotation(const FInputActionValue& Value)
{
	bIsCameraRotating = true;
}

void AC_ThirdPersonCharacter::StopCameraRotation(const FInputActionValue& Value)
{
	bIsCameraRotating = false;
}

void AC_ThirdPersonCharacter::RotateCamera(const FInputActionValue& Value)
{
	const FVector2D MouseDelta = Value.Get<FVector2D>();

	if (!bIsCameraRotating || !CameraBoom)
	{
		return;
	}

	CameraYaw = FRotator::NormalizeAxis(CameraYaw + MouseDelta.X * CameraSensitivity);
	ApplyCameraRotation();
}

void AC_ThirdPersonCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	if (CameraBoom)
	{
		ApplyCameraRotation();
	}
}

void AC_ThirdPersonCharacter::ApplyCameraRotation()
{
	CameraBoom->SetWorldRotation(
		FRotator(CameraPitch, CameraYaw, 0.0f)
	);

	// Keep the movement axes aligned with the camera without applying its downward pitch.
	if (Controller && IsLocallyControlled())
	{
		FRotator ControlRotation = Controller->GetControlRotation();
		ControlRotation.Yaw = CameraYaw;
		Controller->SetControlRotation(ControlRotation);
	}
}

void AC_ThirdPersonCharacter::ZoomCamera(const FInputActionValue& Value)
{
	if (!CameraBoom)
	{
		return;
	}

	const float ZoomValue = Value.Get<float>();

	TargetCameraDistance = FMath::Clamp(
		TargetCameraDistance - ZoomValue * CameraZoomStep,
		MinimalCameraDistance,
		MaxCameraDistance
	);
}
