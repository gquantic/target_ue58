#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "C_WorldGameState.generated.h"

// World time starts at map load. All views use the same server clock.
UCLASS()
class TARGET_API AC_WorldGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="World Clock", meta=(ClampMin="0", ClampMax="23.999"))
	double StartHour = 8.0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="World Clock", meta=(ClampMin="0.01"))
	double DayDurationMinutes = 60.0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="World Clock", meta=(ClampMin="0"))
	double TimeScale = 1.0;

	UFUNCTION(BlueprintPure, Category="World Clock")
	double GetHourOfDay() const;

	UFUNCTION(BlueprintPure, Category="World Clock")
	int32 GetDayNumber() const;

	UFUNCTION(BlueprintPure, Category="World Clock")
	float GetNightFactor() const;

private:
	double GetTotalDays() const;
};
