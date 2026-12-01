#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Simulation/SimCore.h"
#include "Simulation/SaveGame.h"
#include "Simulation/Activities.h"
#include "PlayerHUD.generated.h"
class UVerticalBox;class UHorizontalBox;class UTextBlock;class UBorder;class UCanvasPanel;class UScrollBox;class UEditableTextBox;class UComboBoxString;
struct FCoICityDetailState {bool Companies=false,Population=false,OwnFirst=false,NameDescending=false;FString CompanyId,GroupId;};
UCLASS()
class UCoIChoice : public UComboBoxString {GENERATED_BODY() public:UCoIChoice();protected:virtual TSharedRef<SWidget> HandleGenerateWidget(TSharedPtr<FString> Item) const override;};
UCLASS()
class UCoIActionButton : public UButton {
 GENERATED_BODY()
public:
 UCoIActionButton();FString Action;
 UPROPERTY() TObjectPtr<class UCoIPlayerHUD> OwnerHUD;
 UFUNCTION() void Dispatch();
};
UCLASS()
class CONFLICTOFINTEREST_API UCoIPlayerHUD : public UUserWidget {
 GENERATED_BODY()
public:
 UPROPERTY() TObjectPtr<class UCoIMapInterface> MapOwner;
 void Action(const FString& Key);void MapSelection(const FString& Id,const FString& Summary=TEXT(""));bool PointerBlocked(FVector2D Absolute) const;bool OverlayCovered(FVector2D Position,FVector2D Size=FVector2D::ZeroVector) const;bool KeyboardBlocked() const;bool Escape();
 bool IsPauseMenuOpen() const {return !MenuPage.IsEmpty();}
 bool MapObscured() const {return !DialogKind.IsEmpty()||!MenuPage.IsEmpty();}
 double PanelWidth(double Width) const;
 const FString& CurrentView() const {return View;}
protected:
 virtual TSharedRef<SWidget> RebuildWidget() override;
 virtual void NativeConstruct() override;virtual void NativeDestruct() override;virtual void NativeTick(const FGeometry&,float) override;
 virtual FReply NativeOnPreviewKeyDown(const FGeometry&,const FKeyEvent&) override;
 virtual FReply NativeOnMouseButtonDown(const FGeometry&,const FPointerEvent&) override;
 virtual FReply NativeOnMouseWheel(const FGeometry&,const FPointerEvent&) override;
private:
 friend class FActivityWidgets;
 friend class FPurchaseWidgets;friend class FTradeMenuWidgets;friend class FSidePanelFlow;friend class FUIEndToEnd;friend class FMapHUDNavigation;friend class FBankWidgetFlow;friend class FCityDetailWidgets;
 void BuildActivitiesPanel();void RefreshActivities(bool Reorder=false);void LayoutActivities(FVector2D,double,double);void ActivityDetail();bool ActivityAction(const FString&,const FString&);
 bool ActivitiesExpanded=false;FString ActivityFilter,FocusedActivity;TArray<FString> ActivityOrder;TArray<CoISim::FActivityView> ActivityData;
 double ActivityBottom=0.;uint64 ActivityBuildCount=0;
 UPROPERTY() TObjectPtr<UBorder> ActivitiesPanel;
 UPROPERTY() TObjectPtr<UVerticalBox> ActivitiesBody;
 UPROPERTY() TObjectPtr<UVerticalBox> ActivitiesList;
 UPROPERTY() TObjectPtr<UScrollBox> ActivitiesScroll;
 UPROPERTY() TObjectPtr<UTextBlock> ActivitiesEmpty;
 UPROPERTY() TObjectPtr<UCoIActionButton> ActivitiesToggle;
 UPROPERTY() TObjectPtr<UCoIActionButton> ActivitiesFilterButton;
 UPROPERTY() TMap<FString,TObjectPtr<UCoIActionButton>> ActivityButtons;
 UPROPERTY() TMap<FString,TObjectPtr<UTextBlock>> ActivityTitles;
 UPROPERTY() TMap<FString,TObjectPtr<UTextBlock>> ActivityDetails;
 TMap<FString,FCoICityDetailState> CityDetails;
 bool CompactCityDetails=true;
 TArray<FString> TableColumns;
 uint64 TableBuildCount=0;double TableBuildMicros=0,PeakTableBuildMicros=0;
 struct FPanelVisit {FString View,City,Tab,Focus,Header,Activity;bool Region=false;TMap<FString,FString> Filters;float Scroll=0;};
 TArray<FPanelVisit> PanelHistory;
 TMap<FString,float> PanelScroll;
 FString PanelKey;
 bool SwitchingCity=false;
 bool PanelAction(const FString&,const FString&);
 FPanelVisit CapturePanel() const;void RestorePanel(const FPanelVisit&);
 void BuildCityHeading();
 UPROPERTY() TObjectPtr<UEditableTextBox> TradingMinimum;
 UPROPERTY() TObjectPtr<UCoIActionButton> TradingFilterToggle;
 UPROPERTY() TObjectPtr<UTextBlock> TradingFilterSummary;
 FString ActiveTradeCase;
 void OpenPurchase(const FString&);void PurchasePreview();
 void BuildTrading();void RefreshTrading();bool TradingAction(const FString&,const FString&);
 void TradingFilterChanged();

