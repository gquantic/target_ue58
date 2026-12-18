// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/C_ThirdPersonCharacter.h"

#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraRigComponent.h"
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
	CameraRig = CreateDefaultSubobject<UPlayerCameraRigComponent>(TEXT("CameraRig"));

	bUseControllerRotationYaw = false;

}

// Called when the game starts or when spawned
void AC_ThirdPersonCharacter::BeginPlay()
{
	Super::BeginPlay();
	UpdateRunSpeed();

	FPlayerCameraSettings Defaults;
	Defaults.MaxAimCameraOffset = MaxAimCameraOffset;
	Defaults.FreeCursorPanRatio = FreeCursorPanRatio;
	Defaults.AimCameraInterpSpeed = AimCameraInterpSpeed;
	Defaults.AimCameraReturnSpeed = AimCameraReturnSpeed;
	Defaults.AimCameraDeadZone = AimCameraDeadZone;
	Defaults.CameraForwardOffset = CameraForwardOffset;
	Defaults.CameraSensitivity = CameraSensitivity;
	Defaults.CameraZoomStep = CameraZoomStep;
	Defaults.CameraZoomSmoothness = CameraZoomSmoothness;
	Defaults.DefaultCameraDistance = DefaultCameraDistance;
	Defaults.MaxCameraDistance = MaxCameraDistance;
	Defaults.MinimalCameraDistance = MinimalCameraDistance;
	Defaults.CameraPitch = CameraPitch;
	CameraRig->InitializeRig(Defaults, CameraYaw);
}

void AC_ThirdPersonCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	CameraRig->UpdateView(DeltaTime, bIsAimingAtCursor);
}

FRotator AC_ThirdPersonCharacter::GetBaseAimRotation() const
{
	return bIsAimingAtCursor ? GetActorRotation() : Super::GetBaseAimRotation();
}

void AC_ThirdPersonCharacter::UpdateCursorAim()
{
	APlayerController* Player = Cast<APlayerController>(GetController());
	if (!HasAuthority() || !Player || !Player->IsLocalController())
	{
		StopCursorAim();
		return;
	}

	FVector Origin, Ray;
	if (!Player->DeprojectMousePositionToWorld(Origin, Ray))
	{
		return;
	}

	const FVector Location = GetActorLocation();
	FHitResult Hit;
	FVector Target;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(CursorAim), true, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Ray * Player->HitResultTraceDistance,
		ECC_Visibility, Params))
	{
		Target = Hit.ImpactPoint;
	}
	else
	{
		// Keep aiming over gaps in terrain using the horizontal plane at the feet.
		if (Ray.Z >= -KINDA_SMALL_NUMBER)
		{
			return;
		}
		const double FeetZ = Location.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Target = Origin + Ray * ((FeetZ - Origin.Z) / Ray.Z);
	}

	const bool bStarted = !bIsAimingAtCursor;
	if (bStarted)
	{
		UCharacterMovementComponent* Movement = GetCharacterMovement();
		PreviousCrouchedSpeed = Movement->MaxWalkSpeedCrouched;
		Movement->MaxWalkSpeedCrouched *= AimSpeedMultiplier;
		bPreviousOrientToMovement = Movement->bOrientRotationToMovement;
		bPreviousUseDesiredRotation = Movement->bUseControllerDesiredRotation;
		bPreviousUseControllerYaw = bUseControllerRotationYaw;
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
		bUseControllerRotationYaw = false;
		bIsAimingAtCursor = true;
		UpdateRunSpeed();
	}

	const FVector Direction = Target - Location;
	CameraRig->Aim(*Player, Direction, bStarted);
	if (Direction.SizeSquared2D() > FMath::Square(AimDeadZone))
	{
		// Follow the shortest arc without changing the camera-relative movement axes.
		FRotator Facing = GetActorRotation();
		const double DeltaYaw = FRotator::NormalizeAxis(Direction.Rotation().Yaw - Facing.Yaw);
		const double Remaining = FMath::Abs(DeltaYaw);
		const double Ease = AimTurnEaseAngle > 0.0f
			? FMath::Min(1.0, Remaining / AimTurnEaseAngle) : 1.0;
		const double MaxStep = AimTurnRate * GetWorld()->GetDeltaSeconds() * Ease;
		Facing.Yaw += Remaining < 0.1 ? DeltaYaw : FMath::Clamp(DeltaYaw, -MaxStep, MaxStep);
		SetActorRotation(Facing);
	}
}

void AC_ThirdPersonCharacter::StopCursorAim()
{
	CameraRig->StopAim();
	if (bIsAimingAtCursor)
	{
		GetCharacterMovement()->MaxWalkSpeedCrouched = PreviousCrouchedSpeed;
		GetCharacterMovement()->bOrientRotationToMovement = bPreviousOrientToMovement;
		GetCharacterMovement()->bUseControllerDesiredRotation = bPreviousUseDesiredRotation;
		bUseControllerRotationYaw = bPreviousUseControllerYaw;
		bIsAimingAtCursor = false;
		UpdateRunSpeed();
	}
}

void AC_ThirdPersonCharacter::StartFastRun()
{
	if (HasAuthority() && !bFastRunHeld)
	{
		bFastRunHeld = true;
		UpdateRunSpeed();
	}
}

void AC_ThirdPersonCharacter::StopFastRun()
{
	if (bFastRunHeld)
	{
		bFastRunHeld = false;
		UpdateRunSpeed();
	}
}

void AC_ThirdPersonCharacter::UpdateRunSpeed()
{
	if (HasAuthority())
	{
		const float BaseSpeed = bFastRunHeld ? FMath::Max(NormalRunSpeed, FastRunSpeed) : NormalRunSpeed;
		GetCharacterMovement()->MaxWalkSpeed = BaseSpeed * (bIsAimingAtCursor ? AimSpeedMultiplier : 1.0f);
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

	if (FastRunHoldAction)
	{
		EnhancedInput->BindAction(FastRunHoldAction, ETriggerEvent::Triggered, this, &AC_ThirdPersonCharacter::StartFastRun);
		EnhancedInput->BindAction(FastRunHoldAction, ETriggerEvent::Completed, this, &AC_ThirdPersonCharacter::StopFastRun);
		EnhancedInput->BindAction(FastRunHoldAction, ETriggerEvent::Canceled, this, &AC_ThirdPersonCharacter::StopFastRun);
	}

	if (AimAction)
	{
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Triggered, this, &AC_ThirdPersonCharacter::UpdateCursorAim);
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Completed, this, &AC_ThirdPersonCharacter::StopCursorAim);
		EnhancedInput->BindAction(AimAction, ETriggerEvent::Canceled, this, &AC_ThirdPersonCharacter::StopCursorAim);
	}

	CameraRig->BindInput(EnhancedInput, CameraRotateHoldAction, CameraMouseDeltaAction, CameraZoomAction);
}

void AC_ThirdPersonCharacter::UnPossessed()
{
	StopFastRun();
	StopCursorAim();
	CameraRig->FinishCameraRotation();
	Super::UnPossessed();
}

void AC_ThirdPersonCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	CameraRig->RestartView();
}
