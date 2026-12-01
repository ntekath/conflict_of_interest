#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "GeoCatalog.h"
#include "Simulation/SimCore.h"
#include "Simulation/SimArchive.h"
#include "Simulation/SaveGame.h"
#include "Serialization/JsonSerializer.h"
using namespace CoISim;
namespace
{
bool StableFixture(FSimulation &S, FCoIGeoMapData &G, FString &E, int32 Stage = 4, bool Spoilage = false,
                   bool Accounting = false)
{
    auto *C = LoadObject<UCoIGeoCatalog>(nullptr, TEXT("/Game/Geography/Data/GeoCatalog.GeoCatalog"));
    FString J;
    if (!C || !G.Load(C->DefinitionJson, E) ||
        !FFileHelper::LoadFileToString(
            J, *(FPaths::ProjectContentDir() /
                 (Accounting ? TEXT("Simulation/scenario.coisim") : TEXT("Simulation/ap092_legacy_fixture.coisim")))))
        return false;
    TSharedPtr<FJsonObject> Root;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(J), Root);
    Root->GetObjectField(TEXT("Economy"))->SetBoolField(TEXT("HouseholdModel"), Accounting);
    Root->GetObjectField(TEXT("Economy"))->SetBoolField(TEXT("LegacyHouseholdPurchases"), false);
    Root->GetObjectField(TEXT("Economy"))->SetNumberField(TEXT("Stage"), Stage);
    Root->GetObjectField(TEXT("Economy"))->SetNumberField(TEXT("OrderLifetimeHours"), 24);
    if (Accounting)
        Root->GetObjectField(TEXT("Economy"))->SetBoolField(TEXT("AccountingEnabled"), true);
    if (Spoilage)
    {
        for (const auto &X : Root->GetObjectField(TEXT("Definitions"))->GetArrayField(TEXT("Goods")))
            if (X->AsObject()->GetStringField(TEXT("Id")) == TEXT("good.food"))
                X->AsObject()->SetNumberField(TEXT("SpoilPartsPerMillionPerDay"), 1000000);
        for (const auto &X : Root->GetObjectField(TEXT("Definitions"))->GetArrayField(TEXT("Companies")))
            if (!X->AsObject()->GetBoolField(TEXT("AccountingOnly")))
                X->AsObject()->SetStringField(TEXT("DecisionProfile"), TEXT("carrier"));
    }
    FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&J));
    return S.Load(J, G, E);
}
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMarketPlanningMeasurement, "CoI.AP095c.PlanningMeasurement",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMarketPlanningMeasurement::RunTest(const FString &)
{
    FSimulation S;
    FCoIGeoMapData G;
    FString E;
    if (!TestTrue(*E, StableFixture(S, G, E)))
        return false;
    S.StepOnce();
    const auto *Ask = S.GetState().Orders.FindByPredicate([](const FMarketOrder &O) {
        return O.Side == TEXT("sell") && O.Status == TEXT("open") && !O.RuleId.IsEmpty();
    });
    if (!TestNotNull(TEXT("Actual producer offer"), Ask))
        return false;
    const auto Id = Ask->Id;
    const auto FirstSequence = S.GetState().OrderSequence;
    for (int32 H = 0; H < 18; ++H)
        S.StepOnce();
    const auto *Original = Find(S.GetState().Orders, Id);
    AddInfo(FString::Printf(TEXT("MARKET_MEASUREMENT hours=19 first_id=%s original_status=%s sequences_h1=%lld "
                                 "sequences_h19=%lld orders=%d step_us=%.0f snapshot_us=%.0f"),
                            *Id, Original ? *Original->Status : TEXT("pruned"), FirstSequence,
                            S.GetState().OrderSequence, S.GetState().Orders.Num(), S.GetDiagnostics().StepMicros,
                            S.GetDiagnostics().SnapshotMicros));
    TestNotNull(TEXT("Original offer retained"), Original);
    if (Original)
    {
        TestEqual(TEXT("Same offer through three planning passes"), Original->Status, FString(TEXT("open")));
        TestEqual(TEXT("Same fixed lifetime"), Original->ExpiresStep, 24LL);
    }
    TSet<FString> OpenKeys;
    for (const auto &Row : S.GetState().Orders)
        if (Row.Status == TEXT("open"))
        {
            const auto Key = Row.ActorId + TEXT("|") + Row.StorageId + TEXT("|") + Row.GoodId + TEXT("|") + Row.Side;
            TestFalse(TEXT("No duplicate full demand/offer for a planning key"), OpenKeys.Contains(Key));
            OpenKeys.Add(Key);
        }
    FString Save;
    TestTrue(TEXT("Save actual offer and due times"), S.SaveGameJson(Save, E));
    FSimulation R;
    int32 Speed = 1;
    if (!TestTrue(*E, R.LoadGameJson(Save, G, S.GetScenario(), E, Speed)))
        return false;
    for (int32 H = 0; H < 12; ++H)
    {
        S.StepOnce();
        R.StepOnce();
    }
    TestEqual(TEXT("Same continuation including renewal"), S.EconomicFingerprint(), R.EconomicFingerprint());
    Original = Find(S.GetState().Orders, Id);
    TestTrue(TEXT("Expired offer linked to renewal"), Original && !Original->ReplacedByOrderId.IsEmpty());
    if (Original && !Original->ReplacedByOrderId.IsEmpty())
    {
        const auto *New = Find(S.GetState().Orders, Original->ReplacedByOrderId);
        TestTrue(TEXT("Renewal has new price-time priority and back link"),
                 New && New->Sequence > Original->Sequence && New->ReplacesOrderId == Id);
    }
    if (!S.AuditRuntime(E))
    {
        AddError(E);
        return false;
    }
    return true;
}

