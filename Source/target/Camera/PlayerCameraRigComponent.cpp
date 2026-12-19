#include "Camera/PlayerCameraRigComponent.h"
#include "World/C_WorldGameState.h"
#include "EngineUtils.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SpotLightComponent.h"
#include "CollisionQueryParams.h"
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


namespace
{
	// Reserve Custom Primitive Data float 31. Zero keeps unmodified meshes visible.
	void SetVisionFade(AActor& Target, float Fade)
	{
		TInlineComponentArray<UPrimitiveComponent*> Parts(&Target);
		for (UPrimitiveComponent* Part : Parts)
		{
			Part->SetCustomPrimitiveDataFloat(31, FMath::SmoothStep(0.f, 1.f, Fade));
		}
	}
}

bool UPlayerCameraRigComponent::IsLitForVision(const AActor& Target)
{
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	// Cache membership only. Moving lights and switches are evaluated live.
	if (Now >= NextLightScan)
	{
		NextLightScan = Now + 0.25;
		VisionLights.Reset();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TInlineComponentArray<UPointLightComponent*> Lights(*It);
			for (UPointLightComponent* Light : Lights)
				VisionLights.Add(Light);
		}
	}

	const FVector Sample = Target.GetActorLocation();
	for (const auto& Entry : VisionLights)
	{
		const UPointLightComponent* Light = Entry.Get();
		if (!Light || !Light->IsRegistered() || !Light->IsVisible() || !Light->bAffectsWorld
			|| Light->Intensity <= 0.f || Light->LightColor.R + Light->LightColor.G + Light->LightColor.B == 0
			|| !Light->GetOwner() || Light->GetOwner()->IsHidden())
			continue;

		const FVector Origin = Light->GetComponentLocation();
		const FVector Ray = Sample - Origin;
		if (Ray.SizeSquared() >= FMath::Square(Light->AttenuationRadius))
			continue;
		if (const auto* Spot = Cast<USpotLightComponent>(Light))
		{
			const double CosLimit = FMath::Cos(FMath::DegreesToRadians(Spot->OuterConeAngle));
			if (FVector::DotProduct(Ray, Spot->GetForwardVector()) < Ray.Size() * CosLimit)
				continue;
		}

		FCollisionQueryParams Params(SCENE_QUERY_STAT(VisionLight), false, &Target);
		Params.AddIgnoredActor(Light->GetOwner());
		if (!World->LineTraceTestByChannel(Origin, Sample, ECC_Visibility, Params))
			return true;
	}
	return false;
}

