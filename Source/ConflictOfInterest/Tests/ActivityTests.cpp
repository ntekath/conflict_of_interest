#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "GeoCatalog.h"
#include "Simulation/Activities.h"
#include "Simulation/SimArchive.h"
#include "Simulation/SaveGame.h"
#include "Simulation/SimulationSubsystem.h"
#include "UI/PlayerHUD.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Serialization/JsonSerializer.h"
using namespace CoISim;
namespace
{
FPlayerView ActivityExample()
{
    FPlayerView P;
    P.ActorId = TEXT("player");
    P.Hour = 10;
    FConstructionProject X;
    X.Id = TEXT("build");
    X.OwnerId = P.ActorId;
    X.CityId = TEXT("city");
    X.Status = TEXT("building");
    X.FinishHour = 20;
    P.Projects.Add(X);
    X.Id = TEXT("foreign.build");
    X.OwnerId = TEXT("foreign");
    P.Projects.Add(X);
    FStoreView W;
    W.Id = TEXT("source");
    W.CityId = TEXT("city");
    P.Stores.Add(W);
    FTradeBusiness B;
    B.Id = TEXT("buy");
    B.OwnerId = P.ActorId;
    B.StorageId = W.Id;
    B.OrderId = TEXT("order");
    B.Side = TEXT("buy");
    B.OrderStatus = TEXT("filled");
    B.RequestedKg = B.FilledKg = 100;
    B.CreatedHour = 1;
    B.LastReason = TEXT("Fahrzeug belegt; neue Vorschau prüfen");
    P.Businesses.Add(B);
    FMarketOrder O;
    O.Id = B.OrderId;
    O.ActorId = P.ActorId;
    O.Status = TEXT("filled");
    P.Orders.Add(O);
    FInventory I;
    I.Id = TEXT("stock");
    I.OwnerId = P.ActorId;
    I.StorageId = W.Id;
    I.QuantityKg = 100;
    P.Stocks.Add(I);
    FTransport J;
    J.Id = TEXT("haul");
    J.OwnerId = P.ActorId;
    J.Status = TEXT("moving");
    J.DepartureStep = 5;
    J.ArrivalStep = 15;
    J.Kg = 40;
    P.Shipments.Add(J);
    FBusinessLeg L;
    L.Id = J.Id;
    L.Kg = 40;
    L.Status = J.Status;
    P.Businesses[0].Legs.Add(L);
    J.Id = TEXT("foreign.haul");
    J.OwnerId = TEXT("foreign");
    P.Shipments.Add(J);
    return P;
}
FString ActivityDigest(const FPlayerView &P)
{
    FString S;
    for (const auto &R : PlayerActivities(P))
        S += R.Id + R.Status + R.Detail + R.ActionHint + FString::Printf(TEXT("|%lld|%.4f"), R.DueHour, R.Progress);
    return S;
}
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActivityProjection, "CoI.UI11.ProjectionDedupPrivacyAndCompletion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FActivityProjection::RunTest(const FString &)
{
    auto P = ActivityExample();
    auto Rows = PlayerActivities(P);
    TestEqual(TEXT("One build and one linked business, no foreign or duplicate order/job"), Rows.Num(), 2);
    TestEqual(TEXT("Action required first"), Rows[0].Id, FString(TEXT("business|buy")));
    TestTrue(TEXT("Uncollected partial purchase remains actionable"),
             Rows[0].Attention && Rows[0].Status.Contains(TEXT("Abholung erforderlich")) &&
                 Rows[0].ActionHint.Contains(TEXT("Fahrzeug belegt")));
    TestEqual(TEXT("Real build progress"), Find(Rows, FString(TEXT("project|build")))->Progress, .5);
    P.Hour = 1000;
    Rows = PlayerActivities(P);
    TestNotNull(TEXT("Uncollected purchase has no age timeout"), Find(Rows, FString(TEXT("business|buy"))));
    P = ActivityExample();
    P.Hour = 15;
    P.Projects[0].Status = TEXT("complete");
    P.Projects[0].FinishHour = 15;
    P.Businesses[0].Legs[0].Kg = P.Businesses[0].Legs[0].DeliveredKg = 100;
    P.Businesses[0].Legs[0].Status = TEXT("arrived");
    P.Shipments[0].Status = TEXT("arrived");
    P.Shipments[0].ActualArrivalHour = 15;
    Rows = PlayerActivities(P);
    TestEqual(TEXT("Recently finished retained"), Rows.Num(), 2);
    P.Hour = 20;
    TestEqual(TEXT("Still visible before six-hour boundary"), PlayerActivities(P).Num(), 2);
    P.Hour = 21;
    TestEqual(TEXT("Exactly six hours: only existing history"), PlayerActivities(P).Num(), 0);
    TestEqual(TEXT("Read-only detail may retrieve retained originals"), PlayerActivities(P, true).Num(), 2);
    P = ActivityExample();
    FDeliveryContract C;
    C.Id = TEXT("contract");
    C.OwnerId = P.ActorId;
    C.Status = TEXT("active");
    C.LastMissedKg = 10;
    C.Cause = TEXT("Ziellager voll");
    C.NextDueHour = 12;
    P.Deliveries.Add(C);
    FDeliverySlot Slot;
    Slot.Id = TEXT("slot");
    Slot.ContractId = C.Id;
    Slot.OutboundId = TEXT("delivery.job");
    P.DeliverySlots.Add(Slot);
    FTransport J = P.Shipments[0];
    J.Id = Slot.OutboundId;
    P.Shipments.Add(J);
    Rows = PlayerActivities(P);
    TestEqual(TEXT("Delivery groups its shipment once"), Rows.Num(), 3);
    TestTrue(TEXT("Concrete blocker"),
             Find(Rows, FString(TEXT("delivery|contract")))->ActionHint.Contains(TEXT("Ziellager voll")));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActivityReplay, "CoI.UI11.RealConstructionAndPurchaseSaveReplay",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FActivityReplay::RunTest(const FString &)
{
    FString Json, E;
    FCoIGeoMapData G;
    auto *Catalog = LoadObject<UCoIGeoCatalog>(nullptr, TEXT("/Game/Geography/Data/GeoCatalog.GeoCatalog"));
    if (!Catalog || !G.Load(Catalog->DefinitionJson, E) ||
        !FFileHelper::LoadFileToString(Json,
                                       *(FPaths::ProjectContentDir() / TEXT("Simulation/ap092_legacy_fixture.coisim"))))
        return false;
    TSharedPtr<FJsonObject> Root;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root);
    Root->GetObjectField(TEXT("Economy"))->SetNumberField(TEXT("Stage"), 2);
    Root->GetObjectField(TEXT("Economy"))->SetBoolField(TEXT("HouseholdModel"), false);
    Json.Empty();
    FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Json));
    FSimulation S;
    if (!TestTrue(*E, S.Load(Json, G, E)))
        return false;
    auto Queue = [&](FCommand C) {
        C.Sequence = S.NextSequence();
        C.Generation = S.GetGeneration();
        C.TargetStep = S.GetState().Step + 1;
        return S.Enqueue(C, E);
    };
    FCommand Build;
    Build.Kind = ECommandKind::Invest;
    Build.Origin = ECommandOrigin::Player;
    Build.CompanyId = S.GetSession().PlayerCompanyId;
    Build.Investment.Id = TEXT("ui11.build");
    Build.Investment.OwnerId = Build.CompanyId;
    Build.Investment.Action = TEXT("build");
    Build.Investment.DefinitionId = TEXT("build.warehouse");
    Build.Investment.CityId = TEXT("city.us.detroit");
    TestTrue(TEXT("Queue existing paid construction"), Queue(Build));
    const auto *Source = Find(S.GetState().Inventories, FString(TEXT("stock.merchant.wood")));
    if (!TestNotNull(TEXT("Existing stock"), Source))
        return false;
    const auto *Store = Find(S.GetState().Warehouses, Source->StorageId);
    FCommand Sell;
    Sell.Kind = ECommandKind::PlaceOrder;
    auto &O = Sell.Order;
    O.Id = TEXT("ui11.supply");
    O.ActorId = Source->OwnerId;
    O.StorageId = Source->StorageId;
    O.CityId = Store->CityId;
    O.MarketId =
        Find(S.GetScenario().Definitions.Regions, Find(S.GetScenario().Definitions.Places, Store->CityId)->RegionId)
            ->MarketId;
    O.GoodId = Source->GoodId;
    O.Side = TEXT("sell");
    O.OriginalKg = 10;
    O.LimitCentsPerKg = 1;
    TestTrue(TEXT("Offer ten existing kg"), Queue(Sell));
    FCommand Buy = Sell;
    Buy.Order.Id = TEXT("ui11.purchase");
    Buy.Order.ActorId = Build.CompanyId;
    Buy.Order.Side = TEXT("buy");
    Buy.Origin = ECommandOrigin::Player;
    Buy.CompanyId = Build.CompanyId;
    Buy.TrackTrade = true;
    Buy.TradePurpose = TEXT("restock");
    TestTrue(TEXT("Queue actual funded purchase"), Queue(Buy));
    S.StepOnce();
    for (const auto &R : S.GetResults())
        TestTrue(*R.Reason, R.Accepted);
    const auto Before = S.Fingerprint();
    const auto EventCount = S.GetSnapshot().Player.Events.Num();
    const auto First = ActivityDigest(S.GetSnapshot().Player);
    auto Rows = PlayerActivities(S.GetSnapshot().Player);
    TestNotNull(TEXT("Real ongoing build discoverable"), Find(Rows, FString(TEXT("project|ui11.build"))));
    TestTrue(TEXT("Actual purchase stays pickup required"), Rows.ContainsByPredicate([](const FActivityView &R) {
        return R.ObjectKind == TEXT("business") && R.Attention;
    }));
    for (int I = 0; I < 20; ++I)
        PlayerActivities(S.GetSnapshot().Player);
    TestEqual(TEXT("Projection creates no queue or economic mutations"), S.Fingerprint(), Before);
    TestEqual(TEXT("Projection creates no events"), S.GetSnapshot().Player.Events.Num(), EventCount);
    FString Disk;
    TestTrue(TEXT("Save existing orders"), S.SaveGameJson(Disk, E));
    FSimulation Reload;
    int32 Speed = 1;
    if (!TestTrue(*E, Reload.LoadGameJson(Disk, G, S.GetScenario(), E, Speed)))
        return false;
    TestEqual(TEXT("Reconstructed list identical after load"), ActivityDigest(Reload.GetSnapshot().Player), First);
    for (int H = 0; H < 30; ++H)
    {
        S.StepOnce();
        Reload.StepOnce();
    }
    TestEqual(TEXT("Same continuation"), S.EconomicFingerprint(), Reload.EconomicFingerprint());
    TestEqual(TEXT("No duplicate events after load"), S.GetSnapshot().Player.Events.Num(),
              Reload.GetSnapshot().Player.Events.Num());
    return TestTrue(*E, S.AuditRuntime(E));
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActivityWidgets, "CoI.UI11.PanelNavigationDraftSafetyAndStableRows",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FActivityWidgets::RunTest(const FString &)
{
    auto *Catalog =
        LoadObject<UCoIGeoCatalog>(nullptr, TEXT("/Game/Geography/Data/GeoCatalog_DE_NL_1913.GeoCatalog_DE_NL_1913"));
    auto IV = UWorld::InitializationValues()
                  .AllowAudioPlayback(false)
                  .CreatePhysicsScene(false)
                  .CreateNavigation(false)
                  .CreateAISystem(false)
                  .ShouldSimulatePhysics(false);
    auto *World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &IV);
    if (!World || !Catalog)
        return false;
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
    };
    World->SetGameInstance(NewObject<UGameInstance>(World));
    World->SpawnActor<ACoIGeoReference>()->Catalog = Catalog;
    auto *Sim = World->GetSubsystem<UCoISimulationSubsystem>();
    if (!Sim->Restart())
        return false;
    auto *HUD = NewObject<UCoIPlayerHUD>(World);
    HUD->Initialize();
    auto Slate = HUD->TakeWidget();
    ON_SCOPE_EXIT
    {
        HUD->ReleaseSlateResources(true);
    };
    const auto &P = Sim->GetSnapshot().Player;
    FCommand C;
    C.Kind = ECommandKind::Invest;
    C.Generation = Sim->GetSnapshot().Generation;
    C.Investment.Action = TEXT("build");
    C.Investment.DefinitionId = TEXT("build.warehouse");
    C.Investment.CityId = Find(P.Catalog.Companies, P.ActorId)->HeadquartersCityId;
    FString E;
    int64 Ticket = 0;
    if (!TestTrue(*E, Sim->SubmitPlayer(C, 1, Ticket, E)))
        return false;
    Sim->TogglePause();
    Sim->Tick(1.1f);
    Sim->TogglePause();
    HUD->Refresh();
    HUD->Action(TEXT("view|Unternehmen"));
    const auto Hash = Sim->Fingerprint();
    HUD->Action(TEXT("activitiesToggle"));
    TestEqual(TEXT("Overlay preserves left main view"), HUD->CurrentView(), FString(TEXT("Unternehmen")));
    TestFalse(TEXT("Real build creates visible row"), HUD->ActivityOrder.IsEmpty());
    if (HUD->ActivityOrder.IsEmpty())
        return false;
    const auto *BuildRow =
        HUD->ActivityData.FindByPredicate([](const FActivityView &R) { return R.ObjectKind == TEXT("project"); });
    if (!TestNotNull(TEXT("Actual submitted construction row"), BuildRow))
        return false;
    const auto Id = BuildRow->Id;
    const auto BuildCity = BuildRow->CityId;
    const int32 RowPosition = HUD->ActivityOrder.IndexOfByKey(Id);
    auto *Row = HUD->ActivityButtons[Id].Get();
    const auto Builds = HUD->ActivityBuildCount;
    for (int I = 0; I < 20; ++I)
        HUD->RefreshActivities();
    TestEqual(TEXT("No repeated row allocation"), HUD->ActivityBuildCount, Builds);
    TestTrue(TEXT("Same row identity"), HUD->ActivityButtons[Id] == Row);
    for (auto Size : {FVector2D(1280, 720), FVector2D(1920, 1080)})
    {
        HUD->NativeTick(FGeometry::MakeRoot(Size, FSlateLayoutTransform()), 0);
        auto *S = CastChecked<UCanvasPanelSlot>(HUD->ActivitiesPanel->Slot);
        TestTrue(TEXT("Activity panel within screen"),
                 S->GetPosition().X >= 0 && S->GetPosition().Y + S->GetSize().Y <= Size.Y);
        TestTrue(TEXT("Overlay leaves map between left and right panels"),
                 S->GetPosition().X > HUD->PanelWidth(Size.X) + 48.);
        TestTrue(TEXT("Overlay blocks map hit testing"), HUD->OverlayCovered(S->GetPosition() + FVector2D(10, 10)));
    }
    HUD->Action(TEXT("activityOpen|") + Id);
    TestEqual(TEXT("Opens actual detail"), HUD->CurrentView(), FString(TEXT("Aktivität")));
    TestFalse(TEXT("Marks location"), HUD->SelectionId.IsEmpty());
    TestEqual(TEXT("Navigation creates no command/event"), Sim->Fingerprint(), Hash);
    HUD->Action(TEXT("investBuild|build.warehouse"));
    const auto Dialog = HUD->DialogKind;
    HUD->Action(TEXT("activityOpen|") + Id);
    TestEqual(TEXT("Unconfirmed draft protected"), HUD->DialogKind, Dialog);
    HUD->Escape();
    HUD->Action(TEXT("activitiesFilter"));
    HUD->Action(TEXT("activitiesSort"));
    TestEqual(TEXT("Filter/reorder read only"), Sim->Fingerprint(), Hash);
    if(const auto* Other=HUD->ActivityData.FindByPredicate([&](const FActivityView& R){return R.Id!=Id;}))
    {
        const auto OtherId=Other->Id;
        HUD->Action(TEXT("activityOpen|")+OtherId);HUD->Action(TEXT("panelBack"));
        TestEqual(TEXT("Back restores the selected activity detail"),HUD->FocusedActivity,Id);
        TestEqual(TEXT("Back restores its map location"),HUD->SelectionId,BuildCity);
        TestEqual(TEXT("History navigation remains read only"),Sim->Fingerprint(),Hash);
    }
    auto *SnapshotRow = HUD->ActivityButtons[Id].Get();
    Sim->TogglePause();
    Sim->Tick(1.1f);
    Sim->TogglePause();
    HUD->Refresh();
    TestTrue(TEXT("Existing row stable across real snapshot progress"), HUD->ActivityButtons[Id] == SnapshotRow);
    TestEqual(TEXT("Existing ordering stable across snapshot progress"), HUD->ActivityOrder.IndexOfByKey(Id),
              RowPosition);
    return true;
}
#endif
