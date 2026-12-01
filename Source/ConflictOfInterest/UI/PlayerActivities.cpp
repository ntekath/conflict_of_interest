#include "PlayerHUD.h"
#include "UITheme.h"
#include "Simulation/SimulationSubsystem.h"
#include "Simulation/SimArchive.h"
#include "MapInterface.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/HorizontalBox.h"
using namespace CoISim;
namespace
{
void ActivityCaption(UCoIActionButton *B, const FString &S)
{
    if (B)
        CastChecked<UTextBlock>(B->GetContent())->SetText(FText::FromString(S));
}
FString ActivityDescription(const FActivityView &R, const FPlayerView &P, bool Compact = false)
{
    const auto Short=[](const FString& T,int32 N){return T.Len()>N?T.Left(N)+TEXT("…"):T;};
    FString S = R.Status + TEXT("\n") + (Compact?Short(R.Detail,110):R.Detail);
    if (R.Progress >= 0)
        S += TEXT("\nZeitplan: ") + Display::Percent(R.Progress) +
             (R.Completed || Compact ? TEXT("") : TEXT(" · noch nicht abgeschlossen"));
    if (R.DueHour >= 0)
        S += TEXT("\n") + R.DueLabel + Display::Time(P.StartDate, R.DueHour);
    else if (!R.Completed)
        S += TEXT("\nTermin offen – Planung erforderlich");
    return S + (!Compact || R.Attention ? TEXT("\n")+(Compact?Short(R.ActionHint,90):R.ActionHint) : FString());
}
} // namespace
void UCoIPlayerHUD::BuildActivitiesPanel()
{
    ActivitiesPanel = Surface({950, 214}, {314, 48});
    ActivitiesPanel->SetPadding(FMargin(8, 4));
    auto *Box = WidgetTree->ConstructWidget<UVerticalBox>();
    ActivitiesPanel->SetContent(Box);
    ActivitiesToggle = Button(Box, TEXT("Aktivitäten +"), TEXT("activitiesToggle"));
    ActivitiesBody = WidgetTree->ConstructWidget<UVerticalBox>();
    Box->AddChildToVerticalBox(ActivitiesBody)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    ActivitiesFilterButton = Button(ActivitiesBody, TEXT("Alle Kategorien"), TEXT("activitiesFilter"));
    auto *Actions = Row(ActivitiesBody);
    Button(Actions, TEXT("Neu ordnen"), TEXT("activitiesSort"), false,
           TEXT("Handlungsbedarf zuerst, danach Fälligkeit und ID. Zeilen springen während der Bedienung nicht "
                "automatisch."));
    Button(Actions, TEXT("Verlauf"), TEXT("view|Meldungen"));
    ActivitiesScroll = WidgetTree->ConstructWidget<UScrollBox>();
    ActivitiesScroll->SetScrollbarThickness(FVector2D(CoITheme::ScrollbarWidth, CoITheme::ScrollbarWidth));
    ActivitiesBody->AddChildToVerticalBox(ActivitiesScroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    ActivitiesList = WidgetTree->ConstructWidget<UVerticalBox>();
    ActivitiesScroll->AddChild(ActivitiesList);
    ActivitiesEmpty = Text(ActivitiesBody, TEXT("Keine laufenden Vorhaben in dieser Kategorie."), 11);
    ActivitiesBody->SetVisibility(ESlateVisibility::Collapsed);
}
void UCoIPlayerHUD::LayoutActivities(FVector2D Size, double ContentY, double Footer)
{
    const bool Compact = Size.X < 1600.;
    const double Width = FMath::Min(Compact ? 306. : 350., Size.X - 32.);
    const double Height = ActivitiesExpanded
                              ? FMath::Min(Compact ? 330. : 520.,
                                           FMath::Max(180., (Size.Y - ContentY - Footer - 20.) * (Compact ? .64 : .70)))
                              : 48.;
    if (auto *S = Cast<UCanvasPanelSlot>(ActivitiesPanel->Slot))
    {
        S->SetPosition({Size.X - Width - 16., ContentY});
        S->SetSize({Width, Height});
    }
    ActivityBottom = ContentY + Height;
}
void UCoIPlayerHUD::RefreshActivities(bool Reorder)
{
    if (!Sim || !Sim->IsReady() || !ActivitiesList)
        return;
    ActivityData = PlayerActivities(Sim->GetSnapshot().Player);
    ActivitiesToggle->SetToolTipText(FText::FromString(TEXT("Eigene Aktivitäten ein-/ausklappen; keine neue Buchung.")));
    ActivityCaption(ActivitiesToggle, TEXT("Aktivitäten · ") + FString::FromInt(ActivityData.Num()) +
                                          (ActivitiesExpanded ? TEXT(" −") : TEXT(" +")));
    ActivitiesBody->SetVisibility(ActivitiesExpanded ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    ActivityCaption(ActivitiesFilterButton, ActivityFilter.IsEmpty()              ? TEXT("Kategorie: Alle")
                                            : ActivityFilter == TEXT("attention") ? TEXT("Nur Handlungsbedarf")
                                                                                  : ActivityCategory(ActivityFilter));
    if (!ActivitiesExpanded)
        return;
    if (Reorder)
    {
        ActivityOrder.Reset();
        ActivityButtons.Reset();
        ActivityTitles.Reset();
        ActivityDetails.Reset();
        ActivitiesList->ClearChildren();
        ActivitiesScroll->SetScrollOffset(0);
    }
    TSet<FString> Current;
    for (const auto &R : ActivityData)
    {
        Current.Add(R.Id);
        if (!ActivityButtons.Contains(R.Id))
        {
            ++ActivityBuildCount;
            ActivityOrder.Add(R.Id);
            auto *B = Button(ActivitiesList, TEXT(""), TEXT("activityOpen|") + R.Id, R.Attention);
            ActivityButtons.Add(R.Id, B);
            auto *Contents = WidgetTree->ConstructWidget<UVerticalBox>();
            B->SetContent(Contents);
            ActivityTitles.Add(R.Id, Text(Contents, R.Title, 12, true));
            ActivityDetails.Add(R.Id, Text(Contents, TEXT(""), 11));
        }
        ActivityTitles[R.Id]->SetText(FText::FromString((R.Attention ? FString(TEXT("! ")) : FString()) + R.Title +
                                                        TEXT(" · ") + ActivityCategory(R.Kind)));
        ActivityDetails[R.Id]->SetText(FText::FromString(ActivityDescription(R, Sim->GetSnapshot().Player,true)));
        ActivityButtons[R.Id]->SetToolTipText(
            FText::FromString(R.ActionHint + TEXT(" · Details öffnen; es wird kein Auftrag gesendet.")));
    }
    for (int32 I = ActivityOrder.Num() - 1; I >= 0; --I)
        if (!Current.Contains(ActivityOrder[I]))
        {
            const auto Id = ActivityOrder[I];
            ActivityButtons[Id]->RemoveFromParent();
            ActivityButtons.Remove(Id);
            ActivityTitles.Remove(Id);
            ActivityDetails.Remove(Id);
            ActivityOrder.RemoveAt(I);
        }
    int32 Shown = 0;
    for (const auto &R : ActivityData)
    {
        const bool Show =
            ActivityFilter.IsEmpty() || (ActivityFilter == TEXT("attention") ? R.Attention : R.Kind == ActivityFilter);
        ActivityButtons[R.Id]->SetVisibility(Show ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        Shown += Show;
    }
    ActivitiesEmpty->SetVisibility(Shown ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
}
bool UCoIPlayerHUD::ActivityAction(const FString &Verb, const FString &Arg)
{
    if (Verb == TEXT("activitiesToggle"))
    {
        ActivitiesExpanded = !ActivitiesExpanded;
        RefreshActivities(ActivitiesExpanded);
        RefreshSelection();
        return true;
    }
    if (Verb == TEXT("activitiesSort"))
    {
        RefreshActivities(true);
        return true;
    }
    if (Verb == TEXT("activitiesFilter"))
    {
        const TArray<FString> Filters = {TEXT(""), TEXT("attention"), TEXT("build"), TEXT("trade"), TEXT("transport")};
        ActivityFilter = Filters[(Filters.IndexOfByKey(ActivityFilter) + 1) % Filters.Num()];
        RefreshActivities(true);
        return true;
    }
    if (Verb != TEXT("activityOpen") && Verb != TEXT("activityRelated"))
        return false;
    if (!Sim)
        return true;
    const auto Rows = PlayerActivities(Sim->GetSnapshot().Player, true);
    const auto *R = Find(Rows, Verb == TEXT("activityOpen") ? Arg : FocusedActivity);
    if (!R)
    {
        LastStatus = TEXT("Dieses Vorhaben ist nicht mehr verfügbar. Aktivitäten oder Verlauf prüfen.");
        Refresh();
        return true;
    }
    FocusedActivity = R->Id;
    if (Verb == TEXT("activityRelated"))
    {
        CityContext.Empty();
        FocusedObject = R->ObjectId;
        if (R->ObjectKind == TEXT("business") || R->ObjectKind == TEXT("order"))
        {
            Selected.Add(TEXT("trade.tab"), TEXT("running"));
            Selected.Add(TEXT("region"), TEXT(""));
            Selected.Add(TEXT("good"), TEXT(""));
            Selected.Add(TEXT("place"), TEXT(""));
            BuildView(TEXT("Märkte"));
        }
        else if (R->ObjectKind == TEXT("shipment"))
            BuildView(TEXT("Transporte"));
        else if (R->ObjectKind == TEXT("delivery"))
            BuildView(TEXT("Lieferregeln"));
        else
        {
            OpenCity(R->CityId);
            CityTab = TEXT("Investitionen");
            BuildView(TEXT("Stadt"));
        }
        return true;
    }
    CityContext.Empty();
    FocusedObject.Empty();
    BuildView(TEXT("Aktivität"));
    SwitchingCity = true;
    if (MapOwner && !R->CityId.IsEmpty())
        MapOwner->FocusObject(R->CityId, R->CityId);
    else
        MapSelection(R->CityId);
    SwitchingCity = false;
    return true;
}
void UCoIPlayerHUD::ActivityDetail()
{
    const auto Rows = PlayerActivities(Sim->GetSnapshot().Player, true);
    const auto *R = Find(Rows, FocusedActivity);
    if (!R)
    {
        Empty(Body, TEXT("Vorhaben nicht mehr im begrenzten Verlauf vorhanden."));
        return;
    }
    Text(Body, R->Title, 17, true);
    Text(Body, ActivityCategory(R->Kind), 12, true);
    Text(Body, ActivityDescription(*R, Sim->GetSnapshot().Player), 13);
    if (R->ObjectKind == TEXT("project"))
        Text(Body,
             TEXT("Geld und benötigte Ressourcen wurden vom bestehenden Baudienst reserviert. Diese Ansicht ändert "
                  "keinen Auftrag."),
             11);
    Button(Body,
           R->ObjectKind == TEXT("project") ? TEXT("Bau und Standort öffnen")
           : R->ObjectKind == TEXT("business") || R->ObjectKind == TEXT("order")
               ? TEXT("Handelsvorgang öffnen")
               : TEXT("Transport / Lieferregel öffnen"),
           TEXT("activityRelated"), true);
    Text(Body,
         TEXT("Lesende Übersicht · erledigte Einträge nach 6 Spielstunden nur noch im bestehenden Verlauf. Unabgeholte "
              "Käufe bleiben sichtbar."),
         11);
}