void UPlayerCameraRigComponent::UpdateVision(APlayerController* Player, float DeltaTime)
{
	if (VisionPlayer.Get() != Player || !Player)
	{
		if (APlayerController* Previous = VisionPlayer.Get())
		{
			for (auto Target : VisionHidden)
			{
				if (Target.IsValid())
					Previous->HiddenActors.Remove(Target.Get());
			}
		}
		for (const auto& Entry : VisionFades)
			if (Entry.Key.IsValid())
				SetVisionFade(*Entry.Key.Get(), 0.f);
		VisionFades.Reset();
		VisionHoldRemaining.Reset();
		VisionHidden.Reset();
		VisionPlayer = Player;
	}
	if (!Player)
		return;

	if (const auto* Clock = GetWorld()->GetGameState<AC_WorldGameState>())
	{
		NightFactor = Clock->GetNightFactor();
	}
	const float Night = FMath::Clamp(NightFactor, 0.f, 1.f);
	const float Angle = FMath::Clamp(FMath::Lerp(DayAngle, NightAngle, Night), 0.f, 180.f);
	const double Limit = FMath::Cos(FMath::DegreesToRadians(Angle * 0.5));
	const double MaxRange = FMath::Max(0.f, DayRange);
	const double Range = FMath::Clamp(FMath::Lerp(DayRange, NightRange, Night), 0.f, static_cast<float>(MaxRange));
	const FVector Forward = GetOwner()->GetActorForwardVector().GetSafeNormal2D();
	TSet<TWeakObjectPtr<AActor>> Next;
	TMap<TWeakObjectPtr<AActor>, float> Holds;
	TMap<TWeakObjectPtr<AActor>, float> Fades;
	// Primitive data is shared between views. Keep split-screen hiding per controller.
	const float Step = VisionFadeSeconds > 0.f && GetWorld()->GetNumPlayerControllers() == 1
		? DeltaTime / VisionFadeSeconds : 1.f;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Target = *It;
		if (Target == GetOwner() || Target->IsAttachedTo(GetOwner()) || Target->ActorHasTag(TEXT("AlwaysVisible")))
			continue;
		const auto* Root = Cast<UPrimitiveComponent>(Target->GetRootComponent());
		if (!Target->IsA<APawn>() && !(Root && Root->Mobility == EComponentMobility::Movable)
			&& !Target->ActorHasTag(TEXT("VisionDynamic")))
			continue;

		const FVector Offset = Target->GetActorLocation() - GetOwner()->GetActorLocation();
		const double Distance = Offset.Size2D();
		// The hard cap also overrides any pending hold or fade, independent of zoom.
		if (Distance > MaxRange)
		{
			if (VisionHidden.Contains(Target) || !Player->HiddenActors.Contains(Target))
			{
				if (!VisionHidden.Contains(Target))
					Player->HiddenActors.Add(Target);
				Next.Add(Target);
			}
			continue;
		}
		const bool bInCone = FVector::DotProduct(Forward, Offset) >= Distance * Limit
			&& (Distance <= Range || (Night > 0.f && IsLitForVision(*Target)));
		const bool bHidden = VisionHidden.Contains(Target);
		const float* PreviousHold = VisionHoldRemaining.Find(Target);
		bool bVisible = bInCone;
		float FadeStep = Step;
		if (bInCone)
		{
			// Each re-entry cancels the previous countdown, even during a fade.
			Holds.Add(Target, VisionHideDelaySeconds);
		}
		else if (PreviousHold)
		{
			const float Remaining = *PreviousHold - DeltaTime;
			if (Remaining > 0.f)
			{
				Holds.Add(Target, Remaining);
				bVisible = true;
			}
			else if (Step < 1.f || (VisionFadeSeconds > 0.f && GetWorld()->GetNumPlayerControllers() == 1))
			{
				// Only the part of this frame after expiry counts towards fading.
				FadeStep = FMath::Max(-Remaining / VisionFadeSeconds, 0.f);
				if (FadeStep == 0.f)
				{
					Holds.Add(Target, 0.f);
					bVisible = true;
					FadeStep = Step;
				}
			}
		}

		// Newly encountered objects outside the cone must never flash into view.
		const float* Current = VisionFades.Find(Target);
		const float Start = Current ? *Current : (bHidden ? 1.f : 0.f);
		if (Current || (bVisible && bHidden) || (!bVisible && PreviousHold))
		{
			const float Fade = FMath::Clamp(Start + (bVisible ? -FadeStep : FadeStep), 0.f, 1.f);
			if (Fade > 0.f && Fade < 1.f)
			{
				SetVisionFade(*Target, Fade);
				Fades.Add(Target, Fade);
				continue;
			}
		}
		if (bVisible)
			continue;

		if (!bHidden)
		{
			if (Player->HiddenActors.Contains(Target))
				continue;
			Player->HiddenActors.Add(Target);
		}
		Next.Add(Target);
	}
	for (auto Target : VisionHidden)
	{
		if (Target.IsValid() && !Next.Contains(Target))
			Player->HiddenActors.Remove(Target.Get());
	}
	for (const auto& Entry : VisionFades)
		if (Entry.Key.IsValid() && !Fades.Contains(Entry.Key))
			SetVisionFade(*Entry.Key.Get(), 0.f);
	VisionFades = MoveTemp(Fades);
	VisionHoldRemaining = MoveTemp(Holds);
	VisionHidden = MoveTemp(Next);
}

void UPlayerCameraRigComponent::UpdateView(float DeltaTime, bool bIsAimingAtCursor)
{
	UpdateVision(LocalPlayerController(), DeltaTime);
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
	UpdateVision(nullptr);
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
