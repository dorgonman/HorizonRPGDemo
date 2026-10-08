#include "Commandlet/HorizonGridWeightUIAssetsCommandlet.h"

#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Hash/Blake3.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

DEFINE_LOG_CATEGORY_STATIC(LogGridWeightUIAssets, Log, All);

namespace
{
const TCHAR* const WidgetPackages[] = {
    TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryPanel_GridBased"),
    TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryView_GridBased"),
    TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryMenu_GridBased_Backpack")
};
const TCHAR* const PlayerStatePackage =
    TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_PlayerState");
const FName LayoutName(TEXT("VerticalBox_WeightLayout"));
const FName FooterNames[] = { TEXT("TextBlock_WeightSummary"), TEXT("TextBlock_OperationFeedback") };
const FName StyleProperties[] = { TEXT("Font"), TEXT("ColorAndOpacity"), TEXT("ShadowOffset"),
    TEXT("ShadowColorAndOpacity"), TEXT("Justification"), TEXT("Margin"), TEXT("AutoWrapText"),
    TEXT("WrapTextAt"), TEXT("WrappingPolicy"), TEXT("LineHeightPercentage"),
    TEXT("ApplyLineHeightToBottomLine"), TEXT("ShapedTextOptions") };

bool Check(bool bCondition, const TCHAR* Message)
{
    if (!bCondition) { UE_LOG(LogGridWeightUIAssets, Error, TEXT("%s"), Message); }
    return bCondition;
}

FString Safe(FString Value)
{
    Value = Value.Left(256);
    for (TCHAR& Character : Value)
    { if (Character < 32 || Character == 127 || Character == TEXT('|')) { Character = TEXT('_'); } }
    return Value;
}

FString ObjectPath(const TCHAR* Package)
{
    return FString(Package) + TEXT(".") + FPackageName::GetLongPackageAssetName(Package);
}

bool ReadFingerprint(const FString& Filename, FString& Fingerprint)
{
    TArray<uint8> Bytes;
    if (!Check(FFileHelper::LoadFileToArray(Bytes, *Filename), TEXT("Cannot read the existing panel file")))
    { return false; }
    Fingerprint = LexToString(FBlake3::HashBuffer(Bytes.GetData(), Bytes.Num()));
    return true;
}

bool CompareFile(const FString& Filename, const FString& Expected)
{
    FString Current;
    return ReadFingerprint(Filename, Current) &&
        Check(Current.Equals(Expected, ESearchCase::IgnoreCase), TEXT("Panel file changed; refusing Apply/save"));
}

void AuditGridDefaults(const UHorizonInventoryGridBasedManagerComponent* Grid, const TCHAR* Source)
{
    const auto& Policy = Grid->GetInventoryWeightPolicy();
    UE_LOG(LogGridWeightUIAssets, Display,
        TEXT("GRID_UI_DEFAULTS|Source=%s|Component=%s|Enabled=%d|HasLimit=%d|MaxUnits=%lld")
        TEXT("|Equipped=%d|Shell=%d|Contents=%d|Seeds=%d|LoggedSeeds=%d"),
        Source, *Safe(Grid->GetName()), Policy.bEnabled, Policy.bHasLimit, Policy.MaxWeightUnits,
        int32(Policy.EquippedWeightPolicy), Policy.bCountContainerShell, Policy.bCountContainerContents,
        Grid->DefaultGameItemDatas.Num(), FMath::Min(Grid->DefaultGameItemDatas.Num(), 64));
    for (int32 Index = 0; Index < FMath::Min(Grid->DefaultGameItemDatas.Num(), 64); ++Index)
    {
        const auto& Definition = Grid->DefaultGameItemDatas[Index].ItemDefinition;
        UE_LOG(LogGridWeightUIAssets, Display,
            TEXT("GRID_UI_SEED_ID|Index=%d|Registry=%s|Item=%s|Table=%s|Row=%s"), Index,
            *Safe(Definition.RegistryId.RegistryType.ToString()), *Safe(Definition.RegistryId.ItemName.ToString()),
            *Safe(GetPathNameSafe(Definition.GameItemDataTableRowHandle.DataTable)),
            *Safe(Definition.GameItemDataTableRowHandle.RowName.ToString()));
    }
}

void AuditPlayerState()
{
    TStrongObjectPtr<UBlueprint> Blueprint(LoadObject<UBlueprint>(nullptr, *ObjectPath(PlayerStatePackage)));
    UBlueprintGeneratedClass* Class = Blueprint.IsValid() && Blueprint->GetPathName() == ObjectPath(PlayerStatePackage)
        ? Cast<UBlueprintGeneratedClass>(Blueprint->GeneratedClass) : nullptr;
    int32 Count = 0;
    if (Class)
    {
        if (const AActor* Defaults = Cast<AActor>(Class->GetDefaultObject()))
        {
            TArray<UHorizonInventoryGridBasedManagerComponent*> Components;
            Defaults->GetComponents(Components);
            for (const auto* Component : Components) { AuditGridDefaults(Component, TEXT("NativeCDO")); ++Count; }
        }
        for (UClass* Parent = Class; Parent; Parent = Parent->GetSuperClass())
        {
            const UBlueprint* ParentBlueprint = Cast<UBlueprint>(Parent->ClassGeneratedBy);
            if (!ParentBlueprint || !ParentBlueprint->SimpleConstructionScript) { continue; }
            for (const USCS_Node* Node : ParentBlueprint->SimpleConstructionScript->GetAllNodes())
            {
                const auto* Grid = Cast<UHorizonInventoryGridBasedManagerComponent>(
                    Node->GetActualComponentTemplate(Class));
                if (Grid) { AuditGridDefaults(Grid, TEXT("SCSTemplate")); ++Count; }
            }
        }
    }
    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_PLAYERSTATE|GridTemplates=%d|Available=%d"), Count, !!Class);
}

bool SameStyle(const UTextBlock* Text, const UTextBlock* Source)
{
    for (FName Name : StyleProperties)
    {
        const FProperty* Property = FindFProperty<FProperty>(UTextBlock::StaticClass(), Name);
        if (!Property || !Property->Identical_InContainer(Text, Source)) { return false; }
    }
    return true;
}

bool OriginalOverlay(UOverlay* Overlay, UWidgetTree* Tree)
{
    UOverlay* Content = Overlay && Overlay->GetClass() == UOverlay::StaticClass() &&
        Overlay->GetName() == TEXT("Overlay_43") && Overlay->GetChildrenCount() == 1
        ? Cast<UOverlay>(Overlay->GetChildAt(0)) : nullptr;
    return Content && Content->GetClass() == UOverlay::StaticClass() &&
        Content == Tree->FindWidget(TEXT("Overlay_Content")) && Content->GetChildrenCount() == 2 &&
        Content->GetChildAt(0) && Content->GetChildAt(1) &&
        Content->GetChildAt(0) == Tree->FindWidget(TEXT("UniformGridPanel_Slot")) &&
        Content->GetChildAt(1) == Tree->FindWidget(TEXT("Overlay_Item")) &&
        Content->GetChildAt(0)->GetClass() == UUniformGridPanel::StaticClass() &&
        Content->GetChildAt(1)->GetClass() == UOverlay::StaticClass();
}

bool AuthoredLayout(UWidgetTree* Tree, const UTextBlock* Style)
{
    const UVerticalBox* Layout = Cast<UVerticalBox>(Tree->RootWidget);
    if (!Layout || Layout->GetClass() != UVerticalBox::StaticClass() || Layout->GetFName() != LayoutName ||
        Layout->GetChildrenCount() != 3 || !OriginalOverlay(Cast<UOverlay>(Layout->GetChildAt(0)), Tree))
    { return false; }
    TArray<UWidget*> Widgets;
    Tree->GetAllWidgets(Widgets);
    if (Widgets.Num() != 7) { return false; }
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const UWidget* Child = Layout->GetChildAt(Index);
        const UVerticalBoxSlot* Slot = Cast<UVerticalBoxSlot>(Child->Slot);
        if (!Slot || Slot->GetSize().SizeRule != (Index == 0 ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic) ||
            Slot->GetPadding() != FMargin(0) || Slot->GetHorizontalAlignment() != HAlign_Fill ||
            Slot->GetVerticalAlignment() != VAlign_Fill) { return false; }
        if (Index == 0 && Slot->GetSize().Value != 1.0f) { return false; }
        if (Index > 0)
        {
            const UTextBlock* Text = Cast<UTextBlock>(Child);
            if (!Text || Text->GetClass() != UTextBlock::StaticClass() || Text->GetFName() != FooterNames[Index - 1] ||
                !Text->bIsVariable || !Text->GetText().IsEmpty() || !SameStyle(Text, Style) ||
                Text->GetVisibility() != ESlateVisibility::HitTestInvisible) { return false; }
        }
    }
    return true;
}
}

