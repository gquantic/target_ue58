#include "Camera/PlayerCameraRigComponent.h"
#include "GameFramework/Pawn.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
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

APlayerController* UPlayerCameraRigComponent::LocalPlayerController() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : Cast<APlayerController>(GetOwner());
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UPlayerCameraRigComponent::InitializeRig(const FPlayerCameraSettings& Defaults, float Yaw)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	Fallback = Defaults;
	CameraYaw = Yaw;
	CameraBoom = GetOwner()->FindComponentByClass<USpringArmComponent>();
	if (!CameraBoom) return;
	InitialCameraSocketOffset = CameraBoom->SocketOffset;
	CameraBoom->SetUsingAbsoluteRotation(true);
	SetCameraProfile(Profile);
	CameraBoom->TargetArmLength = TargetCameraDistance;
}

void UPlayerCameraRigComponent::SetCameraProfile(UPlayerCameraProfile* NewProfile)
{
	FinishCameraRotation();
	Profile = NewProfile;
	Settings = Profile ? Profile->Settings : Fallback;
	if (!CameraBoom) return;
	Settings.MinimalCameraDistance = FMath::Max(0.f, Settings.MinimalCameraDistance);
	Settings.MaxCameraDistance = FMath::Max(Settings.MinimalCameraDistance, Settings.MaxCameraDistance);
	Settings.DefaultCameraDistance = FMath::Clamp(Settings.DefaultCameraDistance, Settings.MinimalCameraDistance, Settings.MaxCameraDistance);
	TargetCameraDistance = Settings.DefaultCameraDistance;
	UpdateCameraFraming();
	ApplyCameraRotation();
}

void UPlayerCameraRigComponent::Aim(APlayerController& Player, const FVector& Direction, bool bStarted)
{
	if (bStarted && Settings.bResetZoomOnAim) TargetCameraDistance = Settings.DefaultCameraDistance;
	UpdateCursorPan(Player, Direction, Settings.MaxAimCameraOffset);
}

void UPlayerCameraRigComponent::UpdateCameraFraming()
{
	// SocketOffset follows the boom after position lag. Undo pitch to keep the shift horizontal.
	const FVector LocalForward = FRotator(Settings.CameraPitch, 0.0f, 0.0f).UnrotateVector(FVector::ForwardVector);
	const FVector LocalAimOffset = FRotator(Settings.CameraPitch, CameraYaw, 0.0f).UnrotateVector(CurrentAimOffset);
	CameraBoom->SocketOffset = InitialCameraSocketOffset + LocalForward * Settings.CameraForwardOffset + LocalAimOffset;
}


void UPlayerCameraRigComponent::UpdateView(float DeltaTime, bool bIsAimingAtCursor)
{
	if (!LocalPlayerController()) return;
	if (CameraBoom)
	{
		if (!bIsAimingAtCursor)
		{
			TargetAimOffset = FVector::ZeroVector;
			APlayerController* Player = LocalPlayerController();
			FVector Origin, Ray;
			if (Settings.FreeCursorPanRatio > 0.0f && Player && Player->IsLocalController() &&
				Player->DeprojectMousePositionToWorld(Origin, Ray) && Ray.Z < -KINDA_SMALL_NUMBER)
			{
				// Project onto the neutral framing plane without tracing terrain or turning the pawn.
				const FVector Anchor = GetOwner()->GetActorLocation() + CurrentAimOffset;
				const FVector Point = Origin + Ray * ((Anchor.Z - Origin.Z) / Ray.Z);
				UpdateCursorPan(*Player, Point - Anchor, Settings.MaxAimCameraOffset * Settings.FreeCursorPanRatio);
			}
		}
		CurrentAimOffset = FMath::VInterpTo(CurrentAimOffset, TargetAimOffset, DeltaTime,
			bIsAimingAtCursor ? Settings.AimCameraInterpSpeed : Settings.AimCameraReturnSpeed);
		UpdateCameraFraming();
		CameraBoom->TargetArmLength = FMath::FInterpTo(
			CameraBoom->TargetArmLength,
			TargetCameraDistance,
			DeltaTime,
			Settings.CameraZoomSmoothness
		);
	}
}


void UPlayerCameraRigComponent::UpdateCursorPan(APlayerController& Player, const FVector& Direction, float MaxOffset)
{
	TargetAimOffset = FVector::ZeroVector;
	int32 Width, Height;
	Player.GetViewportSize(Width, Height);
	float X, Y;
	FVector2D Anchor;
	// Cancel the existing pan so a stationary cursor cannot amplify the offset.
	if (!CameraBoom || Width <= 0 || Height <= 0 || !Player.GetMousePosition(X, Y) ||
		!Player.ProjectWorldLocationToScreen(GetOwner()->GetActorLocation() + CurrentAimOffset, Anchor))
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
	const double Strength = FMath::Clamp((Reach - Settings.AimCameraDeadZone) / (1.0 - Settings.AimCameraDeadZone), 0.0, 1.0);
	TargetAimOffset = Direction.GetSafeNormal2D() * (MaxOffset * Strength);
}


