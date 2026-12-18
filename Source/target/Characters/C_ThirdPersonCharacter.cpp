// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/C_ThirdPersonCharacter.h"

#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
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
	CameraBoom->SocketOffset = InitialCameraSocketOffset + LocalForward * CameraForwardOffset;
}

// Called every frame
void AC_ThirdPersonCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (CameraBoom)
	{
		UpdateCameraFraming();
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
