#pragma once
#include "PlayerView.h"
namespace CoISim
{
// Presentation policy in game hours; no additional queue or persisted economic state.
inline constexpr int64 ActivityCompletionHours = 6;
struct FActivityView
{
    FString Id, Kind, ObjectKind, ObjectId, CityId, Title, Status, Detail, ActionHint, DueLabel;
    int64 DueHour = -1, StartHour = -1, EndHour = -1;
    double Progress = -1.;
    bool Attention = false, Completed = false;
};
TArray<FActivityView> PlayerActivities(const FPlayerView &, bool IncludeHistory = false);
bool ActivityBefore(const FActivityView &, const FActivityView &);
FString ActivityCategory(const FString &);
} // namespace CoISim
