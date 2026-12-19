#include "World/C_WorldGameState.h"

double AC_WorldGameState::GetTotalDays() const
{
	const double Seconds = FMath::Max(0.0, static_cast<double>(GetServerWorldTimeSeconds()));
	return StartHour / 24.0 + Seconds * TimeScale / (60.0 * FMath::Max(0.01, DayDurationMinutes));
}

double AC_WorldGameState::GetHourOfDay() const
{
	return FMath::Fmod(GetTotalDays(), 1.0) * 24.0;
}

int32 AC_WorldGameState::GetDayNumber() const
{
	return 1 + FMath::FloorToInt(GetTotalDays());
}

float AC_WorldGameState::GetNightFactor() const
{
	const float Hour = static_cast<float>(GetHourOfDay());
	return 1.f - FMath::SmoothStep(5.f, 7.f, Hour) + FMath::SmoothStep(18.f, 20.f, Hour);
}
