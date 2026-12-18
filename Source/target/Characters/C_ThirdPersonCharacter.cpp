// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/C_ThirdPersonCharacter.h"

#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/ICursor.h"
#if PLATFORM_WINDOWS
#include "Engine/GameViewportClient.h"
#include "Widgets/SViewport.h"
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
	void ShowGameplayCursor(APlayerController& Player)
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		Player.SetShowMouseCursor(true);
		Player.SetInputMode(InputMode);
	}
}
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
	UpdateRunSpeed();

	CameraBoom = FindComponentByClass<USpringArmComponent>();

	if (CameraBoom)
	{
		TargetCameraDistance = DefaultCameraDistance;
		CameraBoom->TargetArmLength = DefaultCameraDistance;

		CameraBoom->SetUsingAbsoluteRotation(true);
		InitialCameraSocketOffset = CameraBoom->SocketOffset;
		UpdateCameraFraming();

		ApplyCameraRotation();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("CameraBoom not found on %s"), *GetName());
	
	}
}

void AC_ThirdPersonCharacter::UpdateCameraFraming()
{
	// SocketOffset follows the boom after position lag. Undo pitch to keep the shift horizontal.
	const FVector LocalForward = FRotator(CameraPitch, 0.0f, 0.0f).UnrotateVector(FVector::ForwardVector);
	const FVector LocalAimOffset = FRotator(CameraPitch, CameraYaw, 0.0f).UnrotateVector(CurrentAimOffset);
	CameraBoom->SocketOffset = InitialCameraSocketOffset + LocalForward * CameraForwardOffset + LocalAimOffset;
}

// Called every frame
void AC_ThirdPersonCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (CameraBoom)
	{
		if (!bIsAimingAtCursor)
		{
			TargetAimOffset = FVector::ZeroVector;
			APlayerController* Player = Cast<APlayerController>(GetController());
			FVector Origin, Ray;
			if (FreeCursorPanRatio > 0.0f && Player && Player->IsLocalController() &&
				Player->DeprojectMousePositionToWorld(Origin, Ray) && Ray.Z < -KINDA_SMALL_NUMBER)
			{
				// Project onto the neutral framing plane without tracing terrain or turning the pawn.
				const FVector Anchor = GetActorLocation() + CurrentAimOffset;
				const FVector Point = Origin + Ray * ((Anchor.Z - Origin.Z) / Ray.Z);
				UpdateCursorPan(*Player, Point - Anchor, MaxAimCameraOffset * FreeCursorPanRatio);
			}
		}
		CurrentAimOffset = FMath::VInterpTo(CurrentAimOffset, TargetAimOffset, DeltaTime,
			bIsAimingAtCursor ? AimCameraInterpSpeed : AimCameraReturnSpeed);
		UpdateCameraFraming();
		CameraBoom->TargetArmLength = FMath::FInterpTo(
			CameraBoom->TargetArmLength,
			TargetCameraDistance,
			DeltaTime,
			CameraZoomSmoothness
		);
	}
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

	if (!bIsAimingAtCursor)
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
		TargetCameraDistance = DefaultCameraDistance;
		UpdateRunSpeed();
	}

	const FVector Direction = Target - Location;
	UpdateCursorPan(*Player, Direction, MaxAimCameraOffset);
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

void AC_ThirdPersonCharacter::UpdateCursorPan(APlayerController& Player, const FVector& Direction, float MaxOffset)
{
	TargetAimOffset = FVector::ZeroVector;
	int32 Width, Height;
	Player.GetViewportSize(Width, Height);
	float X, Y;
	FVector2D Anchor;
	// Cancel the existing pan so a stationary cursor cannot amplify the offset.
	if (!CameraBoom || Width <= 0 || Height <= 0 || !Player.GetMousePosition(X, Y) ||
		!Player.ProjectWorldLocationToScreen(GetActorLocation() + CurrentAimOffset, Anchor))
	{
		return;
	}

	const FVector2D Delta = FVector2D(X, Y) - Anchor;
	const double RangeX = Delta.X >= 0 ? Width - Anchor.X : Anchor.X;
	const double RangeY = Delta.Y >= 0 ? Height - Anchor.Y : Anchor.Y;
	if (RangeX <= 0 || RangeY <= 0)
	{
		return;
	}
	const double Reach = FMath::Max(FMath::Abs(Delta.X) / RangeX, FMath::Abs(Delta.Y) / RangeY);
	const double Strength = FMath::Clamp((Reach - AimCameraDeadZone) / (1.0 - AimCameraDeadZone), 0.0, 1.0);
	TargetAimOffset = Direction.GetSafeNormal2D() * (MaxOffset * Strength);
}

