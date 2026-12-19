#include "World/DayNightCycle.h"
#include "World/C_WorldGameState.h"
#include "Components/LightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"

ADayNightCycle::ADayNightCycle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;
}

void ADayNightCycle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const auto* Clock = GetWorld()->GetGameState<AC_WorldGameState>();
	if (!Clock || !IsValid(Sun) || !IsValid(Moon) || Sun == Moon)
		return;

	// Cross the horizon at the midpoint of each twilight interval.
	const double Hour = Clock->GetHourOfDay();
	const double SolarHour = Hour < 6.0 ? Hour + 24.0 : Hour;
	const double Arc = SolarHour < 19.0
		? 180.0 * (SolarHour - 6.0) / 13.0
		: 180.0 + 180.0 * (SolarHour - 19.0) / 11.0;
	const float Night = Clock->GetNightFactor();
	const float Elevation = static_cast<float>(FMath::Sin(FMath::DegreesToRadians(Arc)));
	const float Daylight = FMath::SmoothStep(0.f, 0.5f, Elevation);

	// Directional lights point along incoming rays, away from the visible disk.
	const double Yaw = SunriseAzimuth + 180.0;
	Sun->SetActorRotation(FRotator(-Arc, Yaw, 0.0));
	Moon->SetActorRotation(FRotator(180.0 - Arc, Yaw, 0.0));
	ULightComponent* SunLight = Sun->GetLightComponent();
	ULightComponent* MoonLight = Moon->GetLightComponent();
	SunLight->SetLightColor(FMath::Lerp(TwilightColor, DayColor, Daylight));
	SunLight->SetIntensity(SunLux * (1.f - Night));
	MoonLight->SetLightColor(MoonColor);
	MoonLight->SetIntensity(MoonLux * Night);
}
