#pragma once
#include "SimModel.h"
namespace CoISim
{
struct FResourceAvailability
{
    FString Id;
    int64 Total = 0, Used = 0, Reserved = 0, Available = 0, RemainingKg = 0;
};
FResourceAvailability ResourceAvailability(const FDefinitions &, const FState &, const FString &);
struct FInvestmentQuote
{
    int64 CostCents = 0, FinishHour = 0, Hour = 0;
    uint64 Generation = 0, Version = 0;
    FString Summary;
};
bool ValidateInvestments(const FScenario &, const FState &, bool Initial, FString &);
} // namespace CoISim