namespace
{
FCommand StableCommand(FSimulation &S, ECommandKind K)
{
    FCommand C;
    C.Kind = K;
    C.Sequence = S.NextSequence();
    C.Generation = S.GetGeneration();
    C.TargetStep = S.GetState().Step + 1;
    return C;
}
FCommand StableOrder(FSimulation &S, const FString &Id, bool Buy, int64 Kg = 100)
{
    auto C = StableCommand(S, ECommandKind::PlaceOrder);
    auto &O = C.Order;
    const auto *Stock = S.GetState().Inventories.FindByPredicate(
        [](const FInventory &I) { return I.OwnerId == TEXT("company.player") && I.GoodId == TEXT("good.food"); });
    const auto *W = Find(S.GetState().Warehouses, Stock->StorageId);
    O.Id = Id;
    O.ActorId = Buy ? TEXT("company.wood") : TEXT("company.player");
    O.Side = Buy ? TEXT("buy") : TEXT("sell");
    O.OriginalKg = Kg;
    O.LimitCentsPerKg = 1;
    O.StorageId = W->Id;
    O.CityId = W->CityId;
    O.GoodId = Stock->GoodId;
    O.MarketId =
        Find(S.GetScenario().Definitions.Regions, Find(S.GetScenario().Definitions.Places, W->CityId)->RegionId)
            ->MarketId;
    return C;
}
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStablePartialExpiry, "CoI.AP095c.PartialCancelExactExpiryPauseAndSpeed",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FStablePartialExpiry::RunTest(const FString &)
{
    FSimulation S;
    FCoIGeoMapData G;
    FString E;
    if (!StableFixture(S, G, E, 2))
        return false;
    auto Ask = StableOrder(S, TEXT("stable.ask"), false);
    TestTrue(TEXT("Publish real owned stock"), S.Enqueue(Ask, E));
    S.StepOnce();
    auto Buy = StableOrder(S, TEXT("stable.buy"), true, 20);
    S.Enqueue(Buy, E);
    S.StepOnce();
    auto *O = Find(S.GetState().Orders, Ask.Order.Id);
    TestEqual(TEXT("Partial remaining kg"), O->RemainingKg, 80LL);
    TestEqual(TEXT("Partial same priority"), O->Sequence, 1LL);
    TestEqual(TEXT("Only rest stays reserved"), O->ReservedKg, 80LL);
    const auto Hash = S.EconomicFingerprint();
    S.Advance(10000000, 16, true);
    TestEqual(TEXT("Pause stops validity countdown"), S.EconomicFingerprint(), Hash);
    FString Save;
    TestTrue(TEXT("Save partial offer"), S.SaveGameJson(Save, E));
    FSimulation Fast;
    int32 Speed = 1;
    if (!Fast.LoadGameJson(Save, G, S.GetScenario(), E, Speed))
        return false;
    for (int32 H = 2; H < 24; ++H)
    {
        S.StepOnce();
        Fast.Advance(S.GetScenario().Settings.RealMicrosPerStep / 16, 16, false);
    }
    TestEqual(TEXT("16x uses same game-time expiries"), S.EconomicFingerprint(), Fast.EconomicFingerprint());
    O = Find(S.GetState().Orders, Ask.Order.Id);
    TestEqual(TEXT("Expired at exact published hour24"), O->Status, FString(TEXT("expired")));
    TestEqual(TEXT("No sale hold after expiry"), O->ReservedKg, 0LL);
    auto Late = StableOrder(S, TEXT("stable.late"), true, 10);
    S.Enqueue(Late, E);
    S.StepOnce();
    TestEqual(TEXT("Expired offer never matched"), Find(S.GetState().Orders, Ask.Order.Id)->RemainingKg, 80LL);
    auto Cancel = StableCommand(S, ECommandKind::CancelOrder);
    Cancel.Order.Id = Late.Order.Id;
    Cancel.Order.ActorId = Late.Order.ActorId;
    S.Enqueue(Cancel, E);
    S.StepOnce();
    const auto *L = Find(S.GetState().Orders, Late.Order.Id);
    TestEqual(TEXT("Explicit cancellation frees all remaining money once"), L->ReservedCents, 0LL);
    TestEqual(TEXT("Order closed"), L->Status, FString(TEXT("cancelled")));
    TestTrue(TEXT("Partial/expiry/cancel balanced"), S.AuditRuntime(E));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStableSpoilage, "CoI.AP095c.SpoilageShrinksSalesWithoutPhantomTrade",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FStableSpoilage::RunTest(const FString &)
{
    FSimulation S;
    FCoIGeoMapData G;
    FString E;
    if (!StableFixture(S, G, E, 4, true))
        return false;
    const auto *I = S.GetState().Inventories.FindByPredicate(
        [](const FInventory &X) { return X.OwnerId == TEXT("company.player") && X.GoodId == TEXT("good.food"); });
    const auto Qty = I->QuantityKg;
    auto Sell = StableOrder(S, TEXT("stable.spoil"), false, Qty);
    Sell.Origin = ECommandOrigin::Player;
    Sell.CompanyId = Sell.Order.ActorId;
    Sell.TrackTrade = true;
    TestTrue(TEXT("Sell actual entire food stock"), S.Enqueue(Sell, E));
    S.StepOnce();
    const auto *O = Find(S.GetState().Orders, Sell.Order.Id);
    if (!TestNotNull(TEXT("Offer retained after spoilage"), O))
        return false;
    TestEqual(TEXT("Same original requested amount"), O->OriginalKg, Qty);
    TestTrue(TEXT("Only spoiled portion withdrawn"), O->WithdrawnKg > 0 && O->RemainingKg > 0);
    TestEqual(TEXT("No phantom sales"), O->RemainingKg + O->WithdrawnKg, Qty);
    TestEqual(TEXT("Still-reserved actual sale quantity"), O->ReservedKg, O->RemainingKg);
    const auto *B = Find(S.GetState().Businesses, FString(TEXT("business.stable.spoil")));
    TestEqual(TEXT("Spoilage is not filled business volume"), B->FilledKg, 0LL);
    TestEqual(TEXT("Spoilage is not revenue"), B->SettledCents, 0LL);
    FString Save;
    TestTrue(TEXT("Save reduced offer"), S.SaveGameJson(Save, E));
    FSimulation R;
    int32 Speed = 1;
    TestTrue(TEXT("Load reduced offer"), R.LoadGameJson(Save, G, S.GetScenario(), E, Speed));
    S.StepOnce();
    R.StepOnce();
    TestEqual(TEXT("No double withdrawal on load"), S.EconomicFingerprint(), R.EconomicFingerprint());
    TestTrue(TEXT("Actual spoilage balanced"), S.AuditRuntime(E));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStableMarkup, "CoI.AP095c.MarkupAffectsRenewedOffersAndKeepsPriority",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FStableMarkup::RunTest(const FString &)
{
    FSimulation S;
    FCoIGeoMapData G;
    FString E;
    if (!StableFixture(S, G, E, 4, false, true))
    {
        AddError(E);
        return false;
    }
    S.StepOnce();
    const auto *O = S.GetState().Orders.FindByPredicate([](const FMarketOrder &X) {
        return X.Status == TEXT("open") && X.Side == TEXT("sell") && !X.RuleId.IsEmpty();
    });
    if (!O)
        return false;
    const auto Old = *O;
    auto Rule = *Find(S.GetState().OperatingRules, Old.RuleId);
    Rule.Explicit = true;
    Rule.Enabled = true;
    for (auto &X : Rule.Goods)
        X.AccountingMarkupPermille += 100;
    auto C = StableCommand(S, ECommandKind::OperatingRule);
    C.Rule = Rule;
    S.Enqueue(C, E);
    S.StepOnce();
    const auto *Kept = Find(S.GetState().Orders, Old.Id);
    TestEqual(TEXT("Markup edit preserves existing contract price"), Kept->LimitCentsPerKg, Old.LimitCentsPerKg);
    TestEqual(TEXT("Markup edit preserves existing order"), Kept->Status, FString(TEXT("open")));
    TestEqual(TEXT("Markup edit preserves priority"), Kept->Sequence, Old.Sequence);
    for (int H = 2; H < 25; ++H)
        S.StepOnce();
    const auto *Replaced = Find(S.GetState().Orders, Old.Id);
    if (!TestTrue(TEXT("Renewal after markup is linked"), Replaced && !Replaced->ReplacedByOrderId.IsEmpty()))
        return false;
    const auto *New = Find(S.GetState().Orders, Replaced->ReplacedByOrderId);
    TestTrue(TEXT("Renewed offer uses approved new markup with new priority"),
             New && New->AccountingMarkupPermille == Old.AccountingMarkupPermille + 100 &&
                 New->Sequence > Old.Sequence);
    if (!S.AuditRuntime(E))
    {
        AddError(E);
        return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStableBudgetBoundary,"CoI.AP095c.CarriedBuyChargedAtNewBudgetBoundary",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FStableBudgetBoundary::RunTest(const FString&){
 FSimulation S;FCoIGeoMapData G;FString E;if(!StableFixture(S,G,E))return false;
 auto InitialAsk=StableOrder(S,TEXT("budget.initial.ask"),false,10);S.Enqueue(InitialAsk,E);auto InitialBuy=StableOrder(S,TEXT("budget.initial.buy"),true,10);S.Enqueue(InitialBuy,E);S.StepOnce();
 while(S.GetState().EconomyHour<12)S.StepOnce();
 auto Rule=*Find(S.GetState().OperatingRules,InitialAsk.Order.StorageId);Rule.Explicit=true;Rule.Enabled=true;Rule.BuyBudgetCents=10000;
 for(auto& Good:Rule.Goods){Good.MinimumKg=0;Good.TargetKg=Good.GoodId==InitialAsk.Order.GoodId?1000:0;Good.BuyLimitCents=Good.GoodId==InitialAsk.Order.GoodId?100:0;Good.SellLimitCents=0;}
 auto Set=StableCommand(S,ECommandKind::OperatingRule);Set.Rule=Rule;S.Enqueue(Set,E);S.StepOnce();
 const auto* Bid=S.GetState().Orders.FindByPredicate([&](const FMarketOrder& O){return O.RuleId==Rule.Id&&O.Side==TEXT("buy")&&O.Status==TEXT("open");});
 if(!TestNotNull(TEXT("Actual buy expires beyond original budget window"),Bid))return false;TestTrue(TEXT("Offer continues beyond midnight"),Bid->ExpiresStep>24);
 while(S.GetState().EconomyHour<24)S.StepOnce();
 auto Sale=StableOrder(S,TEXT("budget.late.sale"),false,10);Sale.Order.ActorId=InitialBuy.Order.ActorId;S.Enqueue(Sale,E);S.StepOnce();
 const auto* Status=Find(S.GetState().OperatingStatus,Rule.Id);TestEqual(TEXT("Matching advances spending window before planning"),Status->BudgetWindow,1LL);TestEqual(TEXT("Actual expense counted in new window exactly once"),Status->SpentCents,1000LL);
 if(!S.AuditRuntime(E)){AddError(E);return false;}return true;
}
#endif
