#pragma once
#include "SimModel.h"
#include "DeveloperBuild.h"
#include "PlayerView.h"
#include "MapMetrics.h"
#include "GeoMapData.h"
namespace CoISim
{
enum class ECommandKind : uint8 { Reserve,Release,PlaceOrder,CancelOrder,BookTransport,CancelTransport,Invest,OperatingRule,Delivery,Loan };
enum class ECommandOrigin : uint8 { System,Player,Autonomous };
struct FCommand
{
 FPurchaseIntent Purchase;bool TrackTrade=false;FString TradeCaseId,TradePurpose=TEXT("restock");
 int64 TargetStep=0,Sequence=0; uint64 Generation=0;
 ECommandOrigin Origin=ECommandOrigin::System;FString CompanyId;
 ECommandKind Kind=ECommandKind::Reserve; FReservation Resources; FMarketOrder Order; FTransport Transport;FInvestmentRequest Investment;FOperatingRule Rule;FDeliveryRequest Delivery;FLoanRequest Loan;
};
struct FCommandResult { int64 Sequence=0,Step=0; bool Accepted=false; FString Reason,ActorId,ObjectId; };
struct FRegionProposal { int32 Index=0; int64 Step=0; uint32 Random=0; };
struct FDiagnostics
{
 int64 MarketCreated=0,MarketCancelled=0,PlanningPasses=0,SnapshotCount=0;
 double CommandsMicros=0,CalculateMicros=0,CommitMicros=0,AggregateMicros=0,StepMicros=0,FrameMicros=0,SnapshotMicros=0;
 int64 BacklogSteps=0,PendingCommands=0,StepsThisFrame=0,ThrottledFrames=0;
 double ActualHoursPerSecond=0; bool BudgetLimited=false;
};
struct FSnapshot
{
 uint64 Generation=0,Version=0; int64 Step=0,Population=0,Employed=0,PlayerMoneyCents=0,PlayerReservedCents=0,PlayerStorageCapacity=0,PlayerStorageUsed=0,PlayerTrucks=0;
 FDayMetrics MapDay;FPlayerView Player;FString Date,PlayerName,EconomySummary;
 TMap<FString,FString> EconomyDetails; TArray<FRegion> Regions; TArray<FCountry> Countries;
};
// One immutable presentation version shared by map, tables and selection between UI notifications.
class FPresentationSnapshot {
 FSnapshot Published;
public:
 void Refresh(const FSnapshot& Source){if(Published.Generation!=Source.Generation||Published.Version!=Source.Version)Published=Source;}
 const FSnapshot& Get() const{return Published;}
};
bool LoadScenario(const FString& Json,const FCoIGeoMapData& Geo,FScenario& Out,FString& Error);
bool ValidateScenario(const FScenario& Scenario,const FCoIGeoMapData& Geo,FString& Error);
uint32 EntityRandom(int64 Seed,int64 Step,const FString& Id);
class CONFLICTOFINTEREST_API FSimulation
{
public:
 bool Load(const FString& Json,const FCoIGeoMapData& Geo,FString& Error);
 bool Enqueue(FCommand Command,FString& Error);
 void Advance(int64 RealMicros,int32 Speed,bool Paused);
 bool StepOnce();
 void Shutdown();
 const FScenario& GetScenario() const { return Scenario; }
 const FState& GetState() const { return State; }
 const FSnapshot& GetSnapshot() const { return Snapshot; }
 const FDiagnostics& GetDiagnostics() const { return Diagnostics; }
 const TArray<FCommandResult>& GetResults() const { return Results; }
 FString Fingerprint() const;
 uint64 GetGeneration() const { return Generation; }
 int64 NextSequence() const { return LastIssuedSequence+1; }
 bool AuditRuntime(FString& Error) const;
 bool PreviewPurchase(const FMarketOrder&,const FPurchaseIntent&,struct FPurchaseQuote&,FString&) const;
 bool PreviewLoan(const FLoanRequest&,struct FLoanQuote&,FString&) const;
 bool PreviewDelivery(const FDeliveryRequest&,FString&) const;
 bool PreviewOperatingRule(const FOperatingRule&,FString&) const;
 bool PreviewInvestment(const FInvestmentRequest&,struct FInvestmentQuote&,FString&) const;
 const FSession& GetSession() const {return Session;}
 bool IsAutonomous(const FString& Id) const;
 FString EconomicFingerprint() const;
 bool IsLoaded() const { return Loaded; }
 bool SaveGameJson(FString& Json,FString& Error,int32 Speed=1) const;
 bool LoadGameJson(const FString& Json,const FCoIGeoMapData& Geo,const FScenario& Expected,FString& Error,int32& Speed);
 bool ValidateSaveState(FString& Error) const;
private:
#if COI_WITH_DEV_CONSOLE
 friend class FDeveloperConsole;
#endif
 bool InStep=false;
 FSession Session;FScenario Scenario; FState State; FSnapshot Snapshot; FDiagnostics Diagnostics;
 TArray<FCommand> Pending; TArray<FCommandResult> Results;
 uint64 Generation=0,Version=0; int64 LastIssuedSequence=0,CreditMicros=0;
 double RateSeconds=0; int64 RateSteps=0; bool Loaded=false;
 bool Authorized(const FCommand&,FString&) const;
 bool Apply(const FCommand&,FString& Reason);
 bool BusinessOrder(const FCommand&,FString&);bool BusinessTransport(const FCommand&,FString&);
 void ProgressPurchases();void ReconcileBusinesses();bool ValidateBusinesses(FString&) const;
 bool BusinessOrderReferenced(const FString&) const;bool BusinessTransportReferenced(const FString&) const;
 bool RunStep();
 void Aggregate(); void Publish();
 bool Invest(const FInvestmentRequest&,FString&);void ConstructionHour(int64 Hour);
 void InitializeOperatingRules();void OperatingService(int64 Hour);bool ChangeOperatingRule(const FOperatingRule&,FString&);
 bool OperatingEnabled(const FOperatingRule&) const;int64 OfferedWage(const FFacility&) const;int64 PlannedJobs(const FFacility&) const;FString OperatingCause(const FOperatingRule&) const;bool ValidateOperatingRules(FString&) const;
 FString DeliveryStore(const FString&) const;void DeliveryService(int64 Hour);bool ChangeDelivery(const FDeliveryRequest&,FString&);bool ValidateDeliveries(FString&) const;
 bool DeliveryTransportReferenced(const FString&) const;int64 DeliveryPromises(const FString&,const FString&,const FString&) const;void RunDeliveryDue(const FString&,int64);void ProgressDelivery(const FString&,int64);
 FSiteLedger& SiteLedger(const FString&,const FString&);void SitePayment(const FString&,const FString&,int64,bool);void InternalDelivery(const FDeliveryContract&,int64);
 void RetailPlan(int64 Hour);void RetailConsume();bool ValidateRetail(FString&) const;
 void InitializePublic();void PublicRevenue(int64 Hour);void PublicTransfers(int64 Hour);void PublicPayment(const FString&,const FString&,int64,const FString&);
 void HouseholdPayroll(int64 Hour);bool ValidateHouseholds(FString&) const;
 void AccountingCharge(const FString&,const FString&,int64,int64);int64 AccountingChargeHour(const FString&,const FString&,int64) const;void AccountingPrepaidService(FTransport&);void InitializeAccounting();void AccountingHour(int64);void RefreshAccountingPrices(int64,bool Force=false);void CloseAccounting(int64);bool ValidateAccounting(FString&) const;
 FAccountingPeriod& AccountingPeriod(const FString&);void AccountingPayment(const FString&,const FString&,int64,const FString&);void AccountingSale(const FString&,int64,int64);FAccountingCost AccountingProduction(const FFacility&,int64,int64);
 void AccountingAssetBuy(const FString&,const FString&,const FString&,int64);void AccountingConstruction(const FConstructionProject&);
 void InitializeBank();void BankHour(int64 Hour);bool ChangeLoan(const FLoanRequest&,FString&);bool BankPayment(const FString&,const FString&,int64,const FString&);void BankHistoryPayment(const FString&,const FString&,int64,const FString&);void SettleLoan(FLoan&);void BankNpc(int64);
 bool ValidateBank(FString&) const;
 void EconomyHour(int64 Hour);
 void Payroll(int64 Hour);
 void Produce(int64 Hour);
 bool Pay(const FString& From,const FString& To,int64 Cents,const FString& Reason,const FString& FromSite=TEXT(""),const FString& ToSite=TEXT(""));
 FString ActorAccount(const FString& ActorId) const;
 int32 StockIndex(const FString& Actor,const FString& Store,const FString& Good) const;
 int32 EnsureStock(const FString& Actor,const FString& Store,const FString& Good);
 int64 TakeStock(int32 Index,int64 Kg,FAccountingCost* Removed=nullptr);int64 TakeSpoilCredit(int32 Index,int64 Kg);
 FPlayerDay& PlayerDay();void PlayerEvent(const FString& Kind,const FString& Object,const FString& Text);void PlayerWarnings();void PublishPlayer(FSnapshot&) const;
 void BeginDayMetrics(int64 Day);void FinishDayMetrics(int64 Step);FDayMetric& DayMetric(const FString& Region,const FString& Good);
 void InitializeAudit();void PublishEconomy(FSnapshot& Out) const;
 bool PlaceOrder(FMarketOrder Order,FString& Error);
 bool CancelOrder(const FString& Id,const FString& Actor,const FString& Status);
 void MatchOrders(); void ExpireOrders();
 void Demand(int64 Hour);void Consume();
 bool BookTransport(FTransport Job,FString& Error,bool DeliveryInternal=false);bool CancelTransport(const FString& Id,const FString& Actor);
 int64 RouteKm(const FString& From,const FString& To) const;
 void TransportHour(int64 Hour);void Costs(int64 Hour);void Spoil();void Companies(int64 Hour);void Trader(int64 Hour);
 void Offer(const FString& Actor,const FString& Store,const FString& Good,const FString& Side,int64 Kg,int64 Price);
 bool OperatingOrder(const FString& Actor,const FString& Store,const FString& Good,const FString& Side,int64 Kg,int64 Price,const FString& RuleId,FString& Error);
 int64 UsedStorage(const FString& Id) const;
};
}
