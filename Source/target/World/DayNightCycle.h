#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DayNightCycle.generated.h"

class ADirectionalLight;

UCLASS()
class TARGET_API ADayNightCycle : public AActor
{
	GENERATED_BODY()

public:
	ADayNightCycle();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditInstanceOnly, Category="Sky")
	TObjectPtr<ADirectionalLight> Sun;

	UPROPERTY(EditInstanceOnly, Category="Sky")
	TObjectPtr<ADirectionalLight> Moon;

	UPROPERTY(EditAnywhere, Category="Sky", meta=(Units="deg"))
	float SunriseAzimuth = 0.f;

	UPROPERTY(EditAnywhere, Category="Sky", meta=(ClampMin="0"))
	float SunLux = 10.f;

	UPROPERTY(EditAnywhere, Category="Sky", meta=(ClampMin="0"))
	float MoonLux = 0.25f;

	UPROPERTY(EditAnywhere, Category="Sky")
	FLinearColor DayColor = FLinearColor(1.f, 0.96f, 0.88f);

	UPROPERTY(EditAnywhere, Category="Sky")
	FLinearColor TwilightColor = FLinearColor(1.f, 0.38f, 0.12f);

	UPROPERTY(EditAnywhere, Category="Sky")
	FLinearColor MoonColor = FLinearColor(0.42f, 0.62f, 1.f);
};
