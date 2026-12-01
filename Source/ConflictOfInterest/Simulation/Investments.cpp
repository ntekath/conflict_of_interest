#include "Investments.h"
#include "SimCore.h"
#include "Banking.h"
#include "SimArchive.h"
namespace CoISim
{
namespace
{
FString InvestmentAccount(const FState &W, const FString &Owner)
{
    const auto *C = Find(W.Companies, Owner);
    return C ? C->AccountId : TEXT("");
}
bool InvestmentBusy(const FState &W, const FString &Asset)
{
    for (const auto &P : W.Projects)
        if (P.Status == TEXT("building") && P.TargetId == Asset)
            return true;
    return false;
}
bool SaleClear(const FState &W, const FAssetSale &Sale, int64 Hour, FString &E)
{
    auto Fail = [&](const FString &Why) {
        E = TEXT("Assetkauf gesperrt: ") + Why;
        return false;
    };
    const auto *F = Sale.Kind == TEXT("facility") ? Find(W.Facilities, Sale.AssetId) : nullptr;
    const auto *Store = Find(W.Warehouses, F ? F->StorageId : Sale.AssetId);
    if (!Store || (Sale.Kind == TEXT("facility") && !F) || Store->CityId != Sale.CityId ||
        Store->OwnerId != Sale.SellerId || (F && (F->OwnerId != Sale.SellerId || F->CityId != Sale.CityId)))
        return Fail(TEXT("Angebot passt nicht mehr zum Eigentümer/Standort."));
    for (const auto &C : W.Deliveries)
        if (C.Status == TEXT("active") && (C.SourceStoreId == Store->Id || C.DestinationStoreId == Store->Id))
            return Fail(TEXT("Aktive Lieferbeziehung am Asset; zuerst geordnet stoppen."));
    for (const auto &J : W.ServiceEmployment)
        if (J.Id == Store->Id && J.PaidUntilHour > Hour && !J.Employment.IsEmpty())
            return Fail(TEXT("Bezahlte Lagerstellen noch gebunden; erst geordnet freigeben."));
    if (InvestmentBusy(W, Sale.AssetId) || InvestmentBusy(W, Store->Id))
        return Fail(TEXT("Laufendes Ausbauprojekt."));
    if (Store->ReservedIncomingPoints || Store->ArrearsCents)
        return Fail(TEXT("Zielreservierung oder Lagerrückstand."));
    for (const auto &I : W.Inventories)
        if (I.StorageId == Store->Id && (I.QuantityKg || I.ReservedKg || I.RentArrearsCents))
            return Fail(TEXT("Lager muss leer und ohne Waren-/Mietverpflichtungen sein."));
    for (const auto &O : W.Orders)
        if (O.StorageId == Store->Id && O.Status == TEXT("open"))
            return Fail(TEXT("Offene Kauf-/Verkaufsaufträge am Asset."));
    for (const auto &J : W.Transports)
        if (J.Status == TEXT("planned") || J.Status == TEXT("moving"))
        {
            const auto *I = Find(W.Inventories, J.SourceInventoryId);
            if (J.DestinationStorageId == Store->Id || (I && I->StorageId == Store->Id))
                return Fail(TEXT("Aktive Lieferung am Asset."));
        }
    for (const auto &R : W.Reservations)
        if (R.Active)
        {
            const auto *I = Find(W.Inventories, R.InventoryId);
            if (R.WarehouseId == Store->Id || (I && I->StorageId == Store->Id))
                return Fail(TEXT("Aktive Assetreservierung."));
        }
    for (const auto &Other : W.Facilities)
        if (Other.StorageId == Store->Id && (!F || Other.Id != F->Id))
            return Fail(TEXT("Lager gehört zu einem anderen Betrieb; kein separater Verkauf."));
    if (F && (F->PayrollArrearsCents || F->OperatingArrearsCents || F->PaidUntilHour > Hour))
        return Fail(TEXT("Unabgewickelte Lohn-/Betriebsverpflichtungen."));
    return true;
}
} // namespace
FResourceAvailability ResourceAvailability(const FDefinitions &D, const FState &W, const FString &Id)
{
    FResourceAvailability A;
    A.Id = Id;
    const auto *Site = Find(D.ResourceSites, Id);
    if (!Site)
        return A;
    A.Total = Site->MaxBatchesPerHour;
    for (const auto &F : W.Facilities)
        if (F.ResourceSiteId == Id)
            A.Used += F.ResourceBatchesPerHour;
    for (const auto &P : W.Projects)
        if (P.Status == TEXT("building") && P.ResourceSiteId == Id)
        {
            const auto *B = Find(D.Construction, P.DefinitionId);
            const auto *T = B ? Find(D.FacilityTypes, B->TypeId) : nullptr;
            if (T)
                A.Reserved += T->CapacityBatchesPerHour;
        }
    A.Available = FMath::Max(0LL, A.Total - A.Used - A.Reserved);
    const auto *R = Find(W.ResourceSites, Id);
    A.RemainingKg = R ? R->RemainingKg : Site->InitialKg;
    return A;
}
bool ValidateInvestments(const FScenario &S, const FState &W, bool Initial, FString &E)
{
    const auto &D = S.Definitions;
    auto Fail = [&](const FString &Id) {
        E = TEXT("Invalid construction/sale contract: ") + Id;
        return false;
    };
    TSet<FString> Ids;
    for (const auto &B : D.Construction)
    {
        if (B.Id.IsEmpty() || Ids.Contains(B.Id) || B.Name.IsEmpty() || B.CostCents < 1 ||
            B.CostCents > 1000000000000LL || B.DurationHours < 1 || B.DurationHours > 8760 ||
            (!Find(W.Accounts, B.ProviderAccountId) ||
             !Find(D.Companies, Find(W.Accounts, B.ProviderAccountId)->OwnerId)) ||
            (B.Kind != TEXT("warehouse") && B.Kind != TEXT("facility")))
            return Fail(B.Id);
        Ids.Add(B.Id);
        if (B.Kind == TEXT("warehouse"))
        {
            const auto *T = Find(D.WarehouseTypes, B.TypeId);
            const auto *Old = Find(D.WarehouseTypes, B.FromTypeId);
            if (!T || !B.StorageTypeId.IsEmpty() ||
                (!B.FromTypeId.IsEmpty() && (!Old || T->CapacityPoints <= Old->CapacityPoints)))
                return Fail(B.Id);
        }
        else if (!Find(D.FacilityTypes, B.TypeId) || !Find(D.WarehouseTypes, B.StorageTypeId) ||
                 !B.FromTypeId.IsEmpty())
            return Fail(B.Id);
    }
    Ids.Reset();
    for (const auto &P : D.BuildPlots)
    {
        const auto *Site = Find(D.ResourceSites, P.ResourceSiteId);
        if (P.Id.IsEmpty() || Ids.Contains(P.Id) || !Find(D.Places, P.CityId) ||
            (P.Kind != TEXT("warehouse") && P.Kind != TEXT("facility")) ||
            (!P.ResourceSiteId.IsEmpty() && (!Site || Site->CityId != P.CityId)))
            return Fail(P.Id);
        Ids.Add(P.Id);
    }
    if (Initial && !W.Projects.IsEmpty())
        return Fail(TEXT("initial projects must be empty"));
    Ids.Reset();
    TSet<FString> Plots, Targets;
    for (const auto &P : W.Projects)
    {
        const auto *B = Find(D.Construction, P.DefinitionId);
        if (P.Id.IsEmpty() || Ids.Contains(P.Id) || !B || !Find(W.Companies, P.OwnerId) || !Find(D.Places, P.CityId) ||
            (P.Status != TEXT("building") && P.Status != TEXT("complete")) || P.CostCents != B->CostCents ||
            P.FinishHour != P.StartHour + B->DurationHours || P.StartHour < 0)
            return Fail(P.Id);
        Ids.Add(P.Id);
        if (P.TargetId.IsEmpty())
        {
            if (!B->FromTypeId.IsEmpty())
                return Fail(P.Id);
            const auto *T = B->Kind == TEXT("facility") ? Find(D.FacilityTypes, B->TypeId) : nullptr;
            if (T && T->ResourceRequirement != TEXT("none"))
            {
                const auto *Site = Find(D.ResourceSites, P.ResourceSiteId);
                if (!Site || Site->CityId != P.CityId || Site->Kind != T->ResourceRequirement)
                    return Fail(P.Id);
            }
            else if (!P.ResourceSiteId.IsEmpty())
                return Fail(P.Id);
        }
        else if (B->FromTypeId.IsEmpty() || !P.ResourceSiteId.IsEmpty())
            return Fail(P.Id);
        if (P.Status == TEXT("building") && !P.TargetId.IsEmpty())
        {
            if (Targets.Contains(P.TargetId))
                return Fail(P.Id);
            Targets.Add(P.TargetId);
            const auto *T = Find(W.Warehouses, P.TargetId);
            if (!T || T->OwnerId != P.OwnerId || T->CityId != P.CityId || T->TypeId != B->FromTypeId)
                return Fail(P.Id);
        }
        if (P.Status == TEXT("complete"))
        {
            const auto *Store = Find(W.Warehouses, P.AssetId);
            const auto *Facility = Find(W.Facilities, P.AssetId);
            if (B->Kind == TEXT("warehouse") ? (!Store || Store->CityId != P.CityId)
                                             : (!Facility || Facility->CityId != P.CityId))
                return Fail(P.Id);
        }
    }
    Ids.Reset();
    TSet<FString> Offered;
    for (const auto &A : W.AssetSales)
    {
        if (A.Id.IsEmpty() || Ids.Contains(A.Id) || !Find(W.Companies, A.SellerId) || !Find(D.Places, A.CityId) ||
            A.PriceCents < 1 || A.PriceCents > 1000000000000LL || A.ExpiresHour < 1 ||
            (A.Kind != TEXT("warehouse") && A.Kind != TEXT("facility")))
            return Fail(A.Id);
        Ids.Add(A.Id);
        if (A.Active)
        {
            const auto *F = Find(W.Facilities, A.AssetId);
            const auto *Store = Find(W.Warehouses, A.AssetId);
            if (Offered.Contains(A.AssetId) ||
                (A.Kind == TEXT("facility") ? (!F || F->OwnerId != A.SellerId || F->CityId != A.CityId)
                                            : (!Store || Store->OwnerId != A.SellerId || Store->CityId != A.CityId)))
                return Fail(A.Id);
            Offered.Add(A.AssetId);
        }
    }
    return true;
}
bool FSimulation::PreviewInvestment(const FInvestmentRequest &R, FInvestmentQuote &Q, FString &E) const
{
    Q = {};
    Q.Hour = State.EconomyHour;
    Q.Generation = Generation;
    Q.Version = Version;
    auto Fail = [&](const FString &Why) {
        E = Why;
        return false;
    };
    if (!Loaded || !Find(State.Companies, R.OwnerId) || !Find(Scenario.Definitions.Places, R.CityId))
        return Fail(TEXT("Ungültiges Unternehmen oder Stadthub."));
    const auto *Account = Find(State.Accounts, InvestmentAccount(State, R.OwnerId));
    if (!Account)
        return Fail(TEXT("Firmenkonto fehlt."));
    if (R.Action == TEXT("buy"))
    {
        const auto *Sale = Find(State.AssetSales, R.TargetId);
        if (!Sale || !Sale->Active || Sale->ExpiresHour <= State.EconomyHour || Sale->CityId != R.CityId ||
            Sale->SellerId == R.OwnerId)
            return Fail(TEXT("Kein gültiges fremdes Verkaufsangebot an diesem Ort."));
        if (Pledged(State, Sale->AssetId))
        {
            E = TEXT("Asset ist als Kreditsicherheit gebunden.");
            return false;
        }
        if (!SaleClear(State, *Sale, State.EconomyHour, E))
            return false;
        Q.CostCents = Sale->PriceCents;
        Q.FinishHour = State.EconomyHour;
        Q.Summary =
            TEXT("Kauf eines bestehenden ") +
            (Sale->Kind == TEXT("facility") ? FString(TEXT("Betriebs einschließlich zugeordnetem leerem Betriebslager"))
                                            : FString(TEXT("Lagers"))) +
            TEXT(". Zahlung an ") + Find(Scenario.Definitions.Companies, Sale->SellerId)->Name +
            TEXT(". Kein Geld, keine Ware und kein Fahrzeug enthalten.");
        const auto *Plant = Sale->Kind == TEXT("facility") ? Find(State.Facilities, Sale->AssetId) : nullptr;
        const auto *Store = Find(State.Warehouses, Plant ? Plant->StorageId : Sale->AssetId);
        const auto *StoreType = Find(Scenario.Definitions.WarehouseTypes, Store->TypeId);
        Q.Summary += TEXT(" Standort ") + Find(Scenario.Definitions.Places, Sale->CityId)->Name +
                     TEXT(". Lagerkapazität ") + Display::Number(StoreType->CapacityPoints) + TEXT(" Punkte; ") +
                     Display::Money(StoreType->DailyCostCents) + TEXT(" Fixkosten/Tag.");
        if (Plant)
        {
            const auto *T = Find(Scenario.Definitions.FacilityTypes, Plant->TypeId);
            Q.Summary += TEXT(" Beschäftigte werden freigegeben und müssen neu bezahlt besetzt werden: ") +
                         Display::Number(T->Jobs) + TEXT(" Stellen zu ") + Display::Money(T->DailyWageCents) +
                         TEXT(" / Tag plus ") + Display::Money(T->DailyOperatingCostCents) + TEXT(" Betrieb/Tag.");
        }
    }
    else
    {
        if (!R.Id.IsEmpty() && Find(State.Projects, R.Id))
            return Fail(TEXT("Projekt-ID bereits vergeben."));
        const auto *B = Find(Scenario.Definitions.Construction, R.DefinitionId);
        if (!B)
            return Fail(TEXT("Unbekannte Bau-/Ausbaudefinition."));
        if (B->ProviderAccountId == Account->Id)
            return Fail(TEXT("Bauanbieter muss ein anderes Zahlungskonto besitzen."));
        Q.CostCents = B->CostCents;
        Q.FinishHour = State.EconomyHour + B->DurationHours;
        if (R.Action == TEXT("build"))
        {
            if (!B->FromTypeId.IsEmpty() || !R.TargetId.IsEmpty())
                return Fail(TEXT("Keine Neubaudefinition."));
            const auto *Type =
                B->Kind == TEXT("facility") ? Find(Scenario.Definitions.FacilityTypes, B->TypeId) : nullptr;
            if (Type && Type->ResourceRequirement != TEXT("none"))
            {
                const auto *Site = Find(Scenario.Definitions.ResourceSites, R.ResourceSiteId);
                if (!Site || Site->CityId != R.CityId || Site->Kind != Type->ResourceRequirement)
                    return Fail(TEXT("Keine passende Umlandressource: geeignete Fläche bzw. erschließbares Vorkommen "
                                     "mit freien Rechten erforderlich."));
                const auto A = ResourceAvailability(Scenario.Definitions, State, Site->Id);
                Q.Summary = TEXT("Ressourcenrecht (Chargen/h): gesamt ") + Display::Number(A.Total) +
                            TEXT(", genutzt ") + Display::Number(A.Used) + TEXT(", reserviert ") +
                            Display::Number(A.Reserved) + TEXT(", verfügbar ") + Display::Number(A.Available) +
                            TEXT(", Projektbedarf ") + Display::Number(Type->CapacityBatchesPerHour) + TEXT(". ");
                if (Site->Kind != TEXT("farmland"))
                    Q.Summary += TEXT("Erschließbarer Restbestand: ") + Display::Quantity(A.RemainingKg) + TEXT(". ");
                if ((Site->Kind != TEXT("farmland") && A.RemainingKg <= 0) ||
                    A.Available < Type->CapacityBatchesPerHour)
                    return Fail(Q.Summary + TEXT("Nicht genügend freie geeignete Ressourcenrechte."));
            }
            else if (!R.ResourceSiteId.IsEmpty())
                return Fail(TEXT("Standardgebäude benötigen kein Ressourcenrecht."));
            Q.Summary +=
                B->Name + TEXT(". Standort am gewählten Stadthub, keine Grundstücksslots. Benötigte Spezialressourcen "
                               "und Geld werden gemeinsam reserviert. Vor Fertigstellung keine Kapazität, Produktion "
                               "oder laufenden Kosten; keine Startwaren oder Gratislieferung.");
            const auto *StoreType =
                Find(Scenario.Definitions.WarehouseTypes, B->Kind == TEXT("warehouse") ? B->TypeId : B->StorageTypeId);
            Q.Summary += TEXT(" Lager: ") + Display::Number(StoreType->CapacityPoints) + TEXT(" Punkte, ") +
                         Display::Money(StoreType->DailyCostCents) + TEXT(" Fixkosten/Tag.");
            if (B->Kind == TEXT("facility"))
            {
                const auto *T = Find(Scenario.Definitions.FacilityTypes, B->TypeId);
                const auto *Site = Find(Scenario.Definitions.ResourceSites, R.ResourceSiteId);
                Q.Summary += TEXT(" Produktion: ") + Display::Number(T->CapacityBatchesPerHour) +
                             TEXT(" Chargen/h nominal, Eignung ") +
                             Display::Percent(double(Site ? Site->SuitabilityPermille : 1000) / 1000.) + TEXT(". ") +
                             Display::Number(T->Jobs) + TEXT(" Stellen zu ") + Display::Money(T->DailyWageCents) +
                             TEXT(" / Tag plus ") + Display::Money(T->DailyOperatingCostCents) +
                             TEXT(" Betrieb/Tag; gedeckte Neueinstellung zum nächsten Lohntermin (Intervall ") +
                             Display::Duration(Scenario.Economy.PayrollHours) + TEXT(").");
            }
        }
        else if (R.Action == TEXT("upgrade"))
        {
            const auto *W = Find(State.Warehouses, R.TargetId);
            if (B->Kind != TEXT("warehouse") || B->FromTypeId.IsEmpty() || !W || W->OwnerId != R.OwnerId ||
                W->CityId != R.CityId || W->TypeId != B->FromTypeId || !R.ResourceSiteId.IsEmpty())
                return Fail(TEXT("Kein eigener passender Lagerausbau an diesem Ort."));
            if (InvestmentBusy(State, W->Id))
                return Fail(TEXT("Für dieses Asset läuft bereits ein Ausbau."));
            const auto *Old = Find(Scenario.Definitions.WarehouseTypes, W->TypeId);
            const auto *New = Find(Scenario.Definitions.WarehouseTypes, B->TypeId);
            if (New->CapacityPoints <= Old->CapacityPoints ||
                New->CapacityPoints < UsedStorage(W->Id) + W->ReservedIncomingPoints)
                return Fail(TEXT("Ausbau darf belegte/reservierte Kapazität nicht verkleinern."));
            Q.Summary = TEXT("Lagerausbau: ") + Display::Number(Old->CapacityPoints) + TEXT(" → ") +
                        Display::Number(New->CapacityPoints) + TEXT(" Punkte; Fixkosten ") +
                        Display::Money(Old->DailyCostCents) + TEXT(" → ") + Display::Money(New->DailyCostCents) +
                        TEXT(" / Tag. Bis Fertigstellung laufen Betrieb, Waren und Buchungen mit bisheriger Kapazität "
                             "unverändert weiter.");
        }
        else
            return Fail(TEXT("Unbekannte Investitionsaktion."));
        Q.Summary += TEXT(" Zahlung bei Fertigstellung an ") +
                     Find(Scenario.Definitions.Companies, Find(State.Accounts, B->ProviderAccountId)->OwnerId)->Name +
                     TEXT(". Kein Baustorno in dieser Version.");
    }
    if ((R.MaxCostCents > 0 && Q.CostCents > R.MaxCostCents) ||
        (R.ApprovedDurationHours > 0 && R.Action != TEXT("buy") &&
         Q.FinishHour - State.EconomyHour != R.ApprovedDurationHours))
        return Fail(
            TEXT("Kosten oder Bauzeit haben sich gegenüber der Bestätigung geändert. Neue Vorschau bestätigen."));
    if (Q.CostCents > Account->BalanceCents - Account->ReservedCents)
        return Fail(TEXT(
            "Ungedeckte Investition: frei verfügbares Geld reicht nicht; bestehende Reservierungen bleiben erhalten."));
    E.Empty();
    return true;
}
bool FSimulation::Invest(const FInvestmentRequest &R, FString &E)
{
    FInvestmentQuote Q;
    if (R.Id.IsEmpty() || R.Id.Len() > 96 || Find(State.Projects, R.Id))
    {
        E = TEXT("Ungültige oder doppelte Projekt-ID.");
        return false;
    }
    if (!PreviewInvestment(R, Q, E))
        return false;
    const FState Backup = State;
    if (R.Action == TEXT("buy"))
    {
        auto *A = Find(State.AssetSales, R.TargetId);
        if (!Pay(InvestmentAccount(State, R.OwnerId), InvestmentAccount(State, A->SellerId), Q.CostCents,
                 TEXT("asset_purchase")))
        {
            E = TEXT("Kaufzahlung nicht gedeckt.");
            return false;
        }
        AccountingAssetBuy(A->AssetId, R.OwnerId, A->SellerId, Q.CostCents);
        auto *F = A->Kind == TEXT("facility") ? Find(State.Facilities, A->AssetId) : nullptr;
        auto *W = Find(State.Warehouses, F ? F->StorageId : A->AssetId);
        W->OwnerId = R.OwnerId;
        if (F)
        {
            for (const auto &J : F->Employment)
                Find(State.Groups, J.GroupId)->Employed -= J.Workers;
            F->Employment.Reset();
            F->OwnerId = R.OwnerId;
            F->PaidUntilHour = State.EconomyHour;
            F->OperatingPaidUntilHour = State.EconomyHour;
            F->UnfundedJobs = 0;
            F->LastBatches = F->UtilizationPermille = 0;
            F->ProductionRemainder = 0;
        }
        A->Active = false;
    }
    else
    {
        FConstructionProject P;
        P.Id = R.Id;
        P.OwnerId = R.OwnerId;
        P.CityId = R.CityId;
        P.DefinitionId = R.DefinitionId;
        P.ResourceSiteId = R.ResourceSiteId;
        P.TargetId = R.TargetId;
        P.AssetId = R.Action == TEXT("upgrade") ? R.TargetId : R.Id + TEXT(".asset");
        P.StorageId = R.Id + TEXT(".store");
        P.Status = TEXT("building");
        P.StartHour = State.EconomyHour;
        P.FinishHour = Q.FinishHour;
        P.CostCents = Q.CostCents;
        if (R.Action == TEXT("build") && (Find(State.Warehouses, P.AssetId) || Find(State.Facilities, P.AssetId) ||
                                          Find(State.Warehouses, P.StorageId)))
        {
            E = TEXT("Asset-ID bereits vergeben.");
            return false;
        }
        Find(State.Accounts, InvestmentAccount(State, R.OwnerId))->ReservedCents += Q.CostCents;
        State.Projects.Add(P);
    }
    InitializeOperatingRules();
    if (!AuditRuntime(E))
    {
        State = Backup;
        E = TEXT("Investition vollständig zurückgerollt: ") + E;
        return false;
    }
    E = R.Action == TEXT("buy") ? TEXT("Asset gekauft; vereinbarte Zahlung genau einmal übertragen.")
                                : TEXT("Bauprojekt angenommen; benötigte Ressourcen und Geld reserviert.");
    return true;
}
void FSimulation::ConstructionHour(int64 H)
{
    for (int32 Index = 0; Index < State.Projects.Num(); ++Index)
    {
        if (State.Projects[Index].Status != TEXT("building") || State.Projects[Index].FinishHour > H)
            continue;
        const FState Backup = State;
        auto &P = State.Projects[Index];
        const auto *B = Find(Scenario.Definitions.Construction, P.DefinitionId);
        auto *A = Find(State.Accounts, InvestmentAccount(State, P.OwnerId));
        A->ReservedCents -= P.CostCents;
        if (!Pay(A->Id, B->ProviderAccountId, P.CostCents,
                 P.TargetId.IsEmpty() ? TEXT("construction") : TEXT("asset_upgrade")))
        {
            State = Backup;
            continue;
        }
        if (!P.TargetId.IsEmpty())
            Find(State.Warehouses, P.TargetId)->TypeId = B->TypeId;
        else if (B->Kind == TEXT("warehouse"))
        {
            FWarehouse W;
            int64 N = 1;
            for (const auto &Existing : State.Warehouses)
                if (Existing.OwnerId == P.OwnerId && Existing.CityId == P.CityId)
                    ++N;
            W.DisplayName = Find(Scenario.Definitions.Places, P.CityId)->Name + TEXT(" · Lager ") + LexToString(N);
            if (!Find(Scenario.Definitions.WarehouseTypes, B->TypeId)->RetailOffers.IsEmpty())
                W.DisplayName = B->Name + TEXT(" · ") + Find(Scenario.Definitions.Places, P.CityId)->Name;
            W.Id = P.AssetId;
            W.TypeId = B->TypeId;
            W.OwnerId = P.OwnerId;
            W.CityId = P.CityId;
            W.CostRecipientAccountId = B->ProviderAccountId;
            State.Warehouses.Add(W);
        }
        else
        {
            FWarehouse W;
            int64 N = 1;
            for (const auto &Existing : State.Warehouses)
                if (Existing.OwnerId == P.OwnerId && Existing.CityId == P.CityId)
                    ++N;
            W.DisplayName =
                Find(Scenario.Definitions.Places, P.CityId)->Name + TEXT(" · Betriebslager ") + LexToString(N);
            W.Id = P.StorageId;
            W.TypeId = B->StorageTypeId;
            W.OwnerId = P.OwnerId;
            W.CityId = P.CityId;
            W.CostRecipientAccountId = B->ProviderAccountId;
            State.Warehouses.Add(W);
            FFacility F;
            F.Id = P.AssetId;
            F.TypeId = B->TypeId;
            F.OwnerId = P.OwnerId;
            F.CityId = P.CityId;
            F.StorageId = P.StorageId;
            F.CostRecipientAccountId = B->ProviderAccountId;
            const auto *T = Find(Scenario.Definitions.FacilityTypes, B->TypeId);
            if (T->ResourceRequirement != TEXT("none"))
            {
                F.ResourceSiteId = P.ResourceSiteId;
                F.ResourceBatchesPerHour = T->CapacityBatchesPerHour;
            }
            State.Facilities.Add(F);
        }
        P.Status = TEXT("complete");
        AccountingConstruction(P);
        InitializeOperatingRules();
        FString Error;
        if (!AuditRuntime(Error))
        {
            State = Backup;
            continue;
        }
        if (P.OwnerId == Session.PlayerCompanyId)
            PlayerEvent(TEXT("investment"), P.AssetId,
                        TEXT("Investition fertiggestellt und bezahlt. Asset steht am Stadthub bereit; neue Betriebe "
                             "benötigen regulär gedeckte Löhne und Betriebskosten."));
    }
}
} // namespace CoISim