UHorizonGridWeightUIAssetsCommandlet::UHorizonGridWeightUIAssetsCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UHorizonGridWeightUIAssetsCommandlet::Main(const FString& Params)
{
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    FString Expected;
    FParse::Value(*Params, TEXT("ExpectedFileBlake3="), Expected);
    if (bApply && !Check(Expected.Len() == 64, TEXT("Apply requires -ExpectedFileBlake3=<64 hex digits>")))
    { return 1; }
    for (TCHAR Character : Expected)
    { if (!Check(FChar::IsHexDigit(Character), TEXT("ExpectedFileBlake3 is not hexadecimal"))) { return 1; } }
    const FString Filename = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(
        WidgetPackages[0], FPackageName::GetAssetPackageExtension()));
    if (!Check(FPaths::IsUnderDirectory(Filename, FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())),
        TEXT("Fixed panel path is outside project Content"))) { return 1; }
    FString Fingerprint;
    if (!ReadFingerprint(Filename, Fingerprint) || (bApply && !CompareFile(Filename, Expected))) { return 1; }
    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_FILE|Package=%s|Blake3=%s"), WidgetPackages[0], *Fingerprint);
    TStrongObjectPtr<UWidgetBlueprint> Assets[3];
    for (int32 Index = 0; Index < 3; ++Index)
    {
        Assets[Index].Reset(LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath(WidgetPackages[Index])));
        if (!Check(Assets[Index].IsValid() && Assets[Index]->GetPathName() == ObjectPath(WidgetPackages[Index]) &&
            Assets[Index]->WidgetTree, TEXT("Missing, redirected or invalid fixed widget Blueprint"))) { return 1; }
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_ASSET|Index=%d|Package=%s|ParentClass=%s"),
            Index, WidgetPackages[Index], *Safe(GetPathNameSafe(Assets[Index]->ParentClass)));
        Assets[Index]->WidgetTree->ForEachWidget([Index](UWidget* Widget)
        {
            UE_LOG(LogGridWeightUIAssets, Display,
                TEXT("GRID_UI_TREE|Asset=%d|Class=%s|Name=%s|Parent=%s|Slot=%s|SlotClass=%s"),
                Index, *Safe(Widget->GetClass()->GetPathName()), *Safe(Widget->GetName()),
                *Safe(GetNameSafe(Widget->GetParent())), *Safe(GetNameSafe(Widget->Slot.Get())),
                *Safe(GetPathNameSafe(Widget->Slot ? Widget->Slot->GetClass() : nullptr)));
        });
    }
    UTextBlock* Style = Cast<UTextBlock>(Assets[1]->WidgetTree->FindWidget(TEXT("TextBlock_GridSizeInfo")));
    if (!Check(Style != nullptr, TEXT("View TextBlock_GridSizeInfo style source is missing"))) { return 1; }
    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_FONT|Object=%s|Typeface=%s|Size=%g|Outline=%d"),
        *Safe(GetPathNameSafe(Style->GetFont().FontObject)), *Safe(Style->GetFont().TypefaceFontName.ToString()),
        Style->GetFontSize(), Style->GetFont().OutlineSettings.OutlineSize);
    for (FName Name : StyleProperties)
    {
        const FProperty* Property = FindFProperty<FProperty>(UTextBlock::StaticClass(), Name);
        if (!Check(Property != nullptr, TEXT("Required TextBlock style property is unavailable"))) { return 1; }
        FString Value;
        Property->ExportText_InContainer(0, Value, Style, nullptr, Style, PPF_None);
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_STYLE|Property=%s|Value=%s"),
            *Name.ToString(), *Safe(Value));
    }
    AuditPlayerState();
    UWidgetBlueprint* Panel = Assets[0].Get();
    UWidgetTree* Tree = Panel->WidgetTree;
    const bool bAuthored = AuthoredLayout(Tree, Style);
    if (!bApply || bAuthored)
    {
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_AUDIT|Authored=%d|Writes=0"), bAuthored);
        return 0;
    }
    TArray<UWidget*> Widgets;
    Tree->GetAllWidgets(Widgets);
    if (!Check(!Panel->GetOutermost()->IsDirty() && Widgets.Num() == 4 &&
        OriginalOverlay(Cast<UOverlay>(Tree->RootWidget), Tree) && !Tree->RootWidget->GetParent() &&
        !FindObject<UWidget>(Tree, *LayoutName.ToString()) &&
        !FindObject<UWidget>(Tree, *FooterNames[0].ToString()) &&
        !FindObject<UWidget>(Tree, *FooterNames[1].ToString()),
        TEXT("Unexpected/dirty panel layout or existing footer; refusing mutation"))) { return 1; }
    if (!CompareFile(Filename, Expected)) { return 1; }
    Panel->Modify();
    Tree->Modify();
    UWidget* Overlay = Tree->RootWidget;
    UVerticalBox* Layout = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), LayoutName);
    Tree->RootWidget = Layout;
    Layout->AddChildToVerticalBox(Overlay)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    for (FName Name : FooterNames)
    {
        UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
        for (FName PropertyName : StyleProperties)
        {
            const FProperty* Property = FindFProperty<FProperty>(UTextBlock::StaticClass(), PropertyName);
            Property->CopyCompleteValue_InContainer(Text, Style);
        }
        Text->bIsVariable = true;
        Text->SetText(FText::GetEmpty());
        Text->SetVisibility(ESlateVisibility::HitTestInvisible);
        Layout->AddChildToVerticalBox(Text)->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Panel);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Panel,
        EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    if (!Check(!Results.NumErrors && Panel->Status != BS_Error && Panel->GeneratedClass && AuthoredLayout(Tree, Style),
        TEXT("Panel compile/layout validation failed; no package saved")) || !CompareFile(Filename, Expected))
    { return 1; }
    FSavePackageArgs SaveArgs;
    SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
    SaveArgs.SaveFlags = SAVE_NoError;
    if (!Check(UPackage::SavePackage(Panel->GetOutermost(), Panel, *Filename, SaveArgs),
        TEXT("Fixed panel package save failed; inspect retained files"))) { return 1; }
    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_SAVED|Package=%s|Writes=1|Run a fresh read-only audit"),
        WidgetPackages[0]);
    return 0;
}
