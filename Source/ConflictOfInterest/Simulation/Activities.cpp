#include "Activities.h"
#include "SimArchive.h"
#include "TradeBusiness.h"
namespace CoISim
{
namespace
{
FString ActivityCity(const FPlayerView &P, const FString &Id)
{
    const auto *C = Find(P.Catalog.Places, Id);
    return C ? C->Name : TEXT("Ort nicht verfügbar");
}
FString ActivityGood(const FPlayerView &P, const FString &Id)
{
    const auto *G = Find(P.Catalog.Goods, Id);
    return G ? G->Name : TEXT("Leerfahrt");
}
int64 ActivityEventHour(const FPlayerView &P, const FString &Id)
{
    int64 H = -1;
    for (const auto &E : P.Events)
        if (E.ObjectId == Id)
            H = FMath::Max(H, E.Hour);
    return H;
}
int64 OrderEnd(const FPlayerView &P, const FMarketOrder &O)
{
    if (O.Status == TEXT("expired"))
        return O.ExpiresStep;
    int64 H = ActivityEventHour(P, O.Id);
    for (const auto &T : P.Trades)
        if (T.BuyOrderId == O.Id || T.SellOrderId == O.Id)
            H = FMath::Max(H, T.Step);
    return H;
}
void ActivityTiming(FActivityView &R, int64 H, int64 Start, int64 End)
{
    R.StartHour = Start;
    R.EndHour = End;
    R.DueHour = End;
    if (End > Start)
        R.Progress = FMath::Clamp(double(H - Start) / double(End - Start), 0., 1.);
}
} // namespace
FString ActivityCategory(const FString &Kind)
{
    return Kind == TEXT("build")   ? TEXT("Bau / Ausbau")
           : Kind == TEXT("trade") ? TEXT("Handel / Abholung")
                                   : TEXT("Transporte");
}
bool ActivityBefore(const FActivityView &A, const FActivityView &B)
{
    if (A.Attention != B.Attention)
        return A.Attention;
    const int64 AH = A.DueHour < 0 ? MAX_int64 : A.DueHour, BH = B.DueHour < 0 ? MAX_int64 : B.DueHour;
    return AH == BH ? A.Id < B.Id : AH < BH;
}
TArray<FActivityView> PlayerActivities(const FPlayerView &P, bool IncludeHistory)
{
    TArray<FActivityView> Rows;
    if (P.ActorId.IsEmpty())
        return Rows;
    auto Keep = [&](FActivityView R, int64 CompletedHour = -1) {
        if (!R.Completed || IncludeHistory ||
            (CompletedHour >= 0 && P.Hour >= CompletedHour && P.Hour - CompletedHour < ActivityCompletionHours))
            Rows.Add(MoveTemp(R));
    };
    TSet<FString> LinkedOrders, LinkedJobs;
    for (const auto &X : P.Projects)
        if (X.OwnerId == P.ActorId)
        {
            FActivityView R;
            R.Id = TEXT("project|") + X.Id;
            R.Kind = TEXT("build");
            R.ObjectKind = TEXT("project");
            R.ObjectId = X.Id;
            R.CityId = X.CityId;
            const auto *D = Find(P.Catalog.Construction, X.DefinitionId);
            R.Title = D ? D->Name : TEXT("Bauprojekt");
            R.Completed = X.Status == TEXT("complete");
            R.Status = R.Completed            ? TEXT("Fertig und bezahlt")
                       : X.TargetId.IsEmpty() ? TEXT("Im Bau")
                                              : TEXT("Im Ausbau");
            R.Detail = ActivityCity(P, X.CityId) + TEXT(" · ") + Display::Money(X.CostCents) +
                       (R.Completed ? TEXT(" bezahlt") : TEXT(" gebunden"));
            ActivityTiming(R, P.Hour, X.StartHour, X.FinishHour);
            R.DueLabel = TEXT("Fertigstellung: ");
            R.ActionHint = TEXT("Bauvorhaben ansehen");
            Keep(R, X.FinishHour);
        }
    for (const auto &B : P.Businesses)
        if (B.OwnerId == P.ActorId)
        {
            LinkedOrders.Add(B.OrderId);
            FActivityView R;
            R.Id = TEXT("business|") + B.Id;
            R.Kind = TEXT("trade");
            R.ObjectKind = TEXT("business");
            R.ObjectId = B.Id;
            const auto *W = Find(P.Stores, B.StorageId);
            R.CityId = W ? W->CityId : TEXT("");
            R.Title = ActivityGood(P, B.GoodId);
            R.Status = BusinessPhase(B, W && W->Own);
            const auto *O = Find(P.Orders, B.OrderId);
            R.DueHour = O && O->Status == TEXT("open") ? O->ExpiresStep : -1;
            R.DueLabel = TEXT("Auftrag gültig bis: ");
            int64 CompletedHour = O ? OrderEnd(P, *O) : B.CreatedHour, Delivered = 0;
            bool Active = false;
            const FTransport *Next = nullptr;
            for (const auto &L : B.Legs)
            {
                LinkedJobs.Add(L.Id);
                Delivered += L.DeliveredKg;
                if (const auto *J = Find(P.Shipments, L.Id); J && J->OwnerId == P.ActorId)
                {
                    CompletedHour = FMath::Max(CompletedHour, J->ActualArrivalHour);
                    if (J->Status == TEXT("planned") || J->Status == TEXT("moving"))
                    {
                        Active = true;
                        if (!Next || J->ArrivalStep < Next->ArrivalStep)
                            Next = J;
                    }
                }
            }
            const int64 Pickup = B.Side == TEXT("buy") ? FMath::Max(0LL, B.FilledKg - BusinessAssignedKg(B)) : 0;
            const bool NeedsPickup = Pickup > 0 && (!(W && W->Own) || B.Purchase.Enabled);
            R.Completed = BusinessFinished(B, W && W->Own) && !Active && !NeedsPickup;
            R.Detail = ActivityCity(P, R.CityId) + TEXT(" · ") +
                       (B.Side == TEXT("buy") ? TEXT("gekauft ") : TEXT("verkauft ")) + Display::Quantity(B.FilledKg) +
                       TEXT(" / ") + Display::Quantity(B.RequestedKg);
            if (Next)
            {
                ActivityTiming(R, P.Hour, Next->DepartureStep, Next->ArrivalStep);
                R.DueLabel = TEXT("Nächste Ankunft: ");
                R.Detail += TEXT(" · nächste Ankunft ") + ActivityCity(P, Next->ToCityId) + TEXT(" · angekommen ") +
                            Display::Quantity(Delivered);
            }
            if (NeedsPickup)
            {
                R.Attention = !(B.Purchase.Enabled && B.Purchase.Phase == TEXT("ready"));
                if (R.Attention)
                    R.Status = TEXT("Gekauft – Abholung erforderlich");
                R.Detail += TEXT(" · noch abzuholen ") + Display::Quantity(Pickup);
                int64 Free = 0;
                for (const auto &I : P.Stocks)
                    if (I.OwnerId == P.ActorId && I.StorageId == B.StorageId && I.GoodId == B.GoodId)
                        Free += FMath::Max(0LL, I.QuantityKg - I.ReservedKg);
                R.Detail += TEXT(" · am Quellort frei ") + Display::Quantity(Free);
                if (R.Attention)
                    R.ActionHint =
                        B.LastReason.IsEmpty()
                            ? (Free > 0 ? TEXT("Abholung im Handelsvorgang planen")
                                        : TEXT("Quellbestand prüfen: verbraucht, verkauft, verdorben oder reserviert"))
                            : B.LastReason + TEXT(" · Abholung neu prüfen");
            }
            if (R.ActionHint.IsEmpty())
                R.ActionHint = TEXT("Handelsvorgang ansehen");
            Keep(R, CompletedHour);
        }
    for (const auto &C : P.Deliveries)
        if (C.OwnerId == P.ActorId)
        {
            FActivityView R;
            R.Id = TEXT("delivery|") + C.Id;
            R.Kind = TEXT("transport");
            R.ObjectKind = TEXT("delivery");
            R.ObjectId = C.Id;
            R.CityId = C.Terms.FromCityId;
            R.Title = TEXT("Lieferregel · ") + ActivityGood(P, C.Terms.GoodId);
            bool Active = false;
            const FTransport *Next = nullptr;
            int64 End = ActivityEventHour(P, C.Id);
            for (const auto &X : P.DeliverySlots)
                if (X.ContractId == C.Id)
                    for (const auto &Id : {X.OutboundId, X.ReturnId})
                        if (!Id.IsEmpty())
                        {
                            LinkedJobs.Add(Id);
                            if (const auto *J = Find(P.Shipments, Id); J && J->OwnerId == P.ActorId)
                            {
                                End = FMath::Max(End, J->ActualArrivalHour);
                                if (J->Status == TEXT("planned") || J->Status == TEXT("moving"))
                                {
                                    Active = true;
                                    if (!Next || J->ArrivalStep < Next->ArrivalStep)
                                        Next = J;
                                }
                            }
                        }
            R.Completed = C.Status != TEXT("active") && !Active;
            R.Attention = !R.Completed && C.LastMissedKg > 0;
            R.Status = R.Attention   ? TEXT("Nachschub blockiert")
                       : Active      ? TEXT("Lieferung unterwegs / geplant")
                       : R.Completed ? TEXT("Lieferregel beendet")
                                     : TEXT("Nächste Lieferung geplant");
            R.DueHour = C.NextDueHour;
            R.DueLabel = TEXT("Nächste Lieferung: ");
            if (Next)
            {
                ActivityTiming(R, P.Hour, Next->DepartureStep, Next->ArrivalStep);
                R.DueLabel = TEXT("Nächste Ankunft: ");
            }
            R.Detail = ActivityCity(P, C.Terms.FromCityId) + TEXT(" → ") + ActivityCity(P, C.Terms.ToCityId) +
                       TEXT(" · je ") + Display::Quantity(C.Terms.Kg) + TEXT(" · geliefert ") +
                       Display::Quantity(C.DeliveredKg);
            R.ActionHint =
                R.Attention ? C.Cause + TEXT(" · Lieferregel und Fehlmenge prüfen") : TEXT("Lieferregel ansehen");
            Keep(R, End);
        }
    for (const auto &O : P.Orders)
        if (O.ActorId == P.ActorId && !LinkedOrders.Contains(O.Id))
        {
            FActivityView R;
            R.Id = TEXT("order|") + O.Id;
            R.Kind = TEXT("trade");
            R.ObjectKind = TEXT("order");
            R.ObjectId = O.Id;
            if (const auto *W = Find(P.Stores, O.StorageId))
                R.CityId = W->CityId;
            R.Title = (O.Side == TEXT("buy") ? FString(TEXT("Kauf · ")) : FString(TEXT("Verkauf · "))) +
                      ActivityGood(P, O.GoodId);
            R.Completed = O.Status != TEXT("open");
            R.Status = R.Completed ? TEXT("Marktauftrag beendet") : TEXT("Marktauftrag offen");
            R.DueHour = O.ExpiresStep;
            R.DueLabel = TEXT("Auftrag gültig bis: ");
            R.Detail = ActivityCity(P, R.CityId) + TEXT(" · Rest ") + Display::Quantity(O.RemainingKg) + TEXT(" / ") +
                       Display::Quantity(O.OriginalKg) + TEXT(" · ") + Display::Money(O.LimitCentsPerKg) +
                       TEXT(" / kg");
            R.ActionHint = TEXT("Eigenen Marktauftrag ansehen");
            Keep(R, OrderEnd(P, O));
        }
    for (const auto &J : P.Shipments)
        if (J.OwnerId == P.ActorId && !LinkedJobs.Contains(J.Id))
        {
            FActivityView R;
            R.Id = TEXT("shipment|") + J.Id;
            R.Kind = TEXT("transport");
            R.ObjectKind = TEXT("shipment");
            R.ObjectId = J.Id;
            R.CityId = J.Status == TEXT("planned") ? J.FromCityId : J.ToCityId;
            R.Title = ActivityGood(P, J.GoodId);
            R.Completed = J.Status != TEXT("planned") && J.Status != TEXT("moving");
            R.Status = J.Status == TEXT("planned")   ? TEXT("Transport geplant")
                       : J.Status == TEXT("moving")  ? TEXT("Unterwegs")
                       : J.Status == TEXT("arrived") ? TEXT("Angekommen")
                                                     : TEXT("Storniert");
            R.Detail = ActivityCity(P, J.FromCityId) + TEXT(" → ") + ActivityCity(P, J.ToCityId) + TEXT(" · ") +
                       Display::Quantity(J.Kg);
            ActivityTiming(R, P.Hour, J.DepartureStep, J.ArrivalStep);
            R.DueLabel = TEXT("Ankunft: ");
            R.ActionHint = TEXT("Transport ansehen");
            Keep(R, J.Status == TEXT("arrived") ? J.ActualArrivalHour : ActivityEventHour(P, J.Id));
        }
    Rows.Sort(ActivityBefore);
    return Rows;
}
} // namespace CoISim