 void CityCompanies(const CoISim::FCityView&);void CityHouseholds(const CoISim::FCityView&);
 bool CityDetailAction(const FString&,const FString&);
 void CityDataRow(const TArray<FString>&,const TArray<float>&,const FString& Action=TEXT(""),bool Header=false,bool Own=false,bool Selected=false);
 void BankInfo();void OpenLoan(const FString& LoanId=TEXT(""));bool ReadLoanForm(FString&);CoISim::FLoanRequest LoanDraft;
 void BuildMapPanels();void RefreshMapPanels();
 bool AnalysisExpanded=false,DisplayExpanded=false;
 UPROPERTY() TObjectPtr<UBorder> DisplayOptions;
 UPROPERTY() TObjectPtr<UBorder> ScenarioHint;
 UPROPERTY() TObjectPtr<UVerticalBox> AnalysisBody;
 UPROPERTY() TObjectPtr<UVerticalBox> DisplayBody;
 UPROPERTY() TObjectPtr<UCoIActionButton> AnalysisToggle;
 UPROPERTY() TObjectPtr<UCoIActionButton> DisplayToggle;
 UPROPERTY() TObjectPtr<UCoIActionButton> CityOpenButton;
 UPROPERTY() TObjectPtr<UCoIActionButton> MarketOpenButton;
 UPROPERTY() TObjectPtr<UCoIActionButton> StoreOpenButton;
 UPROPERTY() TObjectPtr<UCoIActionButton> PlanButton;
 void BuildCompanyHeader();void LayoutCompanyHeader(double Width);void RefreshCompanyHeader();void CompanyDetail();
 void OpenPauseMenu();void RefreshPauseMenu();void ClosePauseMenu(bool Resume);bool HeaderAction(const FString&,const FString&);
 UPROPERTY() TObjectPtr<UCanvasPanel> HeaderCanvas;
 UPROPERTY() TObjectPtr<UScrollBox> IdentityScroll;
 UPROPERTY() TObjectPtr<UHorizontalBox> HeaderMetrics;
 UPROPERTY() TObjectPtr<UVerticalBox> TimeControls;
 UPROPERTY() TObjectPtr<UCoIActionButton> IdentityButton;
 UPROPERTY() TObjectPtr<UTextBlock> CompanyName;
 UPROPERTY() TArray<TObjectPtr<UCoIActionButton>> MetricButtons;
 UPROPERTY() TArray<TObjectPtr<UTextBlock>> MetricValues;
 UPROPERTY() TArray<TObjectPtr<UCoIActionButton>> SpeedButtons;
 UPROPERTY() TObjectPtr<UBorder> MenuShade;
 UPROPERTY() TObjectPtr<UBorder> MenuPanel;
 UPROPERTY() TObjectPtr<UCoIActionButton> MenuButton;
 FString HeaderDetail=TEXT("cash"),MenuPage;
 bool MenuResume=false,ReturnToPause=false;
 UPROPERTY() TObjectPtr<class UCoISimulationSubsystem> Sim;
 UPROPERTY() TObjectPtr<UCanvasPanel> Root;
 UPROPERTY() TObjectPtr<UBorder> MapControls;UPROPERTY() TObjectPtr<UBorder> MapLegend;
 UPROPERTY() TObjectPtr<UTextBlock> LegendText;UPROPERTY() TObjectPtr<UTextBlock> MetricDetails;
 UPROPERTY() TArray<TObjectPtr<UBorder>> LegendColors;
 void RefreshMap();void AccountingReport();void CostInfo(class UPanelWidget*,const FString& StoreId,const FString& GoodId,int64 Markup);
 UPROPERTY() TObjectPtr<UBorder> Top;UPROPERTY() TObjectPtr<UBorder> Nav;UPROPERTY() TObjectPtr<UBorder> Work;UPROPERTY() TObjectPtr<UBorder> SelectionPanel;UPROPERTY() TObjectPtr<UBorder> Notices;UPROPERTY() TObjectPtr<UBorder> Debug;UPROPERTY() TObjectPtr<UBorder> ModalShade;UPROPERTY() TObjectPtr<UBorder> Dialog;
 UPROPERTY() TObjectPtr<UTextBlock> ClockText;UPROPERTY() TObjectPtr<UTextBlock> SelectionText;UPROPERTY() TObjectPtr<UTextBlock> NoticeText;UPROPERTY() TObjectPtr<UTextBlock> DebugText;UPROPERTY() TObjectPtr<UTextBlock> WorkTitle;UPROPERTY() TObjectPtr<UTextBlock> FormPreview;UPROPERTY() TObjectPtr<UTextBlock> FormState;
 UPROPERTY() TObjectPtr<UCoIActionButton> RouteOpenButton;
 UPROPERTY() TObjectPtr<UCoIActionButton> PauseButton;UPROPERTY() TObjectPtr<UCoIActionButton> ConfirmButton;
 UPROPERTY() TObjectPtr<UVerticalBox> WorkBox;UPROPERTY() TObjectPtr<UVerticalBox> Body;UPROPERTY() TObjectPtr<UVerticalBox> Form;UPROPERTY() TObjectPtr<UScrollBox> WorkScroll;
 UPROPERTY() TMap<FString,TObjectPtr<UComboBoxString>> Choices;
 UPROPERTY() TMap<FString,TObjectPtr<UEditableTextBox>> Fields;
 UPROPERTY() TArray<TObjectPtr<UCoIActionButton>> NavButtons;
 TMap<FString,TMap<FString,FString>> ChoiceValues;TMap<FString,FString> Selected;
 TArray<CoISim::FSaveSlotInfo> SaveSlots;
 FString CityContext,LastCityContext,CityTab=TEXT("Übersicht");bool EntireRegion=false;
 void OpenCity(const FString&);void RefreshCity();
 FDelegateHandle Changed;FString FocusedObject,SelectionSummary;FString View,SelectionId,DialogKind,ContextId,LastStatus;bool Updating=false,SelectionCollapsed=false;
 uint64 SeenGeneration=0,SeenVersion=MAX_uint64,QuoteVersion=0;int64 Token=0,PendingTicket=0;uint64 QuoteGeneration=0;int64 QuoteHour=0;
 CoISim::FDeliveryRequest DeliveryDraft;void OpenDelivery(const FString&);void OpenDeliveryStop(const FString&);bool ReadDeliveryForm(FString&);void RefreshDeliveries();void RefreshSiteReports();
 CoISim::FOperatingRule OperatingDraft;void OpenOperating(const FString&);bool ReadOperatingForm(FString&);void OperatingInfo(const FString&);
 CoISim::FInvestmentRequest InvestmentDraft;void OpenInvestment(const FString&,const FString&,const FString&);
 CoISim::FCommand Draft;bool ValidDraft=false;
 void Refresh();void BuildView(const FString& NewView);void RefreshTable();void RefreshSelection();void OpenTrade(bool Buy,const FString& Id=TEXT(""));void OpenTransport(const FString& Stock=TEXT(""),bool Empty=false,const FString& Target=TEXT(""));void OpenCancel(const FString& Id,bool Transport);void OpenDialog(const FString& Title);void Preview();void Confirm();void CloseDialog();
 void Metric(class UPanelWidget* Parent,const CoISim::FDisplayMetric& Value);
 void Empty(class UPanelWidget* Parent,const FString& Message,const FString& Tip=TEXT(""));
 UTextBlock* Text(class UPanelWidget* Parent,const FString& Value,int32 Size=13,bool Gold=false);
 UCoIActionButton* Button(class UPanelWidget* Parent,const FString& Caption,const FString& Key,bool Accent=false,const FString& Tip=TEXT(""));
 UHorizontalBox* Row(class UPanelWidget* Parent);
 UBorder* Surface(const FVector2D& Pos,const FVector2D& Size);
 UComboBoxString* Choice(class UPanelWidget* Parent,const FString& Key,const FString& Label,const TArray<TPair<FString,FString>>& Options,const FString& Default=TEXT(""));
 void Field(class UPanelWidget* Parent,const FString& Key,const FString& Label,const FString& Value);
 void Cells(UVerticalBox* Box,const TArray<FString>& Values,const TArray<float>& Weights,bool Header=false,const FString& Caption=TEXT(""),const FString& Key=TEXT(""),const FString& Caption2=TEXT(""),const FString& Key2=TEXT(""));
 bool ReadPositive(const FString& Key,int64& Value,bool AllowZero=false) const;
 FString Id(const FString& Key) const;FString City(const FString&) const;FString Good(const FString&) const;FString Store(const FString&) const;FString Status(const FString&) const;FString Time(int64 Hour) const;
 UFUNCTION() void ChoiceChanged(FString Value,ESelectInfo::Type Type);
 UFUNCTION() void InputChanged(const FText& Value);
};