void UPlayerCameraRigComponent::BindInput(UEnhancedInputComponent* EnhancedInput, UInputAction* CameraRotateHoldAction, UInputAction* CameraMouseDeltaAction, UInputAction* CameraZoomAction)
{
	if (CameraRotateHoldAction)
	{
		EnhancedInput->BindAction(
			CameraRotateHoldAction,
			ETriggerEvent::Started,
			this,
			&UPlayerCameraRigComponent::StartCameraRotation
		);

		EnhancedInput->BindAction(
			CameraRotateHoldAction,
			ETriggerEvent::Completed,
			this,
			&UPlayerCameraRigComponent::StopCameraRotation
		);

		EnhancedInput->BindAction(
			CameraRotateHoldAction,
			ETriggerEvent::Canceled,
			this,
			&UPlayerCameraRigComponent::StopCameraRotation
		);
	}

	if (CameraMouseDeltaAction)
	{
		EnhancedInput->BindAction(
			CameraMouseDeltaAction,
			ETriggerEvent::Triggered,
			this,
			&UPlayerCameraRigComponent::RotateCamera
		);
	}

	if (CameraZoomAction)
	{
		EnhancedInput->BindAction(
			CameraZoomAction,
			ETriggerEvent::Triggered,
			this,
			&UPlayerCameraRigComponent::ZoomCamera
		);
	}
}

void UPlayerCameraRigComponent::StartCameraRotation(const FInputActionValue& Value)
{
	APlayerController* Player = LocalPlayerController();
	if (!Settings.bAllowRotation || bIsCameraRotating || !Player || !Player->IsLocalController())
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
		this, &UPlayerCameraRigComponent::OnRotationActivationChanged);

	Player->SetShowMouseCursor(true);
	Player->SetInputMode(FInputModeGameOnly());
#if PLATFORM_WINDOWS
	// GameOnly queues a viewport-wide lock that can override an immediate lock.
	RotationLockHandle = Slate.OnPostTick().AddUObject(this, &UPlayerCameraRigComponent::MaintainRotationLock);
	MaintainRotationLock(0.0f);
#endif
}

#if PLATFORM_WINDOWS
void UPlayerCameraRigComponent::MaintainRotationLock(float DeltaTime)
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

void UPlayerCameraRigComponent::OnRotationActivationChanged(bool bActive)
{
	if (!bActive)
	{
		FinishCameraRotation();
	}
}

void UPlayerCameraRigComponent::StopCameraRotation(const FInputActionValue& Value)
{
	FinishCameraRotation();
}

void UPlayerCameraRigComponent::FinishCameraRotation()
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


void UPlayerCameraRigComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FinishCameraRotation();
	Super::EndPlay(EndPlayReason);
}

void UPlayerCameraRigComponent::RotateCamera(const FInputActionValue& Value)
{
	const FVector2D MouseDelta = Value.Get<FVector2D>();

	if (!bIsCameraRotating || !CameraBoom)
	{
		return;
	}

	CameraYaw = FRotator::NormalizeAxis(CameraYaw + MouseDelta.X * Settings.CameraSensitivity);
	ApplyCameraRotation();
}

void UPlayerCameraRigComponent::RestartView()
{
	FinishCameraRotation();

	APlayerController* PlayerController = LocalPlayerController();
	if (PlayerController && PlayerController->IsLocalController())
	{
		ShowGameplayCursor(*PlayerController);
	}

	if (CameraBoom)
	{
		ApplyCameraRotation();
	}
}

void UPlayerCameraRigComponent::ApplyCameraRotation()
{
	CameraBoom->SetWorldRotation(
		FRotator(Settings.CameraPitch, CameraYaw, 0.0f)
	);

	// Keep the movement axes aligned with the camera without applying its downward pitch.
	if (APlayerController* Controller = LocalPlayerController())
	{
		FRotator ControlRotation = Controller->GetControlRotation();
		ControlRotation.Yaw = CameraYaw;
		Controller->SetControlRotation(ControlRotation);
	}
}

void UPlayerCameraRigComponent::ZoomCamera(const FInputActionValue& Value)
{
	if (!CameraBoom)
	{
		return;
	}

	const float ZoomValue = Value.Get<float>();

	TargetCameraDistance = FMath::Clamp(
		TargetCameraDistance - ZoomValue * Settings.CameraZoomStep,
		Settings.MinimalCameraDistance,
		Settings.MaxCameraDistance
	);
}