void AC_ThirdPersonCharacter::StopCursorAim()
{
	TargetAimOffset = FVector::ZeroVector;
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
	APlayerController* Player = Cast<APlayerController>(GetController());
	if (bIsCameraRotating || !Player || !Player->IsLocalController())
	{
		return;
	}

	if (!FSlateApplication::IsInitialized())
	{
		return;
	}

	FSlateApplication& Slate = FSlateApplication::Get();
	const TSharedPtr<ICursor> Cursor = Slate.GetPlatformCursor();
	if (!Cursor.IsValid() || !Slate.IsActive())
	{
		return;
	}

#if PLATFORM_WINDOWS
	// Platform cursor bounds use desktop pixels, including negative monitor offsets.
	const FVector2D Position = Cursor->GetPosition();
	RotationLockPoint = FIntPoint(FMath::RoundToInt(Position.X), FMath::RoundToInt(Position.Y));
#endif
	RotationController = Player;
	bIsCameraRotating = true;
	RotationActivationHandle = Slate.OnApplicationActivationStateChanged().AddUObject(
		this, &AC_ThirdPersonCharacter::OnRotationActivationChanged);

	Player->SetShowMouseCursor(true);
	Player->SetInputMode(FInputModeGameOnly());
#if PLATFORM_WINDOWS
	// GameOnly queues a viewport-wide lock that can override an immediate lock.
	RotationLockHandle = Slate.OnPostTick().AddUObject(this, &AC_ThirdPersonCharacter::MaintainRotationLock);
	MaintainRotationLock(0.0f);
#endif
}

#if PLATFORM_WINDOWS
void AC_ThirdPersonCharacter::MaintainRotationLock(float DeltaTime)
{
	if (!bIsCameraRotating)
	{
		return;
	}

	APlayerController* Player = RotationController.Get();
	UGameViewportClient* Viewport = Player ? Player->GetWorld()->GetGameViewport() : nullptr;
	const TSharedPtr<SViewport> Widget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
	FSlateApplication& Slate = FSlateApplication::Get();
	if (!Slate.IsActive() || !Widget.IsValid() || (!Widget->HasKeyboardFocus() && !Widget->HasMouseCapture()))
	{
		FinishCameraRotation();
		return;
	}

	const int32 X = RotationLockPoint.X;
	const int32 Y = RotationLockPoint.Y;
	const RECT Bounds{X, Y, X + 1, Y + 1};
	// Reapply the clip after Slate processes viewport capture, without moving the cursor.
	Slate.GetPlatformCursor()->Lock(&Bounds);
}
#endif

void AC_ThirdPersonCharacter::OnRotationActivationChanged(bool bActive)
{
	if (!bActive)
	{
		FinishCameraRotation();
	}
}

void AC_ThirdPersonCharacter::StopCameraRotation(const FInputActionValue& Value)
{
	FinishCameraRotation();
}

void AC_ThirdPersonCharacter::FinishCameraRotation()
{
	if (!bIsCameraRotating)
	{
		return;
	}
	bIsCameraRotating = false;
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		Slate.OnApplicationActivationStateChanged().Remove(RotationActivationHandle);
#if PLATFORM_WINDOWS
		Slate.OnPostTick().Remove(RotationLockHandle);
		RotationLockHandle.Reset();
		const TSharedPtr<ICursor> Cursor = Slate.GetPlatformCursor();
		if (Cursor.IsValid())
		{
			Cursor->Lock(nullptr);
		}
#endif
		if (APlayerController* Player = RotationController.Get())
		{
			ShowGameplayCursor(*Player);
		}
	}
	RotationActivationHandle.Reset();
	RotationController.Reset();
}

void AC_ThirdPersonCharacter::UnPossessed()
{
	StopFastRun();
	StopCursorAim();
	FinishCameraRotation();
	Super::UnPossessed();
}

void AC_ThirdPersonCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FinishCameraRotation();
	Super::EndPlay(EndPlayReason);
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

	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (PlayerController && PlayerController->IsLocalController())
	{
		ShowGameplayCursor(*PlayerController);
	}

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
