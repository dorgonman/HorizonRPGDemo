#include "Commandlet/HorizonGridWeightUIAssetsCommandlet.h"

#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"
#include "Containers/StringConv.h"
#include "GameFramework/GameStateBase.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "HorizonInventoryItemInstance.h"
#include "UObject/UObjectHash.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableGet.h"
#include "Kismet/KismetSystemLibrary.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_Event.h"
#include "Components/PrimitiveComponent.h"
#include "Components/Overlay.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/CompositeDataTable.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Hash/Blake3.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Logging/TokenizedMessage.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/EnumProperty.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "Widget/HorizonInventoryGridBasedPanelWidget.h"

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
const TCHAR* const DefaultsPackages[] = {
    PlayerStatePackage,
    TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/DT_ConsumeItem_Potion"),
    TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/DT_EquipItem_Weapon_Bow"),
    TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/DT_EquipItem_Weapon_Melee"),
    TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/DTC_GameItem")
};
const TCHAR* const DefaultsFingerprintKeys[] = { TEXT("ExpectedPlayerStateBlake3"), TEXT("ExpectedPotionTableBlake3"),
    TEXT("ExpectedBowTableBlake3"), TEXT("ExpectedMeleeTableBlake3"), TEXT("ExpectedCompositeTableBlake3") };
const TCHAR* const DefaultRowSchema = TEXT("/Script/HorizonRPGDemo.HorizonRPGDemoGameItemTableRow");
const FName DefaultRowNames[] = { TEXT("HealingPotion01"), TEXT("Arrow_Wooden_Fire"), TEXT("Blade_BlackKnight") };
const int64 DefaultMassUnits[] = { 1000000, 250000, 2000000 };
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
    if (!Check(FFileHelper::LoadFileToArray(Bytes, *Filename), TEXT("Cannot read the fixed existing asset file")))
    { return false; }
    Fingerprint = LexToString(FBlake3::HashBuffer(Bytes.GetData(), Bytes.Num()));
    return true;
}

bool CompareFile(const FString& Filename, const FString& Expected)
{
    FString Current;
    return ReadFingerprint(Filename, Current) &&
        Check(Current.Equals(Expected, ESearchCase::IgnoreCase), TEXT("Fixed asset file changed; refusing Apply/save"));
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

const FHorizonInventoryWeightTableRowFragment* InspectWeight(
    const FHorizonGameItemTableRow& Row, int32& Count, bool& bUnexpected)
{
    const FHorizonInventoryWeightTableRowFragment* Weight = nullptr;
    Count = 0;
    bUnexpected = false;
    auto Inspect = [&](const FInstancedStruct& Fragment, bool bInventory)
    {
        const UScriptStruct* Type = Fragment.GetScriptStruct();
        if (Type && Type->IsChildOf(FHorizonInventoryWeightTableRowFragment::StaticStruct()))
        {
            ++Count;
            Weight = Fragment.GetPtr<FHorizonInventoryWeightTableRowFragment>();
            bUnexpected |= !bInventory || Type != FHorizonInventoryWeightTableRowFragment::StaticStruct() || !Weight;
        }
    };
    Inspect(Row.InventoryDataFragment, true);
    for (const auto& Fragment : Row.InventoryDataFragments) { Inspect(Fragment, true); }
    Inspect(Row.CustomDataFragment, false);
    for (const auto& Fragment : Row.CustomDataFragments) { Inspect(Fragment, false); }
    return Weight;
}

bool AuditOrApplyDefaults(const FString& Params, bool bApply)
{
    FString Filenames[5], Expected[5];
    for (int32 Index = 0; Index < 5; ++Index)
    {
        Filenames[Index] = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(
            DefaultsPackages[Index], FPackageName::GetAssetPackageExtension()));
        if (!Check(FPaths::IsUnderDirectory(Filenames[Index],
            FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())), TEXT("Fixed defaults path outside Content")))
        { return false; }
        if (bApply)
        {
            FParse::Value(*Params, *(FString(DefaultsFingerprintKeys[Index]) + TEXT("=")), Expected[Index]);
            if (!Check(Expected[Index].Len() == 64, TEXT("ApplyDefaults requires all five expected BLAKE3 values")))
            { return false; }
            for (TCHAR Character : Expected[Index])
            { if (!Check(FChar::IsHexDigit(Character), TEXT("Defaults fingerprint is not hexadecimal"))) { return false; } }
        }
        FString Fingerprint;
        if (!ReadFingerprint(Filenames[Index], Fingerprint) ||
            (bApply && !CompareFile(Filenames[Index], Expected[Index]))) { return false; }
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_DEFAULTS_FILE|Key=%s|Package=%s|Blake3=%s"),
            DefaultsFingerprintKeys[Index], DefaultsPackages[Index], *Fingerprint);
    }
    TStrongObjectPtr<UBlueprint> Blueprint(LoadObject<UBlueprint>(nullptr, *ObjectPath(PlayerStatePackage)));
    TStrongObjectPtr<UDataTable> Tables[4];
    UObject* Objects[5] = { Blueprint.Get(), nullptr, nullptr, nullptr, nullptr };
    const UScriptStruct* RowStruct = FindObject<UScriptStruct>(nullptr, DefaultRowSchema);
    if (!Check(RowStruct && RowStruct->GetPathName() == DefaultRowSchema &&
        RowStruct->IsChildOf(FHorizonGameItemTableRow::StaticStruct()),
        TEXT("Exact registered Demo GameItem row schema is unavailable"))) { return false; }
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Tables[Index].Reset(LoadObject<UDataTable>(nullptr, *ObjectPath(DefaultsPackages[Index + 1])));
        Objects[Index + 1] = Tables[Index].Get();
        UE_LOG(LogGridWeightUIAssets, Display,
            TEXT("GRID_UI_DEFAULTS_TABLE|Package=%s|Class=%s|Schema=%s|ExpectedSchema=%s"), DefaultsPackages[Index + 1],
            *Safe(GetPathNameSafe(Tables[Index].IsValid() ? Tables[Index]->GetClass() : nullptr)),
            *Safe(GetPathNameSafe(Tables[Index].IsValid() ? Tables[Index]->GetRowStruct() : nullptr)), DefaultRowSchema);
        if (!Check(Tables[Index].IsValid() && Tables[Index]->GetPathName() == ObjectPath(DefaultsPackages[Index + 1]) &&
            Tables[Index]->GetRowStruct() == RowStruct && Tables[Index]->GetClass() ==
            (Index == 3 ? UCompositeDataTable::StaticClass() : UDataTable::StaticClass()),
            TEXT("Missing, redirected or unexpected fixed GameItem table/schema"))) { return false; }
    }
    auto FindGrid = [](UBlueprint* Owner)
    {
        UHorizonInventoryGridBasedManagerComponent* Found = nullptr;
        UBlueprintGeneratedClass* Class = Owner ? Cast<UBlueprintGeneratedClass>(Owner->GeneratedClass) : nullptr;
        if (!Class || !Owner->SimpleConstructionScript) { return Found; }
        for (const USCS_Node* Node : Owner->SimpleConstructionScript->GetAllNodes())
        {
            auto* Grid = Cast<UHorizonInventoryGridBasedManagerComponent>(Node->GetActualComponentTemplate(Class));
            if (!Grid) { continue; }
            if (Found || Grid != Node->ComponentTemplate.Get() || Grid->GetOuter() != Class ||
                Grid->GetClass() != UHorizonInventoryGridBasedManagerComponent::StaticClass()) { return decltype(Found){}; }
            Found = Grid;
        }
        return Found;
    };
    UHorizonInventoryGridBasedManagerComponent* Grid = FindGrid(Blueprint.Get());
    const FStructProperty* Property = FindFProperty<FStructProperty>(
        UHorizonInventoryBaseManagerComponent::StaticClass(), TEXT("WeightPolicy"));
    if (!Check(Blueprint.IsValid() && Blueprint->GetPathName() == ObjectPath(PlayerStatePackage) && Grid &&
        Grid->GetOutermost() == Blueprint->GetOutermost() && Property && Property->ArrayDim == 1 &&
        Property->Struct == FHorizonInventoryWeightPolicyConfig::StaticStruct(),
        TEXT("Fixed PlayerState must own one exact Grid SCS template and typed WeightPolicy"))) { return false; }
    auto* Policy = Property->ContainerPtrToValuePtr<FHorizonInventoryWeightPolicyConfig>(Grid);
    UCompositeDataTable* Composite = CastChecked<UCompositeDataTable>(Tables[3].Get());
    const TArray<UDataTable*> Parents = Composite->GetParentTables();
    bool Changed[5] = { false, false, false, false, false };
    for (int32 Index = 0; Index < 3; ++Index)
    {
        int32 ParentCount = 0;
        for (const UDataTable* Parent : Parents) { ParentCount += Parent == Tables[Index].Get(); }
        const auto* Row = Tables[Index]->FindRow<FHorizonGameItemTableRow>(DefaultRowNames[Index], TEXT("Grid audit"), false);
        const uint8* RowMemory = Tables[Index]->FindRowUnchecked(DefaultRowNames[Index]);
        const uint8* Cached = Composite->FindRowUnchecked(DefaultRowNames[Index]);
        if (!Check(ParentCount == 1 && Row && Cached &&
            RowStruct->CompareScriptStruct(RowMemory, Cached, 0),
            TEXT("Missing fixed row, repeated leaf parent or composite override/cache mismatch"))) { return false; }
        int32 Count;
        bool bUnexpected;
        const auto* Weight = InspectWeight(*Row, Count, bUnexpected);
        UE_LOG(LogGridWeightUIAssets, Display,
            TEXT("GRID_UI_ROW_WEIGHT|Table=%s|Row=%s|Fragments=%d|Unexpected=%d|Units=%lld|DesiredUnits=%lld"),
            DefaultsPackages[Index + 1], *DefaultRowNames[Index].ToString(), Count, bUnexpected,
            Weight ? Weight->UnitWeightUnits : int64(-1), DefaultMassUnits[Index]);
        if (bApply && !Check(!bUnexpected && Count <= 1 && (!Weight || Weight->UnitWeightUnits == DefaultMassUnits[Index]),
            TEXT("Unexpected/duplicate Weight fragment or different authored mass; refusing defaults"))) { return false; }
        Changed[Index + 1] = Count == 0;
    }
    for (int32 Index = 0; Index < Parents.Num(); ++Index)
    {
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_COMPOSITE_PARENT|Index=%d|Table=%s"),
            Index, *Safe(GetPathNameSafe(Parents[Index])));
    }
    if (!bApply) { return true; }
    FHorizonInventoryWeightPolicyConfig DesiredPolicy = *Policy;
    DesiredPolicy.bEnabled = true;
    DesiredPolicy.bHasLimit = true;
    DesiredPolicy.MaxWeightUnits = 5000000;
    if (!Check(Policy->IsValid() && (*Policy == DesiredPolicy ||
        (!Policy->bEnabled && Policy->bHasLimit && Policy->MaxWeightUnits == 0)),
        TEXT("Unexpected existing Grid WeightPolicy; refusing defaults"))) { return false; }
    Changed[0] = *Policy != DesiredPolicy;
    Changed[4] = Changed[1] || Changed[2] || Changed[3];
    if (!Changed[0] && !Changed[4])
    {
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_DEFAULTS_AUDIT|Authored=1|Writes=0"));
        return true;
    }
    TMap<FName, FInstancedStruct> ExpectedRows[4];
    for (int32 Index = 0; Index < 4; ++Index)
    {
        for (const auto& Pair : Tables[Index]->GetRowMap())
        {
            if (!Check(Pair.Value != nullptr, TEXT("Null GameItem row; refusing defaults"))) { return false; }
            FInstancedStruct Snapshot;
            Snapshot.InitializeAs(RowStruct, Pair.Value);
            ExpectedRows[Index].Add(Pair.Key, MoveTemp(Snapshot));
        }
    }
    for (int32 Index = 0; Index < 3; ++Index)
    {
        if (Changed[Index + 1])
        {
            FHorizonInventoryWeightTableRowFragment Weight;
            Weight.UnitWeightUnits = DefaultMassUnits[Index];
            auto* Row = ExpectedRows[Index].FindChecked(DefaultRowNames[Index]).GetMutablePtr<FHorizonGameItemTableRow>();
            if (!Check(Row != nullptr, TEXT("Expected Demo row does not expose its base GameItem fields"))) { return false; }
            Row->InventoryDataFragments.Add(FInstancedStruct::Make(Weight));
        }
        ExpectedRows[3].FindChecked(DefaultRowNames[Index]) = ExpectedRows[Index].FindChecked(DefaultRowNames[Index]);
    }
    for (int32 Index = 0; Index < 5; ++Index)
    {
        if (!Check(!Objects[Index]->GetOutermost()->IsDirty(), TEXT("Loaded defaults package is dirty; refusing mutation")) ||
            !CompareFile(Filenames[Index], Expected[Index])) { return false; }
    }
    const auto CountBefore = Grid->GetInventoryCountPolicy();
    const auto SizeBefore = Grid->GetInventoryGridSize();
    const auto SeedsBefore = Grid->DefaultGameItemDatas;
    if (Changed[0]) { Blueprint->Modify(); Grid->Modify(); *Policy = DesiredPolicy; }
    if (Changed[4]) { Composite->Modify(); }
    for (int32 Index = 0; Index < 3; ++Index)
    {
        if (!Changed[Index + 1]) { continue; }
        Tables[Index]->Modify();
        auto* Row = Tables[Index]->FindRow<FHorizonGameItemTableRow>(DefaultRowNames[Index], TEXT("Grid defaults"), false);
        Row->InventoryDataFragments = ExpectedRows[Index].FindChecked(DefaultRowNames[Index])
            .Get<FHorizonGameItemTableRow>().InventoryDataFragments;
    }
    for (int32 Index = 0; Index < 3; ++Index)
    { if (Changed[Index + 1]) { Tables[Index]->HandleDataTableChanged(DefaultRowNames[Index]); } }
    if (Changed[0])
    {
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint.Get());
        FCompilerResultsLog Results;
        FKismetEditorUtilities::CompileBlueprint(Blueprint.Get(),
            EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        if (!Check(!Results.NumErrors && Blueprint->Status != BS_Error && Blueprint->GeneratedClass,
            TEXT("PlayerState defaults compile failed; no package saved"))) { return false; }
    }
    Grid = FindGrid(Blueprint.Get());
    if (!Check(Grid && Grid->GetInventoryWeightPolicy() == DesiredPolicy &&
        Grid->GetInventoryCountPolicy() == CountBefore && Grid->DefaultGameItemDatas.Num() == SeedsBefore.Num() &&
        FHorizonInventoryGridBasedGridSize::StaticStruct()->CompareScriptStruct(
            &Grid->GetInventoryGridSize(), &SizeBefore, 0) && Composite->GetParentTables() == Parents,
        TEXT("Policy, Count, seed count, layout or composite parents changed unexpectedly; no save"))) { return false; }
    for (int32 Index = 0; Index < SeedsBefore.Num(); ++Index)
    {
        if (!Check(FHorizonGameItemData::StaticStruct()->CompareScriptStruct(
            &Grid->DefaultGameItemDatas[Index], &SeedsBefore[Index], 0), TEXT("PlayerState seed changed; no save")))
        { return false; }
    }
    for (int32 Index = 0; Index < 4; ++Index)
    {
        if (!Check(Tables[Index]->GetRowMap().Num() == ExpectedRows[Index].Num(), TEXT("GameItem row count changed")))
        { return false; }
        for (const auto& Pair : ExpectedRows[Index])
        {
            const uint8* Actual = Tables[Index]->FindRowUnchecked(Pair.Key);
            if (!Check(Actual && Pair.Value.GetScriptStruct() == RowStruct &&
                RowStruct->CompareScriptStruct(Actual, Pair.Value.GetMemory(), 0),
                TEXT("GameItem row/fragment or refreshed composite differs; no save"))) { return false; }
        }
    }
    for (int32 Index = 0; Index < 5; ++Index)
    { if (!CompareFile(Filenames[Index], Expected[Index])) { return false; } }
    int32 Saved = 0;
    for (int32 Index = 0; Index < 5; ++Index)
    {
        if (!Changed[Index]) { continue; }
        FSavePackageArgs SaveArgs;
        SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
        SaveArgs.SaveFlags = SAVE_NoError;
        if (!CompareFile(Filenames[Index], Expected[Index]) ||
            !UPackage::SavePackage(Objects[Index]->GetOutermost(), Objects[Index], *Filenames[Index], SaveArgs))
        {
            UE_LOG(LogGridWeightUIAssets, Error,
                TEXT("GRID_UI_DEFAULTS_SAVE_FAILED|Package=%s|SavedPackages=%d|Partial files retained; no rollback"),
                DefaultsPackages[Index], Saved);
            return false;
        }
        ++Saved;
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_DEFAULTS_SAVED|Package=%s"), DefaultsPackages[Index]);
    }
    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_DEFAULTS_AUTHORED|Writes=%d|Run a fresh read-only audit"), Saved);
    return true;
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

bool PanelWidgetGuidsValid(const UWidgetBlueprint* Panel)
{
    TSet<FGuid> Seen;
    for (const auto& Pair : Panel->WidgetVariableNameToGuidMap)
    {
        if (!Pair.Value.IsValid() || Seen.Contains(Pair.Value)) { return false; }
        Seen.Add(Pair.Value);
    }
    bool bComplete = true;
    Panel->ForEachSourceWidget([&](UWidget* Widget)
    {
        const FGuid* Guid = Panel->WidgetVariableNameToGuidMap.Find(Widget->GetFName());
        bComplete &= Guid && Guid->IsValid();
    });
    return bComplete;
}

bool AuthoredLayout(UWidgetBlueprint* Panel, const UTextBlock* Style)
{
    UWidgetTree* Tree = Panel->WidgetTree;
    const UVerticalBox* Layout = Cast<UVerticalBox>(Tree->RootWidget);
    if (!PanelWidgetGuidsValid(Panel) || !Layout || Layout->GetClass() != UVerticalBox::StaticClass() ||
        Layout->GetFName() != LayoutName ||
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

bool CompileFixedWidgets(const TStrongObjectPtr<UWidgetBlueprint>* Assets)
{
    FString Filenames[3], Fingerprints[3];
    for (int32 Index = 0; Index < 3; ++Index)
    {
        Filenames[Index] = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(
            WidgetPackages[Index], FPackageName::GetAssetPackageExtension()));
        if (!ReadFingerprint(Filenames[Index], Fingerprints[Index])) { return false; }
    }
    bool bCompiled = true;
    for (int32 Index = 0; Index < 3; ++Index)
    {
        FCompilerResultsLog Results;
        FKismetEditorUtilities::CompileBlueprint(Assets[Index].Get(),
            EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        const bool bSuccess = !Results.NumErrors && Assets[Index]->Status != BS_Error && Assets[Index]->GeneratedClass;
        UE_LOG(LogGridWeightUIAssets, Display,
            TEXT("GRID_UI_COMPILE|Index=%d|Package=%s|Success=%d|Errors=%d|Warnings=%d|Messages=%d|LoggedMessages=%d"),
            Index, WidgetPackages[Index], bSuccess, Results.NumErrors, Results.NumWarnings,
            Results.Messages.Num(), FMath::Min(Results.Messages.Num(), 16));
        for (int32 MessageIndex = 0; MessageIndex < FMath::Min(Results.Messages.Num(), 16); ++MessageIndex)
        {
            const auto& Message = Results.Messages[MessageIndex];
            UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_COMPILE_MESSAGE|Asset=%d|Severity=%d|Message=%s"),
                Index, int32(Message->GetSeverity()), *Safe(Message->ToText().ToString()));
        }
        bCompiled &= bSuccess;
    }
    bool bUnchanged = true;
    for (int32 Index = 0; Index < 3; ++Index)
    { bUnchanged &= CompareFile(Filenames[Index], Fingerprints[Index]); }
    return Check(bCompiled && bUnchanged, TEXT("Fixed widget compile failed or file changed during read-only audit"));
}

bool NativeFooterBindingsValid(UWidgetBlueprint* Panel)
{
    if (!Check(Panel->GeneratedClass && Panel->GeneratedClass->IsChildOf(UHorizonInventoryGridBasedPanelWidget::StaticClass()),
        TEXT("Fixed panel generated class does not inherit the native Grid panel"))) { return false; }
    TStrongObjectPtr<UHorizonInventoryGridBasedPanelWidget> Instance(NewObject<UHorizonInventoryGridBasedPanelWidget>(
        GetTransientPackage(), Panel->GeneratedClass, NAME_None, RF_Transient));
    Instance->SetDesignerFlags(EWidgetDesignFlags::Designing);
    const bool bInitialized = Instance->Initialize();
    const bool bSummary = bInitialized && Instance->TextBlock_WeightSummary &&
        Instance->TextBlock_WeightSummary->GetClass() == UTextBlock::StaticClass() &&
        Instance->TextBlock_WeightSummary.Get() == Instance->GetWidgetFromName(FooterNames[0]);
    const bool bFeedback = bInitialized && Instance->TextBlock_OperationFeedback &&
        Instance->TextBlock_OperationFeedback->GetClass() == UTextBlock::StaticClass() &&
        Instance->TextBlock_OperationFeedback.Get() == Instance->GetWidgetFromName(FooterNames[1]);
    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_NATIVE_BINDINGS|Initialized=%d|WeightSummary=%d|OperationFeedback=%d"),
        bInitialized, bSummary, bFeedback);
    return Check(bSummary && bFeedback, TEXT("Generated widget tree did not bind both native footer properties"));
}
// Scoped Grid view PreConstruct guard authoring and read-only audit.
const TCHAR* const GridViewBindingPackage =
    TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryView_GridBased");
const TCHAR* const GridViewBindingPreimage =
    TEXT("6c86d1f4c1cc65927330b77948219af088543af49c5e7a4dc30a71e4f461ea4d");
const FGuid GridViewOriginalIds[] = {
    FGuid(0x2BBA3ABA, 0x4DED6481, 0xE5EBFDBC, 0x3C186BB2),
    FGuid(0x4F4009B0, 0x4F6A4486, 0x8E1F2283, 0xA7069448),
    FGuid(0xD07084F7, 0x4332E0B5, 0x946C4EB4, 0x9B9D5479),
    FGuid(0x8D901D09, 0x40C54B18, 0x6C1D9784, 0xA9DF0B05)
};
const FGuid GridViewGuardIds[] = {
    FGuid(0x48525226, 0x47564945, 0x574D4752, 0x00000001),
    FGuid(0x48525226, 0x47564945, 0x574D4752, 0x00000002),
    FGuid(0x48525226, 0x47564945, 0x574D4752, 0x00000003)
};

UEdGraphNode* GridViewNode(UEdGraph* Graph, const FGuid& Id)
{
    UEdGraphNode* Found = nullptr;
    for (UEdGraphNode* Node : Graph->Nodes)
    {
        if (Node && Node->NodeGuid == Id)
        { if (Found) { return nullptr; } Found = Node; }
    }
    return Found;
}

bool GridViewEdge(const UEdGraphPin* A, const UEdGraphPin* B)
{
    return A && B && A->LinkedTo.Num() == 1 && A->LinkedTo[0] == B &&
        B->LinkedTo.Num() == 1 && B->LinkedTo[0] == A;
}

bool GridViewBindingShape(UWidgetBlueprint* View, UEdGraph*& EventGraph, bool& bGuarded)
{
    EventGraph = nullptr;
    TArray<UEdGraph*> Graphs;
    View->GetAllGraphs(Graphs);
    if (Graphs.Num() != 6) { return false; }
    TSet<FGuid> Seen;
    for (UEdGraph* Graph : Graphs)
    {
        if (!Graph) { return false; }
        if (Graph->GetFName() == TEXT("EventGraph"))
        { if (EventGraph) { return false; } EventGraph = Graph; }
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (!Node || !Node->NodeGuid.IsValid() || Seen.Contains(Node->NodeGuid)) { return false; }
            Seen.Add(Node->NodeGuid);
        }
    }
    if (!EventGraph || (EventGraph->Nodes.Num() != 4 && EventGraph->Nodes.Num() != 7)) { return false; }
    bGuarded = EventGraph->Nodes.Num() == 7;
    if (Seen.Num() != (bGuarded ? 48 : 45)) { return false; }
    UEdGraphNode* Nodes[4];
    const TCHAR* Classes[] = { TEXT("/Script/BlueprintGraph.K2Node_Event"),
        TEXT("/Script/BlueprintGraph.K2Node_CallParentFunction"),
        TEXT("/Script/BlueprintGraph.K2Node_CallFunction"), TEXT("/Script/BlueprintGraph.K2Node_VariableGet") };
    const int32 PinCounts[] = { 3, 4, 4, 2 };
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Nodes[Index] = GridViewNode(EventGraph, GridViewOriginalIds[Index]);
        if (!Nodes[Index] || Nodes[Index]->GetClass()->GetPathName() != Classes[Index] ||
            Nodes[Index]->Pins.Num() != PinCounts[Index]) { return false; }
    }
    const auto* Event = Cast<UK2Node_Event>(Nodes[0]);
    const auto* Parent = Cast<UK2Node_CallFunction>(Nodes[1]);
    const auto* Init = Cast<UK2Node_CallFunction>(Nodes[2]);
    const auto* Size = Cast<UK2Node_VariableGet>(Nodes[3]);
    if (!Event || Event->EventReference.GetMemberName() != TEXT("PreConstruct") ||
        !Parent || Parent->FunctionReference.GetMemberName() != TEXT("PreConstruct") ||
        !Init || Init->FunctionReference.GetMemberName() != TEXT("InitByGridSize") ||
        !Size || Size->VariableReference.GetMemberName() != TEXT("GridSize")) { return false; }
    UEdGraphPin* EventThen = Nodes[0]->FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output);
    UEdGraphPin* ParentExec = Nodes[1]->FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input);
    UEdGraphPin* ParentThen = Nodes[1]->FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output);
    UEdGraphPin* InitExec = Nodes[2]->FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input);
    if (!GridViewEdge(EventThen, ParentExec) ||
        !GridViewEdge(Size->FindPin(TEXT("GridSize"), EGPD_Output), Init->FindPin(TEXT("InGridSize"), EGPD_Input)))
    { return false; }
    const FName UnlinkedNames[] = { TEXT("OutputDelegate"), TEXT("IsDesignTime"), TEXT("self"),
        TEXT("IsDesignTime"), TEXT("then"), TEXT("self"), TEXT("self") };
    const int32 UnlinkedNodes[] = { 0, 0, 1, 1, 2, 2, 3 };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(UnlinkedNames); ++Index)
    {
        const UEdGraphPin* Pin = Nodes[UnlinkedNodes[Index]]->FindPin(UnlinkedNames[Index]);
        const bool bDesignTime = UnlinkedNames[Index] == TEXT("IsDesignTime");
        if (!Pin || !Pin->LinkedTo.IsEmpty() || Pin->DefaultObject || !Pin->DefaultTextValue.IsEmpty() ||
            Pin->DefaultValue != (bDesignTime ? TEXT("false") : TEXT(""))) { return false; }
    }
    if (!bGuarded)
    {
        for (const FGuid& Id : GridViewGuardIds) { if (Seen.Contains(Id)) { return false; } }
        return GridViewEdge(ParentThen, InitExec);
    }
    auto* Manager = Cast<UK2Node_VariableGet>(GridViewNode(EventGraph, GridViewGuardIds[0]));
    auto* Valid = Cast<UK2Node_CallFunction>(GridViewNode(EventGraph, GridViewGuardIds[1]));
    auto* Branch = Cast<UK2Node_IfThenElse>(GridViewNode(EventGraph, GridViewGuardIds[2]));
    const UFunction* IsValidFunction = UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid"));
    const UEdGraphPin* ManagerSelf = Manager ? Manager->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input) : nullptr;
    const UEdGraphPin* ManagerValue = Manager ? Manager->FindPin(TEXT("CachedInventoryManager"), EGPD_Output) : nullptr;
    const UEdGraphPin* ValidObject = Valid ? Valid->FindPin(TEXT("Object"), EGPD_Input) : nullptr;
    const UEdGraphPin* ValidReturn = Valid ? Valid->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output) : nullptr;
    const UEdGraphPin* ValidSelf = Valid ? Valid->FindPin(UEdGraphSchema_K2::PN_Self, EGPD_Input) : nullptr;
    const bool bValidCallPins = Valid && Valid->Pins.Num() == (ValidSelf ? 3 : 2) && ValidObject && ValidReturn &&
        ValidObject->PinType.PinCategory == UEdGraphSchema_K2::PC_Object &&
        ValidObject->PinType.PinSubCategoryObject.Get() == UObject::StaticClass() &&
        ValidReturn->PinType.PinCategory == UEdGraphSchema_K2::PC_Boolean &&
        (!ValidSelf || (ValidSelf->LinkedTo.IsEmpty() && ValidSelf->DefaultValue.IsEmpty() &&
            ValidSelf->DefaultTextValue.IsEmpty() && (!ValidSelf->DefaultObject ||
            ValidSelf->DefaultObject == UKismetSystemLibrary::StaticClass()->GetDefaultObject())));
    const UEdGraphPin* BranchThen = Branch ? Branch->FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output) : nullptr;
    const UEdGraphPin* BranchExec = Branch ? Branch->FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input) : nullptr;
    const UEdGraphPin* BranchElse = Branch ? Branch->FindPin(TEXT("else"), EGPD_Output) : nullptr;
    const UEdGraphPin* BranchCondition = Branch ? Branch->FindPin(TEXT("Condition"), EGPD_Input) : nullptr;
    return Manager && Manager->GetClass() == UK2Node_VariableGet::StaticClass() &&
        Manager->VariableReference.GetMemberName() == TEXT("CachedInventoryManager") &&
        Manager->VariableReference.IsSelfContext() && Manager->Pins.Num() == 2 && ManagerSelf &&
        ManagerSelf->LinkedTo.IsEmpty() && !ManagerSelf->DefaultObject && ManagerSelf->DefaultValue.IsEmpty() &&
        ManagerSelf->DefaultTextValue.IsEmpty() && ManagerValue &&
        ManagerValue->PinType.PinCategory == UEdGraphSchema_K2::PC_Object &&
        ManagerValue->PinType.PinSubCategoryObject.Get() == UHorizonInventoryGridBasedManagerComponent::StaticClass() &&
        Valid && Valid->GetClass() == UK2Node_CallFunction::StaticClass() && Valid->IsNodePure() &&
        IsValidFunction && Valid->GetTargetFunction() == IsValidFunction && bValidCallPins &&
        Branch && Branch->GetClass() == UK2Node_IfThenElse::StaticClass() && Branch->Pins.Num() == 4 &&
        BranchThen && BranchThen->LinkedTo.IsEmpty() &&
        BranchExec && BranchElse && BranchCondition && BranchThen->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec &&
        BranchExec->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec &&
        BranchElse->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec &&
        BranchCondition->PinType.PinCategory == UEdGraphSchema_K2::PC_Boolean &&
        GridViewEdge(ManagerValue, ValidObject) && GridViewEdge(ValidReturn, BranchCondition) &&
        GridViewEdge(ParentThen, BranchExec) && GridViewEdge(BranchElse, InitExec);
}

FString GridViewStableProperties(UObject* Object)
{
    if (!Object) { return FString(); }
    FString Result;
    for (TFieldIterator<FProperty> Property(Object->GetClass()); Property; ++Property)
    {
        if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_DuplicateTransient | CPF_NonPIEDuplicateTransient) ||
            Property->GetFName() == TEXT("Pins")) { continue; }
        FString Value;
        Property->ExportText_InContainer(0, Value, Object, nullptr, Object, PPF_None);
        Result += Property->GetName() + TEXT("=") + Value + TEXT("\n");
    }
    return Result;
}

FString GridViewProtectedState(UWidgetBlueprint* View, UEdGraph* EventGraph)
{
    TArray<FString> Rows;
    TArray<UEdGraph*> Graphs;
    View->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
    {
        Rows.Add(TEXT("Graph=") + Graph->GetPathName() + TEXT("|Schema=") + GetPathNameSafe(Graph->GetSchema()));
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (Graph == EventGraph && (Node->NodeGuid == GridViewGuardIds[0] ||
                Node->NodeGuid == GridViewGuardIds[1] || Node->NodeGuid == GridViewGuardIds[2])) { continue; }
            Rows.Add(TEXT("Node=") + Node->NodeGuid.ToString() + TEXT("|Class=") + Node->GetClass()->GetPathName() +
                TEXT("|") + GridViewStableProperties(Node));
            for (const UEdGraphPin* Pin : Node->Pins)
            {
                if (!Pin) { return FString(); }
                FString Type;
                FEdGraphPinType::StaticStruct()->ExportText(Type, &Pin->PinType, nullptr, nullptr, PPF_None, nullptr);
                TArray<FString> Links;
                const bool bReplacedEndpoint = Graph == EventGraph &&
                    ((Node->NodeGuid == GridViewOriginalIds[1] && Pin->PinName == UEdGraphSchema_K2::PN_Then) ||
                     (Node->NodeGuid == GridViewOriginalIds[2] && Pin->PinName == UEdGraphSchema_K2::PN_Execute));
                if (bReplacedEndpoint) { Links.Add(TEXT("ValidatedPreviewContinuation")); }
                else for (const UEdGraphPin* Link : Pin->LinkedTo)
                {
                    if (!Link || !Link->GetOwningNode()) { return FString(); }
                    Links.Add(Link->GetOwningNode()->NodeGuid.ToString() + TEXT(":") + Link->PinId.ToString());
                }
                Links.Sort();
                Rows.Add(FString::Printf(TEXT("Pin=%s:%s|Persistent=%s|Name=%s|Friendly=%s|Direction=%d|Type=%s")
                    TEXT("|Default=%s|AutoDefault=%s|Object=%s|Text=%s|Hidden=%d|NotConnectable=%d|DefaultReadOnly=%d")
                    TEXT("|DefaultIgnored=%d|Advanced=%d|Orphaned=%d|Links=%s"),
                    *Node->NodeGuid.ToString(), *Pin->PinId.ToString(), *Pin->PersistentGuid.ToString(),
                    *Pin->PinName.ToString(), *Pin->PinFriendlyName.ToString(), int32(Pin->Direction), *Type,
                    *Pin->DefaultValue, *Pin->AutogeneratedDefaultValue, *GetPathNameSafe(Pin->DefaultObject.Get()),
                    *Pin->DefaultTextValue.ToString(), int32(Pin->bHidden), int32(Pin->bNotConnectable),
                    int32(Pin->bDefaultValueIsReadOnly), int32(Pin->bDefaultValueIsIgnored), int32(Pin->bAdvancedView), int32(Pin->bOrphanedPin),
                    *FString::Join(Links, TEXT(","))));
            }
        }
    }
    for (const auto& Pair : View->WidgetVariableNameToGuidMap)
    { Rows.Add(TEXT("WidgetGuid=") + Pair.Key.ToString() + TEXT(":") + Pair.Value.ToString()); }
    Rows.Add(TEXT("RootWidget=") + GetPathNameSafe(View->WidgetTree->RootWidget));
    bool bWidgetsValid = true;
    View->ForEachSourceWidget([&Rows, &bWidgetsValid](UWidget* Widget)
    { if (!Widget) { bWidgetsValid = false; return; }
      Rows.Add(TEXT("Widget=") + Widget->GetPathName() + TEXT("|Class=") + Widget->GetClass()->GetPathName() +
        TEXT("|") + GridViewStableProperties(Widget)); });
    const FProperty* Variables = FindFProperty<FProperty>(UBlueprint::StaticClass(), TEXT("NewVariables"));
    if (!bWidgetsValid || !Variables || !View->GeneratedClass || !View->GeneratedClass->GetDefaultObject())
    { return FString(); }
    FString Defaults;
    Variables->ExportText_InContainer(0, Defaults, View, nullptr, View, PPF_None);
    Rows.Add(TEXT("VariableDefaults=") + Defaults);
    Rows.Add(TEXT("CDODefaults=") + GridViewStableProperties(View->GeneratedClass->GetDefaultObject()));
    Rows.Sort();
    return FString::Join(Rows, TEXT("\n"));
}

bool GridViewConnect(UEdGraphPin* A, UEdGraphPin* B)
{
    const auto* Schema = GetDefault<UEdGraphSchema_K2>();
    return Check(A && B && Schema->CanCreateConnection(A, B).Response == CONNECT_RESPONSE_MAKE &&
        Schema->TryCreateConnection(A, B), TEXT("Grid view binding link would fail, replace links or create conversion nodes"));
}

bool AuditOrRepairGridViewBinding(const FString& Params, bool bMutate, bool bSave, bool bRequireGuarded)
{
    const FString Filename = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(
        GridViewBindingPackage, FPackageName::GetAssetPackageExtension()));
    FString Expected, BeforeFile;
    FParse::Value(*Params, TEXT("ExpectedGridViewBlake3="), Expected);
    if (!Check(FPaths::IsUnderDirectory(Filename, FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())),
        TEXT("Fixed Grid view path is outside Content")) || !ReadFingerprint(Filename, BeforeFile)) { return false; }
    if (bMutate)
    {
        if (!Check(Expected.Len() == 64, TEXT("Grid view repair/dry-run requires exact ExpectedGridViewBlake3"))) { return false; }
        for (TCHAR Character : Expected)
        { if (!Check(FChar::IsHexDigit(Character), TEXT("ExpectedGridViewBlake3 is not hexadecimal"))) { return false; } }
        if (!CompareFile(Filename, Expected)) { return false; }
    }
    TStrongObjectPtr<UWidgetBlueprint> View(LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath(GridViewBindingPackage)));
    UEdGraph* EventGraph = nullptr;
    bool bGuarded = false;
    if (!Check(View.IsValid() && View->GetPathName() == ObjectPath(GridViewBindingPackage) && View->WidgetTree &&
        View->GeneratedClass && !View->GetOutermost()->IsDirty() && GridViewBindingShape(View.Get(), EventGraph, bGuarded),
        TEXT("Grid view binding graph is dirty, partial, redirected or differs from the exact four/seven-node contract")))
    { return false; }
    UE_LOG(LogGridWeightUIAssets, Display,
        TEXT("GRID_UI_VIEW_BINDING_FILE|Package=%s|Blake3=%s|Guarded=%d|Nodes=%d|ExactPreimage=%d"),
        GridViewBindingPackage, *BeforeFile, bGuarded, EventGraph->Nodes.Num(),
        BeforeFile.Equals(GridViewBindingPreimage, ESearchCase::IgnoreCase));
    const FString ProtectedBefore = GridViewProtectedState(View.Get(), EventGraph);
    if (!Check(!ProtectedBefore.IsEmpty(), TEXT("Grid view protected state could not be captured"))) { return false; }
    bool bChanged = false;
    if (bMutate && !bGuarded)
    {
        if (!Check(BeforeFile.Equals(GridViewBindingPreimage, ESearchCase::IgnoreCase),
            TEXT("Grid view original asset differs from the frozen preimage; refusing graph mutation"))) { return false; }
        View->Modify();
        EventGraph->Modify();
        UEdGraphNode* Parent = GridViewNode(EventGraph, GridViewOriginalIds[1]);
        UEdGraphNode* Init = GridViewNode(EventGraph, GridViewOriginalIds[2]);
        UEdGraphPin* ParentThen = Parent->FindPin(UEdGraphSchema_K2::PN_Then);
        UEdGraphPin* InitExec = Init->FindPin(UEdGraphSchema_K2::PN_Execute);
        const UFunction* IsValidFunction = UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("IsValid"));
        if (!Check(IsValidFunction != nullptr, TEXT("Native pure validity function is unavailable"))) { return false; }
        FGraphNodeCreator<UK2Node_VariableGet> ManagerCreator(*EventGraph);
        auto* Manager = ManagerCreator.CreateNode(false);
        Manager->VariableReference.SetSelfMember(TEXT("CachedInventoryManager"));
        Manager->NodePosX = Parent->NodePosX + 240;
        Manager->NodePosY = Parent->NodePosY - 240;
        ManagerCreator.Finalize();
        Manager->NodeGuid = GridViewGuardIds[0];
        FGraphNodeCreator<UK2Node_CallFunction> ValidCreator(*EventGraph);
        auto* Valid = ValidCreator.CreateNode(false);
        Valid->SetFromFunction(IsValidFunction);
        Valid->NodePosX = Parent->NodePosX + 480;
        Valid->NodePosY = Parent->NodePosY - 240;
        ValidCreator.Finalize();
        Valid->NodeGuid = GridViewGuardIds[1];
        FGraphNodeCreator<UK2Node_IfThenElse> BranchCreator(*EventGraph);
        auto* Branch = BranchCreator.CreateNode(false);
        Branch->NodePosX = Parent->NodePosX + 480;
        Branch->NodePosY = Parent->NodePosY;
        BranchCreator.Finalize();
        Branch->NodeGuid = GridViewGuardIds[2];
        ParentThen->BreakLinkTo(InitExec);
        if (!GridViewConnect(Manager->FindPin(TEXT("CachedInventoryManager")), Valid->FindPin(TEXT("Object"))) ||
            !GridViewConnect(Valid->FindPin(UEdGraphSchema_K2::PN_ReturnValue), Branch->GetConditionPin()) ||
            !GridViewConnect(ParentThen, Branch->GetExecPin()) || !GridViewConnect(Branch->GetElsePin(), InitExec) ||
            !Check(GridViewBindingShape(View.Get(), EventGraph, bGuarded) && bGuarded &&
                GridViewProtectedState(View.Get(), EventGraph) == ProtectedBefore,
                TEXT("Grid view guarded topology or protected state changed unexpectedly; no save"))) { return false; }
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(View.Get());
        bChanged = true;
    }
    if (!Check(!bRequireGuarded || bGuarded, TEXT("Required Grid view binding guard is absent"))) { return false; }
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(View.Get(),
        EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    const bool bCompiled = !Results.NumErrors && View->Status != BS_Error && View->GeneratedClass;
    const bool bShapePreserved = bCompiled && GridViewBindingShape(View.Get(), EventGraph, bGuarded);
    const FString ProtectedAfter = bShapePreserved ? GridViewProtectedState(View.Get(), EventGraph) : FString();
    const bool bProtectedPreserved = !ProtectedAfter.IsEmpty() && ProtectedAfter == ProtectedBefore;
    const bool bFileUnchanged = CompareFile(Filename, BeforeFile);
    UE_LOG(LogGridWeightUIAssets, Display,
        TEXT("GRID_UI_VIEW_BINDING_COMPILE|Success=%d|Errors=%d|Warnings=%d|ShapePreserved=%d")
        TEXT("|ProtectedPreserved=%d|FileUnchanged=%d|BeforeChars=%d|AfterChars=%d"), bCompiled,
        Results.NumErrors, Results.NumWarnings, bShapePreserved, bProtectedPreserved, bFileUnchanged,
        ProtectedBefore.Len(), ProtectedAfter.Len());
    if (!Check(bCompiled && bShapePreserved && bProtectedPreserved && bFileUnchanged,
        TEXT("Grid view compile, pin/default preservation or file immutability failed; no save"))) { return false; }
    for (UEdGraphNode* Node : EventGraph->Nodes)
    {
        for (const UEdGraphPin* Pin : Node->Pins)
            UE_LOG(LogGridWeightUIAssets, Display,
                TEXT("GRID_UI_VIEW_BINDING_PIN|Node=%s|Name=%s|PinId=%s|PersistentGuid=%s|Links=%d"),
                *Node->NodeGuid.ToString(), *Pin->PinName.ToString(), *Pin->PinId.ToString(),
                *Pin->PersistentGuid.ToString(), Pin->LinkedTo.Num());
    }
    if (bChanged && bSave)
    {
        FSavePackageArgs SaveArgs;
        SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
        SaveArgs.SaveFlags = SAVE_NoError;
        if (!Check(UPackage::SavePackage(View->GetOutermost(), View.Get(), *Filename, SaveArgs),
            TEXT("Grid view package save failed; inspect retained files without rollback"))) { return false; }
    }
    FString AfterFile;
    if (!ReadFingerprint(Filename, AfterFile) ||
        !Check(bChanged && bSave ? !AfterFile.Equals(BeforeFile, ESearchCase::IgnoreCase) :
            AfterFile.Equals(BeforeFile, ESearchCase::IgnoreCase),
            TEXT("Grid view file changed unexpectedly or authored save did not change its fingerprint"))) { return false; }
    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_VIEW_BINDING_POSTFILE|Blake3=%s"), *AfterFile);
    UE_LOG(LogGridWeightUIAssets, Display,
        TEXT("GRID_UI_VIEW_BINDING_AUDIT|Complete=1|Guarded=%d|ChangedInMemory=%d|Writes=%d|Errors=%d|Warnings=%d")
        TEXT("|Mode=%s|FreshAuditRequired=%d"), bGuarded, bChanged, int32(bChanged && bSave),
        Results.NumErrors, Results.NumWarnings, bSave ? TEXT("Apply") : bMutate ? TEXT("DryRun") : TEXT("Audit"),
        bChanged && bSave);
    return true;
}

const TCHAR* const WarehouseFactoryPackage =
    TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_GameState");
const FName WarehouseFactoryVariable(TEXT("InventorySlotBasedManager_Warehouse"));
const TCHAR* const WarehouseFactoryClassPath =
    TEXT("/Script/HorizonInventoryGridBased.HorizonInventoryGridBasedItemInstance");

bool WarehouseFactoryDigestArgument(const FString& Params, const TCHAR* Key, bool bRequired, FString& Out)
{
    FParse::Value(*Params, Key, Out);
    if (!bRequired && Out.IsEmpty()) { return true; }
    if (!Check(Out.Len() == 64, TEXT("Warehouse factory expected digest requires 64 hexadecimal digits")))
    { return false; }
    for (TCHAR Character : Out)
    {
        if (!Check(FChar::IsHexDigit(Character), TEXT("Warehouse factory expected digest is not hexadecimal")))
        { return false; }
    }
    return true;
}

FString WarehouseFactoryStateDigest(const FString& State)
{
    const FTCHARToUTF8 Bytes(*State);
    return LexToString(FBlake3::HashBuffer(Bytes.Get(), Bytes.Length()));
}

bool WarehouseFactoryTarget(UBlueprint* Blueprint, USCS_Node*& OutNode,
    UHorizonInventorySlotBasedManagerComponent*& OutTemplate, const FSoftClassProperty*& OutProperty)
{
    OutNode = nullptr;
    OutTemplate = nullptr;
    OutProperty = FindFProperty<FSoftClassProperty>(UHorizonInventorySlotBasedManagerComponent::StaticClass(),
        TEXT("ItemInstanceClass"));
    UClass* DesiredClass = UHorizonInventoryGridBasedItemInstance::StaticClass();
    auto* GeneratedClass = Blueprint ? Cast<UBlueprintGeneratedClass>(Blueprint->GeneratedClass) : nullptr;
    if (!Check(Blueprint && Blueprint->GetPathName() == ObjectPath(WarehouseFactoryPackage) &&
        Blueprint->GetClass() == UBlueprint::StaticClass() && Blueprint->SimpleConstructionScript && GeneratedClass &&
        GeneratedClass->ClassGeneratedBy == Blueprint &&
        Blueprint->ParentClass && Blueprint->ParentClass->IsChildOf(AGameStateBase::StaticClass()) &&
        GeneratedClass->IsChildOf(AGameStateBase::StaticClass()) &&
        Blueprint->SimpleConstructionScript->GetOutermost() == Blueprint->GetOutermost() &&
        OutProperty && OutProperty->ArrayDim == 1 &&
        OutProperty->GetOwnerClass() == UHorizonInventorySlotBasedManagerComponent::StaticClass() &&
        OutProperty->MetaClass == UHorizonInventoryItemInstance::StaticClass() &&
        OutProperty->HasAllPropertyFlags(CPF_Edit | CPF_BlueprintVisible) &&
        DesiredClass->GetPathName() == WarehouseFactoryClassPath && DesiredClass->HasAnyClassFlags(CLASS_Native) &&
        !DesiredClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists) &&
        DesiredClass->IsChildOf(OutProperty->MetaClass),
        TEXT("Warehouse factory exact Blueprint, GameState owner or native soft-class property schema failed")))
    { return false; }
    int32 Matches = 0;
    for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
    {
        if (!Check(Node != nullptr, TEXT("Warehouse Blueprint contains a null SCS node"))) { return false; }
        if (Node->GetVariableName() != WarehouseFactoryVariable) { continue; }
        ++Matches;
        OutNode = Node;
    }
    if (!Check(Matches == 1 && OutNode && OutNode->VariableGuid.IsValid() &&
        OutNode->GetOuter() == Blueprint->SimpleConstructionScript &&
        OutNode->ComponentClass == UHorizonInventorySlotBasedManagerComponent::StaticClass() &&
        OutNode->ComponentTemplate &&
        OutNode->ComponentTemplate->GetClass() == UHorizonInventorySlotBasedManagerComponent::StaticClass() &&
        OutNode->ComponentTemplate->GetOuter() == GeneratedClass &&
        OutNode->ComponentTemplate->GetOutermost() == Blueprint->GetOutermost() &&
        OutNode->ComponentTemplate->IsTemplate() &&
        OutNode->GetActualComponentTemplate(GeneratedClass) == OutNode->ComponentTemplate,
        TEXT("Original warehouse SCS node/template is absent, inherited, overridden, duplicated or changed class")))
    { return false; }
    OutTemplate = CastChecked<UHorizonInventorySlotBasedManagerComponent>(OutNode->ComponentTemplate);
    return true;
}

bool WarehouseFactoryProperties(UObject* Object, const UObject* TargetTemplate, FString& OutState)
{
    if (!Check(Object != nullptr, TEXT("Warehouse protected object is null"))) { return false; }
    OutState += TEXT("Object=") + Object->GetPathName() + TEXT("|Class=") + Object->GetClass()->GetPathName() +
        TEXT("|Outer=") + GetPathNameSafe(Object->GetOuter()) + TEXT("\n");
    for (TFieldIterator<FProperty> Property(Object->GetClass()); Property; ++Property)
    {
        if (Property->HasAnyPropertyFlags(CPF_Transient) ||
            (Object == TargetTemplate && Property->GetFName() == TEXT("ItemInstanceClass"))) { continue; }
        for (int32 Index = 0; Index < Property->ArrayDim; ++Index)
        {
            FString Value;
            const bool bExported = Property->ExportText_InContainer(
                Index, Value, Object, nullptr, Object, PPF_Delimited);
            // A false result records an implicit zero/null default, not a failed export.
            OutState += FString::Printf(TEXT("Property=%s[%d]|Exported=%d|Value=%s\n"),
                *Property->GetPathName(), Index, bExported, *Value);
        }
    }
    return true;
}

bool WarehouseFactoryNestedProperties(UObject* Object, const UObject* TargetTemplate, FString& OutState)
{
    TArray<UObject*> Nested;
    GetObjectsWithOuter(Object, Nested, EGetObjectsFlags::IncludeNestedObjects, RF_Transient);
    Nested.Sort([](const UObject& A, const UObject& B) { return A.GetPathName() < B.GetPathName(); });
    OutState += FString::Printf(TEXT("NestedCount=%d\n"), Nested.Num());
    for (UObject* Child : Nested)
    {
        if (!WarehouseFactoryProperties(Child, TargetTemplate, OutState)) { return false; }
    }
    return true;
}

bool WarehouseFactoryProtectedState(UBlueprint* Blueprint,
    UHorizonInventorySlotBasedManagerComponent* TargetTemplate, FString& OutState)
{
    OutState.Reset();
    if (!WarehouseFactoryProperties(Blueprint, TargetTemplate, OutState) ||
        !WarehouseFactoryProperties(Blueprint->SimpleConstructionScript, TargetTemplate, OutState)) { return false; }
    const auto& Roots = Blueprint->SimpleConstructionScript->GetRootNodes();
    OutState += FString::Printf(TEXT("RootCount=%d\n"), Roots.Num());
    for (int32 Index = 0; Index < Roots.Num(); ++Index)
    {
        if (!Check(Roots[Index] != nullptr, TEXT("Warehouse protected SCS root is null"))) { return false; }
        OutState += FString::Printf(TEXT("Root[%d]=%s\n"), Index, *Roots[Index]->GetPathName());
    }
    const auto& Nodes = Blueprint->SimpleConstructionScript->GetAllNodes();
    OutState += FString::Printf(TEXT("SCSNodeCount=%d\n"), Nodes.Num());
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    {
        USCS_Node* Node = Nodes[Index];
        if (!Check(Node && Node->ComponentTemplate, TEXT("Warehouse protected SCS node/template is null")) ||
            !WarehouseFactoryProperties(Node, TargetTemplate, OutState) ||
            !WarehouseFactoryProperties(Node->ComponentTemplate, TargetTemplate, OutState) ||
            !WarehouseFactoryNestedProperties(Node->ComponentTemplate, TargetTemplate, OutState)) { return false; }
        OutState += FString::Printf(TEXT("SCSNode[%d]=%s|Variable=%s|Guid=%s|ChildCount=%d\n"), Index,
            *Node->GetPathName(), *Node->GetVariableName().ToString(), *Node->VariableGuid.ToString(),
            Node->GetChildNodes().Num());
        for (int32 ChildIndex = 0; ChildIndex < Node->GetChildNodes().Num(); ++ChildIndex)
        {
            USCS_Node* Child = Node->GetChildNodes()[ChildIndex];
            if (!Check(Child && Nodes.Contains(Child), TEXT("Warehouse protected SCS child is absent")))
            { return false; }
            OutState += FString::Printf(TEXT("Child[%d]=%s\n"), ChildIndex, *Child->GetPathName());
        }
    }
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    OutState += FString::Printf(TEXT("GraphCount=%d\n"), Graphs.Num());
    for (int32 GraphIndex = 0; GraphIndex < Graphs.Num(); ++GraphIndex)
    {
        UEdGraph* Graph = Graphs[GraphIndex];
        if (!Check(Graph && Graph->GetOutermost() == Blueprint->GetOutermost(),
            TEXT("Warehouse protected graph is null or outside the Blueprint package")) ||
            !WarehouseFactoryProperties(Graph, TargetTemplate, OutState)) { return false; }
        OutState += FString::Printf(TEXT("Graph[%d]=%s|NodeCount=%d\n"), GraphIndex,
            *Graph->GetPathName(), Graph->Nodes.Num());
        for (int32 NodeIndex = 0; NodeIndex < Graph->Nodes.Num(); ++NodeIndex)
        {
            UEdGraphNode* Node = Graph->Nodes[NodeIndex];
            if (!Check(Node && Node->GetGraph() == Graph, TEXT("Warehouse protected graph node is null or detached")) ||
                !WarehouseFactoryProperties(Node, TargetTemplate, OutState)) { return false; }
            OutState += FString::Printf(TEXT("GraphNode[%d]=%s|Guid=%s|PinCount=%d\n"), NodeIndex,
                *Node->GetPathName(), *Node->NodeGuid.ToString(), Node->Pins.Num());
            for (int32 PinIndex = 0; PinIndex < Node->Pins.Num(); ++PinIndex)
            {
                const UEdGraphPin* Pin = Node->Pins[PinIndex];
                if (!Check(Pin && Pin->GetOwningNode() == Node,
                    TEXT("Warehouse protected graph pin is null or detached"))) { return false; }
                for (const UEdGraphPin* Link : Pin->LinkedTo)
                {
                    if (!Check(Link && Link->GetOwningNode() && Link->GetOwningNode()->Pins.Contains(Link),
                        TEXT("Warehouse protected graph pin link endpoint is absent"))) { return false; }
                }
                FString Value;
                if (!Check(Pin->ExportTextItem(Value, PPF_Delimited),
                    TEXT("Warehouse protected graph pin could not be exported"))) { return false; }
                OutState += FString::Printf(TEXT("Pin[%d]=%s\n"), PinIndex, *Value);
            }
        }
    }
    UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject();
    return WarehouseFactoryProperties(CDO, TargetTemplate, OutState) &&
        WarehouseFactoryNestedProperties(CDO, TargetTemplate, OutState);
}

bool AuditOrRepairWarehouseFactory(const FString& Params, bool bMutate, bool bSave, bool bRequireDesired)
{
    const FString Filename = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(
        WarehouseFactoryPackage, FPackageName::GetAssetPackageExtension()));
    FString ExpectedFile, ExpectedProtected, BeforeFile;
    if (!WarehouseFactoryDigestArgument(Params, TEXT("ExpectedWarehouseBlake3="),
            bMutate || bRequireDesired, ExpectedFile) ||
        !WarehouseFactoryDigestArgument(Params, TEXT("ExpectedWarehouseProtectedBlake3="),
            bMutate || bRequireDesired, ExpectedProtected) ||
        !Check(FPaths::IsUnderDirectory(Filename, FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())),
            TEXT("Fixed warehouse asset path is outside project Content")) || !ReadFingerprint(Filename, BeforeFile) ||
        (!ExpectedFile.IsEmpty() && !CompareFile(Filename, ExpectedFile))) { return false; }
    TStrongObjectPtr<UBlueprint> Blueprint(LoadObject<UBlueprint>(nullptr, *ObjectPath(WarehouseFactoryPackage)));
    USCS_Node* Node = nullptr;
    UHorizonInventorySlotBasedManagerComponent* Template = nullptr;
    const FSoftClassProperty* Property = nullptr;
    if (!WarehouseFactoryTarget(Blueprint.Get(), Node, Template, Property) ||
        !Check(!Blueprint->GetOutermost()->IsDirty(),
            TEXT("Warehouse asset is already dirty; refusing audit/mutation")))
    { return false; }
    const FSoftObjectPath DesiredPath(WarehouseFactoryClassPath);
    const FSoftObjectPath BeforeClass = Property->GetPropertyValue_InContainer(Template).ToSoftObjectPath();
    const bool bWasDesired = BeforeClass == DesiredPath;
    if (!Check(BeforeClass.IsNull() || bWasDesired,
        TEXT("Warehouse factory differs from the original null setting or exact desired native class")))
    { return false; }
    FString ProtectedBefore;
    if (!WarehouseFactoryProtectedState(Blueprint.Get(), Template, ProtectedBefore)) { return false; }
    const FString ProtectedDigest = WarehouseFactoryStateDigest(ProtectedBefore);
    UE_LOG(LogGridWeightUIAssets, Display,
        TEXT("GRID_UI_WAREHOUSE_FACTORY_FILE|Package=%s|Blake3=%s|ProtectedBlake3=%s|ProtectedChars=%d")
        TEXT("|Component=%s|NodeGuid=%s|Configured=%s|Desired=%s|DesiredAlreadySaved=%d"),
        WarehouseFactoryPackage, *BeforeFile, *ProtectedDigest, ProtectedBefore.Len(),
        *Template->GetPathName(), *Node->VariableGuid.ToString(), *BeforeClass.ToString(),
        WarehouseFactoryClassPath, bWasDesired);
    if (!Check(ExpectedProtected.IsEmpty() || ProtectedDigest.Equals(ExpectedProtected, ESearchCase::IgnoreCase),
        TEXT("Warehouse protected snapshot differs from the audited preimage")) ||
        !Check(!bRequireDesired || bWasDesired, TEXT("Required saved warehouse Grid item factory is absent")))
    { return false; }
    bool bChanged = false;
    int32 Writes = 0;
    FCompilerResultsLog Results;
    if (bMutate && !bWasDesired)
    {
        if (!CompareFile(Filename, BeforeFile)) { return false; }
        Blueprint->Modify();
        Template->Modify();
        Property->SetPropertyValue_InContainer(Template,
            FSoftObjectPtr(UHorizonInventoryGridBasedItemInstance::StaticClass()));
        bChanged = true;
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint.Get());
        FKismetEditorUtilities::CompileBlueprint(Blueprint.Get(),
            EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        FString ProtectedAfter;
        const bool bCompiled = !Results.NumErrors && Blueprint->Status != BS_Error && Blueprint->GeneratedClass;
        const bool bTargetValid = bCompiled && WarehouseFactoryTarget(Blueprint.Get(), Node, Template, Property);
        const bool bDesired = bTargetValid &&
            Property->GetPropertyValue_InContainer(Template).ToSoftObjectPath() == DesiredPath;
        const bool bProtected = bDesired && WarehouseFactoryProtectedState(Blueprint.Get(), Template, ProtectedAfter) &&
            ProtectedAfter == ProtectedBefore;
        const bool bFileUnchanged = CompareFile(Filename, BeforeFile);
        UE_LOG(LogGridWeightUIAssets, Display,
            TEXT("GRID_UI_WAREHOUSE_FACTORY_COMPILE|Success=%d|Errors=%d|Warnings=%d|TargetValid=%d")
            TEXT("|Desired=%d|ProtectedPreserved=%d|FileUnchanged=%d|ChangedInMemory=1|Writes=0"),
            bCompiled, Results.NumErrors,
            Results.NumWarnings, bTargetValid, bDesired, bProtected, bFileUnchanged);
        if (!Check(bCompiled && bTargetValid && bDesired && bProtected && bFileUnchanged,
            TEXT("Warehouse compile, exact target, protected state or file check failed; no save"))) { return false; }
        if (bSave)
        {
            FSavePackageArgs SaveArgs;
            SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
            SaveArgs.SaveFlags = SAVE_NoError;
            if (!CompareFile(Filename, ExpectedFile)) { return false; }
            UE_LOG(LogGridWeightUIAssets, Display,
                TEXT("GRID_UI_WAREHOUSE_FACTORY_SAVE|WriteAttempts=1|Package=%s"), WarehouseFactoryPackage);
            if (!Check(UPackage::SavePackage(Blueprint->GetOutermost(), Blueprint.Get(), *Filename, SaveArgs),
                TEXT("Warehouse save failed after one write attempt; inspect files without rollback")))
            {
                UE_LOG(LogGridWeightUIAssets, Error,
                    TEXT("GRID_UI_WAREHOUSE_FACTORY_AUDIT|Complete=0|ChangedInMemory=1|Writes=Unknown")
                    TEXT("|WriteAttempts=1|Mode=Apply"));
                return false;
            }
            ++Writes;
        }
    }
    FString ProtectedFinal, AfterFile;
    const bool bTargetValid = WarehouseFactoryTarget(Blueprint.Get(), Node, Template, Property);
    const FSoftObjectPath AfterClass = bTargetValid ?
        Property->GetPropertyValue_InContainer(Template).ToSoftObjectPath() : FSoftObjectPath();
    const bool bProtected = bTargetValid &&
        WarehouseFactoryProtectedState(Blueprint.Get(), Template, ProtectedFinal) && ProtectedFinal == ProtectedBefore;
    const bool bClassCorrect = bTargetValid && AfterClass == (bChanged || bWasDesired ? DesiredPath : BeforeClass);
    const bool bReadFile = ReadFingerprint(Filename, AfterFile);
    const bool bFileCorrect = bReadFile && (Writes == 1 ?
        !AfterFile.Equals(BeforeFile, ESearchCase::IgnoreCase) : AfterFile.Equals(BeforeFile, ESearchCase::IgnoreCase));
    const bool bComplete = bProtected && bClassCorrect && bFileCorrect;
    UE_LOG(LogGridWeightUIAssets, Display,
        TEXT("GRID_UI_WAREHOUSE_FACTORY_POSTFILE|Blake3=%s|ProtectedBlake3=%s|Configured=%s"),
        *AfterFile, bProtected ? *ProtectedDigest : TEXT("ProtectionFailed"), *AfterClass.ToString());
    UE_LOG(LogGridWeightUIAssets, Display,
        TEXT("GRID_UI_WAREHOUSE_FACTORY_AUDIT|Complete=%d|ChangedInMemory=%d|Writes=%d|Errors=%d|Warnings=%d")
        TEXT("|ProtectedPreserved=%d|FileCorrect=%d|Mode=%s|FreshAuditRequired=%d"), bComplete, bChanged, Writes,
        Results.NumErrors, Results.NumWarnings, bProtected, bFileCorrect,
        bSave ? TEXT("Apply") : bMutate ? TEXT("DryRun") : TEXT("Audit"), Writes != 0);
    return Check(bComplete,
        TEXT("Warehouse final preservation or file audit failed; retain evidence without rollback"));
}


enum class EGridUIAssetAuditMode : uint8 { Interaction, Parents, EquipmentCollision, EquipmentInput };

bool AuditInteraction(EGridUIAssetAuditMode Mode)
{
    const bool bParents = Mode == EGridUIAssetAuditMode::Parents;
    const bool bEquipmentCollision = Mode == EGridUIAssetAuditMode::EquipmentCollision;
    const bool bEquipmentInput = Mode == EGridUIAssetAuditMode::EquipmentInput;
    const bool bInteraction = Mode == EGridUIAssetAuditMode::Interaction;
    const TCHAR* const InteractionPackages[] = {
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/Inventory/UI/Widget/WBP_InventoryMenu_Warehouse_SlotBasedToGridBased"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/Inventory/Blueprint/BP_Inventory_Warehouse"),
        TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/UI/Widget/WBP_DemoHUD"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/Interact/Blueprint/Component/BP_InteractObjectComponent"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/Interact/Blueprint/Component/BP_InteractorComponent"),
        TEXT("/Game/_HorizonRPGDemo/_Character/Hero/_Base/Input/IMC_Hero_Base"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryPanel_GridBased"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryPanel_GridBased_Slot"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryPanel_GridBased_Item"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_Inventory_GridBased_ItemDetail"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventorySlotBased/UI/Widget/WBP_InventoryPanel_SlotBased"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventorySlotBased/UI/Widget/WBP_InventoryPanel_SlotBased_Slot"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventorySlotBased/UI/Widget/WBP_Inventory_SlotBased_ItemDetail"),
        TEXT("/Game/_HorizonRPGDemo/_Character/Hero/_Base/Blueprint/BP_Hero_Base"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryView_GridBased"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/WBP_InventoryMenu_GridBased_Backpack")
    };
    // Grid view/backpack inherit RPGDemoBase; HeroBase inherits CharacterBase.
    const TCHAR* const ParentPackages[] = {
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/_Base/UI/WBP_RPGDemoBase"),
        TEXT("/Game/_HorizonRPGDemo/_Character/Hero/Quinn/Blueprint/BP_Quinn_Player"),
        TEXT("/Game/_HorizonRPGDemo/_Character/_Base/Blueprint/BP_Character_Base")
    };
    const TCHAR* const CollisionPackages[] = {
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Equip/Weapon/Melee/BlackKnight/Blueprint/BP_WeaponItem_Melee_BlackKnight"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Equip/Weapon/Melee/_Base/Blueprint/BP_WeaponItem_Melee_Base"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Base/Blueprint/BP_GameItem_SkeletalMesh_Base"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Base/Blueprint/BP_GameItem_Base"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Equip/Backpack/SmallBackpack/Blueprint/BP_EquipItem_Misc_SmallBackpack"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Base/Blueprint/BP_GameItem_PaperSprite_Base"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/Interact/Blueprint/Component/BP_InteractObjectComponent"),
        TEXT("/Game/_HorizonRPGDemo/_Character/Hero/_Base/GA/GA_Hero_NormalAttack_Melee")
    };
    const TCHAR* const EquipmentInputPackages[] = {
        TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/UI/Widget/WBP_GameMenuHUD"),
        TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/UI/Widget/WBP_Demo_MenuToggleButton"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventorySlotBased/UI/Widget/WBP_InventoryMenu_SlotBased_Backpack"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventorySlotBased/UI/Widget/WBP_InventoryView_SlotBased"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/EquipItem/UI/Widget/WBP_EquipPanel_SlotBased"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/EquipItem/UI/Widget/WBP_EquipItemIcon_SlotBased"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/EquipItem/UI/Widget/WBP_EquipPanel_GridBased"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/EquipItem/UI/Widget/WBP_EquipItemIcon_GridBased")
    };
    const TCHAR* const* Packages = bParents ? ParentPackages : bEquipmentCollision ? CollisionPackages :
        bEquipmentInput ? EquipmentInputPackages : InteractionPackages;
    const int32 PackageCount = bParents ? UE_ARRAY_COUNT(ParentPackages) : bEquipmentCollision ? UE_ARRAY_COUNT(CollisionPackages) :
        bEquipmentInput ? UE_ARRAY_COUNT(EquipmentInputPackages) : UE_ARRAY_COUNT(InteractionPackages);
    constexpr int32 MaxPackageCount = UE_ARRAY_COUNT(InteractionPackages);
    static_assert(UE_ARRAY_COUNT(ParentPackages) <= MaxPackageCount &&
        UE_ARRAY_COUNT(CollisionPackages) <= MaxPackageCount && UE_ARRAY_COUNT(EquipmentInputPackages) <= MaxPackageCount);
    constexpr int32 InputMappingIndex = 5;
    constexpr int32 MaxGraphs = 64;
    constexpr int32 MaxNodes = 1024; // Total per fixed Blueprint, not per graph.
    constexpr int32 MaxPins = 32;
    constexpr int32 MaxLinks = 16;
    constexpr int32 MaxWidgets = 128;
    constexpr int32 MaxMappings = 128;
    FString Filenames[MaxPackageCount], Fingerprints[MaxPackageCount];
    for (int32 Index = 0; Index < PackageCount; ++Index)
    {
        Filenames[Index] = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(
            Packages[Index], FPackageName::GetAssetPackageExtension()));
        if (!Check(FPaths::IsUnderDirectory(Filenames[Index],
            FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())), TEXT("Interaction asset outside Content")) ||
            !ReadFingerprint(Filenames[Index], Fingerprints[Index])) { return false; }
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_INTERACTION_FILE|Asset=%d|Package=%s|Blake3=%s"),
            Index, Packages[Index], *Fingerprints[Index]);
    }
    bool bComplete = true;
    bool bPressedGraph = false;
    bool bStartedGraph = false;
    for (int32 Index = 0; Index < PackageCount; ++Index)
    {
        if (bInteraction && Index == InputMappingIndex) { continue; }
        TStrongObjectPtr<UBlueprint> Blueprint(LoadObject<UBlueprint>(nullptr, *ObjectPath(Packages[Index])));
        if (!Check(Blueprint.IsValid() && Blueprint->GetPathName() == ObjectPath(Packages[Index]),
            TEXT("Missing or redirected fixed interaction Blueprint"))) { bComplete = false; continue; }
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_INTERACTION_ASSET|Asset=%d|Parent=%s|Class=%s"),
            Index, *Safe(GetPathNameSafe(Blueprint->ParentClass)), *Safe(GetPathNameSafe(Blueprint->GeneratedClass)));
        FCompilerResultsLog Results;
        Results.bSilentMode = true;
        FKismetEditorUtilities::CompileBlueprint(Blueprint.Get(),
            EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        const bool bCompiled = !Results.NumErrors && Blueprint->Status != BS_Error && Blueprint->GeneratedClass;
        UE_LOG(LogGridWeightUIAssets, Display,
            TEXT("GRID_UI_INTERACTION_COMPILE|Asset=%d|Success=%d|Status=%d|Errors=%d|Warnings=%d|Messages=%d|LoggedMessages=%d|Writes=0"),
            Index, bCompiled, int32(Blueprint->Status), Results.NumErrors, Results.NumWarnings,
            Results.Messages.Num(), FMath::Min(Results.Messages.Num(), 16));
        for (int32 MessageIndex = 0; MessageIndex < FMath::Min(Results.Messages.Num(), 16); ++MessageIndex)
        {
            const auto& Message = Results.Messages[MessageIndex];
            UE_LOG(LogGridWeightUIAssets, Display,
                TEXT("GRID_UI_INTERACTION_COMPILE_MESSAGE|Asset=%d|Severity=%d|Message=%s"),
                Index, int32(Message->GetSeverity()), *Safe(Message->ToText().ToString()));
        }
        bComplete &= Check(bCompiled, TEXT("Fixed interaction Blueprint compile failed; no package saved"));
        if (bEquipmentCollision)
        {
            constexpr int32 MaxCollisionComponents = 64;
            constexpr int32 MaxCollisionChannels = 64;
            constexpr int32 MaxClassDepth = 16;
            UBlueprintGeneratedClass* Class = Cast<UBlueprintGeneratedClass>(Blueprint->GeneratedClass);
            const UObject* Defaults = Class ? Class->GetDefaultObject() : nullptr;
            const AActor* Actor = Cast<AActor>(Defaults);
            const FBoolProperty* ItemFlag = Class ? FindFProperty<FBoolProperty>(Class, TEXT("bItemEnableCollision")) : nullptr;
            UE_LOG(LogGridWeightUIAssets, Display,
                TEXT("GRID_UI_EQUIPMENT_COLLISION_DEFAULT|Asset=%d|Source=CDO|Actor=%d|ActorEnabled=%d|ItemFlagPresent=%d|ItemEnabled=%d"),
                Index, !!Actor, Actor && Actor->GetActorEnableCollision(), !!ItemFlag,
                Defaults && ItemFlag && ItemFlag->GetPropertyValue_InContainer(Defaults));
            const UScriptStruct* ResponseStruct = FindObject<UScriptStruct>(nullptr, TEXT("/Script/Engine.CollisionResponseContainer"));
            bComplete &= Check(ResponseStruct != nullptr, TEXT("Registered native collision response schema unavailable"));
            TSet<const UPrimitiveComponent*> Seen;
            int32 ComponentCount = 0;
            auto AuditPrimitive = [&](const UPrimitiveComponent* Primitive, const TCHAR* Source, const FString& Variable)
            {
                if (!Primitive || Seen.Contains(Primitive)) { return; }
                Seen.Add(Primitive);
                ++ComponentCount;
                if (ComponentCount > MaxCollisionComponents)
                { bComplete &= Check(false, TEXT("Equipment collision components exceed audit bound")); return; }
                TArray<FString> Responses;
                if (ResponseStruct)
                {
                    const FCollisionResponseContainer& Container = Primitive->GetCollisionResponseToChannels();
                    int32 Channels = 0;
                    for (TFieldIterator<FProperty> Field(ResponseStruct); Field; ++Field)
                    {
                        if (Channels >= MaxCollisionChannels)
                        { bComplete &= Check(false, TEXT("Native collision response fields exceed audit bound")); break; }
                        const FByteProperty* Response = CastField<FByteProperty>(*Field);
                        if (!Response) { bComplete &= Check(false, TEXT("Unexpected native collision response field type")); continue; }
                        ++Channels;
                        Responses.Add(Safe(Response->GetName()) + TEXT(":") +
                            FString::Printf(TEXT("%llu"), Response->GetUnsignedIntPropertyValue_InContainer(&Container)));
                    }
                }
                UE_LOG(LogGridWeightUIAssets, Display,
                    TEXT("GRID_UI_EQUIPMENT_COLLISION_COMPONENT|Asset=%d|Source=%s|Variable=%s|Object=%s|Class=%s|Enabled=%d|Profile=%s|ObjectType=%d|Overlap=%d|Responses=%s"),
                    Index, Source, *Safe(Variable), *Safe(Primitive->GetPathName()), *Safe(Primitive->GetClass()->GetPathName()),
                    int32(Primitive->GetCollisionEnabled()), *Safe(Primitive->GetCollisionProfileName().ToString()),
                    int32(Primitive->GetCollisionObjectType()), Primitive->GetGenerateOverlapEvents(), *FString::Join(Responses, TEXT(",")));
            };
            if (Actor)
            {
                TArray<UPrimitiveComponent*> Components;
                Actor->GetComponents(Components);
                bComplete &= Check(Components.Num() <= MaxCollisionComponents, TEXT("Native CDO components exceed audit bound"));
                for (int32 ComponentIndex = 0; ComponentIndex < FMath::Min(Components.Num(), MaxCollisionComponents); ++ComponentIndex)
                { AuditPrimitive(Components[ComponentIndex], TEXT("NativeCDO"), GetNameSafe(Components[ComponentIndex])); }
            }
            const FName CollisionNames[] = { TEXT("InteractObjectTrigger"), TEXT("Collision_MeleeTrace"), TEXT("Collision_AOE") };
            for (FName Name : CollisionNames)
            {
                const FObjectPropertyBase* Property = Class ? FindFProperty<FObjectPropertyBase>(Class, Name) : nullptr;
                const UPrimitiveComponent* Primitive = Defaults && Property && Property->ArrayDim == 1
                    ? Cast<UPrimitiveComponent>(Property->GetObjectPropertyValue_InContainer(Defaults)) : nullptr;
                UE_LOG(LogGridWeightUIAssets, Display,
                    TEXT("GRID_UI_EQUIPMENT_COLLISION_REFERENCE|Asset=%d|Source=CDOProperty|Name=%s|Present=%d|Available=%d"),
                    Index, *Name.ToString(), !!Property, !!Primitive);
                AuditPrimitive(Primitive, TEXT("CDOProperty"), Name.ToString());
            }
            int32 Depth = 0;
            for (UClass* Parent = Class; Parent; Parent = Parent->GetSuperClass())
            {
                if (Depth++ >= MaxClassDepth)
                { bComplete &= Check(false, TEXT("Equipment class ancestry exceeds audit bound")); break; }
                const UBlueprint* ParentBlueprint = Cast<UBlueprint>(Parent->ClassGeneratedBy);
                if (!ParentBlueprint || !ParentBlueprint->SimpleConstructionScript) { continue; }
                const auto& Nodes = ParentBlueprint->SimpleConstructionScript->GetAllNodes();
                bComplete &= Check(Nodes.Num() <= MaxCollisionComponents, TEXT("Equipment SCS nodes exceed audit bound"));
                for (int32 NodeIndex = 0; NodeIndex < FMath::Min(Nodes.Num(), MaxCollisionComponents); ++NodeIndex)
                {
                    const USCS_Node* Node = Nodes[NodeIndex];
                    if (!Node) { bComplete = false; continue; }
                    AuditPrimitive(Cast<UPrimitiveComponent>(Node->GetActualComponentTemplate(Class)),
                        TEXT("SCSTemplate"), Node->GetVariableName().ToString());
                }
            }
            UE_LOG(LogGridWeightUIAssets, Display,
                TEXT("GRID_UI_EQUIPMENT_COLLISION_CENSUS|Asset=%d|Components=%d|Limit=%d|Source=DefaultsOnly"),
                Index, ComponentCount, MaxCollisionComponents);
        }
        if (bInteraction && Index == 1)
        {
            const UClass* Class = Blueprint->GeneratedClass;
            const UObject* Defaults = Class ? Class->GetDefaultObject() : nullptr;
            const FProperty* Property = Class ? FindFProperty<FProperty>(Class, TEXT("InventoryType")) : nullptr;
            UEnum* Enum = nullptr;
            int64 Value = 0;
            if (const auto* EnumProperty = CastField<FEnumProperty>(Property))
            {
                if (Defaults && EnumProperty->GetUnderlyingProperty())
                {
                    Enum = EnumProperty->GetEnum();
                    Value = EnumProperty->GetUnderlyingProperty()->GetSignedIntPropertyValue(
                        EnumProperty->ContainerPtrToValuePtr<void>(Defaults));
                }
            }
            else if (const auto* ByteProperty = CastField<FByteProperty>(Property))
            {
                if (Defaults)
                {
                    Enum = ByteProperty->GetIntPropertyEnum();
                    Value = ByteProperty->GetSignedIntPropertyValue_InContainer(Defaults);
                }
            }
            const bool bValid = Defaults && Enum && Enum->IsValidEnumValue(Value);
            UE_LOG(LogGridWeightUIAssets, Display,
                TEXT("GRID_UI_INTERACTION_WAREHOUSE_DEFAULT|Source=CDO|Valid=%d|Class=%s|Property=InventoryType|Enum=%s|Value=%lld|Name=%s|Display=%s"),
                bValid, *Safe(GetPathNameSafe(Class)), *Safe(GetPathNameSafe(Enum)), Value,
                Enum ? *Safe(Enum->GetNameStringByValue(Value)) : TEXT("None"),
                Enum ? *Safe(Enum->GetDisplayNameTextByValue(Value).ToString()) : TEXT("None"));
            bComplete &= Check(bValid, TEXT("Fixed warehouse InventoryType is missing or not a valid reflected enum"));
        }
        if (const UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(Blueprint.Get()))
        {
            TArray<UWidget*> Widgets;
            if (WidgetBlueprint->WidgetTree) { WidgetBlueprint->WidgetTree->GetAllWidgets(Widgets); }
            bComplete &= Check(WidgetBlueprint->WidgetTree && (bParents || Widgets.Num() > 0) && Widgets.Num() <= MaxWidgets,
                TEXT("Interaction widget tree missing or exceeds audit bound"));
            UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_INTERACTION_WIDGETS|Asset=%d|Count=%d|Logged=%d"),
                Index, Widgets.Num(), FMath::Min(Widgets.Num(), MaxWidgets));
            for (int32 WidgetIndex = 0; WidgetIndex < FMath::Min(Widgets.Num(), MaxWidgets); ++WidgetIndex)
            {
                const UWidget* Widget = Widgets[WidgetIndex];
                if (!Widget) { bComplete = false; continue; }
                UE_LOG(LogGridWeightUIAssets, Display,
                    TEXT("GRID_UI_INTERACTION_TREE|Asset=%d|Name=%s|Class=%s|Parent=%s|Variable=%d|Button=%d|Visibility=%d"),
                    Index, *Safe(Widget->GetName()), *Safe(Widget->GetClass()->GetPathName()),
                    *Safe(GetNameSafe(Widget->GetParent())), Widget->bIsVariable,
                    Widget->IsA<UButton>(), int32(Widget->GetVisibility()));
            }
        }
        TArray<UEdGraph*> Graphs;
        Blueprint->GetAllGraphs(Graphs);
        int64 TotalNodes = 0;
        for (const UEdGraph* Graph : Graphs)
        { if (Graph) { TotalNodes += Graph->Nodes.Num(); } }
        bComplete &= Check(Graphs.Num() <= MaxGraphs && TotalNodes <= MaxNodes,
            TEXT("Interaction graph/node census exceeds audit bound"));
        UE_LOG(LogGridWeightUIAssets, Display,
            TEXT("GRID_UI_INTERACTION_GRAPHS|Asset=%d|Count=%d|Logged=%d|Nodes=%lld|GraphLimit=%d|NodeLimit=%d"),
            Index, Graphs.Num(), FMath::Min(Graphs.Num(), MaxGraphs), TotalNodes, MaxGraphs, MaxNodes);
        int32 NodeCount = 0;
        for (int32 GraphIndex = 0; GraphIndex < FMath::Min(Graphs.Num(), MaxGraphs); ++GraphIndex)
        {
            const UEdGraph* Graph = Graphs[GraphIndex];
            if (!Graph) { bComplete = false; continue; }
            bPressedGraph |= Index == 3 && Graph->GetFName() == TEXT("OnInteractPressed");
            bStartedGraph |= Index == 3 && Graph->GetFName() == TEXT("OnInteractStarted");
            UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_INTERACTION_GRAPH|Asset=%d|Name=%s|Nodes=%d"),
                Index, *Safe(Graph->GetName()), Graph->Nodes.Num());
            for (const UEdGraphNode* Node : Graph->Nodes)
            {
                if (NodeCount >= MaxNodes)
                { bComplete &= Check(false, TEXT("Interaction nodes exceed audit bound")); break; }
                ++NodeCount;
                if (!Node) { bComplete = false; continue; }
                UE_LOG(LogGridWeightUIAssets, Display,
                    TEXT("GRID_UI_INTERACTION_NODE|Asset=%d|Graph=%s|Id=%s|Class=%s|Title=%s|Pins=%d"),
                    Index, *Safe(Graph->GetName()), *Node->NodeGuid.ToString(),
                    *Safe(Node->GetClass()->GetPathName()),
                    *Safe(Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString()), Node->Pins.Num());
                if (const auto* Bound = Cast<UK2Node_ComponentBoundEvent>(Node))
                {
                    UE_LOG(LogGridWeightUIAssets, Display,
                        TEXT("GRID_UI_INTERACTION_BOUND_EVENT|Asset=%d|Node=%s|Component=%s|Delegate=%s|Owner=%s"),
                        Index, *Node->NodeGuid.ToString(), *Safe(Bound->GetComponentPropertyName().ToString()),
                        *Safe(Bound->DelegatePropertyName.ToString()), *Safe(GetPathNameSafe(Bound->DelegateOwnerClass)));
                }
                if (const auto* Call = Cast<UK2Node_CallFunction>(Node))
                {
                    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_INTERACTION_CALL|Asset=%d|Node=%s|Function=%s"),
                        Index, *Node->NodeGuid.ToString(), *Safe(Call->FunctionReference.GetMemberName().ToString()));
                }
                if (const auto* Event = Cast<UK2Node_Event>(Node))
                {
                    UE_LOG(LogGridWeightUIAssets, Display,
                        TEXT("GRID_UI_INTERACTION_EVENT|Asset=%d|Node=%s|Member=%s|Custom=%s"),
                        Index, *Node->NodeGuid.ToString(), *Safe(Event->EventReference.GetMemberName().ToString()),
                        *Safe(Event->CustomFunctionName.ToString()));
                }
                if (const FStructProperty* Key = FindFProperty<FStructProperty>(Node->GetClass(), TEXT("InputKey")))
                {
                    if (Key->Struct && Key->Struct->GetPathName() == TEXT("/Script/InputCore.Key"))
                    {
                        FString KeyText;
                        Key->ExportText_InContainer(0, KeyText, Node, nullptr, Blueprint.Get(), PPF_None);
                        bComplete &= Check(KeyText.Len() <= 256, TEXT("Interaction node key exceeds audit text bound"));
                        UE_LOG(LogGridWeightUIAssets, Display,
                            TEXT("GRID_UI_INTERACTION_NODE_KEY|Asset=%d|Node=%s|Property=InputKey|Key=%s"),
                            Index, *Node->NodeGuid.ToString(), *Safe(KeyText));
                    }
                }
                bComplete &= Check(Node->Pins.Num() <= MaxPins, TEXT("Interaction node pins exceed audit bound"));
                for (int32 PinIndex = 0; PinIndex < FMath::Min(Node->Pins.Num(), MaxPins); ++PinIndex)
                {
                    const UEdGraphPin* Pin = Node->Pins[PinIndex];
                    if (!Pin) { bComplete = false; continue; }
                    bComplete &= Check(Pin->LinkedTo.Num() <= MaxLinks, TEXT("Interaction pin links exceed audit bound"));
                    TArray<FString> Links;
                    for (int32 LinkIndex = 0; LinkIndex < FMath::Min(Pin->LinkedTo.Num(), MaxLinks); ++LinkIndex)
                    {
                        const UEdGraphPin* Link = Pin->LinkedTo[LinkIndex];
                        if (!Link || !Link->GetOwningNode() || !Link->GetOwningNode()->GetGraph())
                        { bComplete = false; continue; }
                        Links.Add(Safe(Link->GetOwningNode()->GetGraph()->GetName()) + TEXT(":") +
                            Link->GetOwningNode()->NodeGuid.ToString() + TEXT(":") + Safe(Link->PinName.ToString()));
                    }
                    const FString DefaultText = Pin->DefaultTextValue.ToString();
                    bComplete &= Check(Pin->DefaultValue.Len() <= 256 && DefaultText.Len() <= 256,
                        TEXT("Interaction pin default exceeds audit text bound"));
                    Links.Sort();
                    UE_LOG(LogGridWeightUIAssets, Display,
                        TEXT("GRID_UI_INTERACTION_PIN|Asset=%d|Node=%s|Name=%s|Direction=%d|Type=%s|SubType=%s|Object=%s|Default=%s|DefaultText=%s|DefaultChars=%d|DefaultTextChars=%d|Links=%s"),
                        Index, *Node->NodeGuid.ToString(), *Safe(Pin->PinName.ToString()), int32(Pin->Direction),
                        *Safe(Pin->PinType.PinCategory.ToString()), *Safe(GetPathNameSafe(Pin->PinType.PinSubCategoryObject.Get())),
                        *Safe(GetPathNameSafe(Pin->DefaultObject.Get())), *Safe(Pin->DefaultValue), *Safe(DefaultText),
                        Pin->DefaultValue.Len(), DefaultText.Len(), *FString::Join(Links, TEXT(",")));
                }
            }
        }
    }
    if (bInteraction)
    {
        TStrongObjectPtr<UObject> Context(LoadObject<UObject>(nullptr, *ObjectPath(Packages[InputMappingIndex])));
        if (!Check(Context.IsValid() && Context->GetPathName() == ObjectPath(Packages[InputMappingIndex]) &&
            Context->GetClass()->GetPathName() == TEXT("/Script/EnhancedInput.InputMappingContext"),
            TEXT("Missing, redirected or unexpected fixed Hero input mapping context"))) { bComplete = false; }
        else
        {
            const FStructProperty* Defaults = FindFProperty<FStructProperty>(Context->GetClass(), TEXT("DefaultKeyMappings"));
            const FArrayProperty* Mappings = Defaults && Defaults->Struct && Defaults->Struct->GetPathName() ==
                TEXT("/Script/EnhancedInput.InputMappingContextMappingData")
                ? FindFProperty<FArrayProperty>(Defaults->Struct, TEXT("Mappings")) : nullptr;
            const FStructProperty* Mapping = Mappings ? CastField<FStructProperty>(Mappings->Inner) : nullptr;
            const FObjectPropertyBase* Action = Mapping ? FindFProperty<FObjectPropertyBase>(Mapping->Struct, TEXT("Action")) : nullptr;
            const FStructProperty* Key = Mapping ? FindFProperty<FStructProperty>(Mapping->Struct, TEXT("Key")) : nullptr;
            if (!Check(Mapping && Mapping->Struct && Mapping->Struct->GetPathName() == TEXT("/Script/EnhancedInput.EnhancedActionKeyMapping") &&
                Action && Action->PropertyClass && Action->PropertyClass->GetPathName() == TEXT("/Script/EnhancedInput.InputAction") &&
                Key && Key->Struct && Key->Struct->GetPathName() == TEXT("/Script/InputCore.Key"),
                TEXT("Hero IMC DefaultKeyMappings.Mappings reflection schema differs"))) { bComplete = false; }
            else
            {
                const void* DefaultsData = Defaults->ContainerPtrToValuePtr<void>(Context.Get());
                FScriptArrayHelper Array(Mappings, Mappings->ContainerPtrToValuePtr<void>(DefaultsData));
                bComplete &= Check(Array.Num() > 0 && Array.Num() <= MaxMappings, TEXT("Hero IMC mappings are empty or exceed audit bound"));
                UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_INTERACTION_MAPPINGS|Count=%d|Logged=%d|Source=DefaultKeyMappings.Mappings"),
                    Array.Num(), FMath::Min(Array.Num(), MaxMappings));
                for (int32 Index = 0; Index < FMath::Min(Array.Num(), MaxMappings); ++Index)
                {
                    const void* Data = Array.GetRawPtr(Index);
                    FString KeyText;
                    Key->ExportText_InContainer(0, KeyText, Data, nullptr, Context.Get(), PPF_None);
                    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_INTERACTION_MAPPING|Index=%d|Action=%s|Key=%s"), Index,
                        *Safe(GetPathNameSafe(Action->GetObjectPropertyValue_InContainer(Data))), *Safe(KeyText));
                }
            }
        }
        bComplete &= Check(bPressedGraph && bStartedGraph, TEXT("Fixed interaction object component routing graphs are missing"));
    }
    bool bUnchanged = true;
    for (int32 Index = 0; Index < PackageCount; ++Index)
    { bUnchanged &= CompareFile(Filenames[Index], Fingerprints[Index]); }
    UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_INTERACTION_AUDIT|Complete=%d|Unchanged=%d|Assets=%d|Writes=0|Mode=%s"),
        bComplete, bUnchanged, PackageCount, bParents ? TEXT("Parents") : bEquipmentCollision ? TEXT("EquipmentCollision") :
        bEquipmentInput ? TEXT("EquipmentInput") : TEXT("Interaction"));
    return bComplete && bUnchanged;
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
    const bool bApplyDefaults = FParse::Param(*Params, TEXT("ApplyDefaults"));
    const bool bRequireAuthored = FParse::Param(*Params, TEXT("RequireAuthored"));
    const bool bAuditInteraction = FParse::Param(*Params, TEXT("AuditInteraction"));
    const bool bAuditInteractionParents = FParse::Param(*Params, TEXT("AuditInteractionParents"));
    const bool bAuditEquipmentCollision = FParse::Param(*Params, TEXT("AuditEquipmentCollision"));
    const bool bAuditEquipmentInput = FParse::Param(*Params, TEXT("AuditEquipmentInput"));
    const int32 AuditModes = int32(bAuditInteraction) + int32(bAuditInteractionParents) +
        int32(bAuditEquipmentCollision) + int32(bAuditEquipmentInput);
    const bool bAuditGridViewBinding = FParse::Param(*Params, TEXT("AuditGridViewBinding"));
    const bool bDryRunGridViewBinding = FParse::Param(*Params, TEXT("DryRunGridViewBinding"));
    const bool bApplyGridViewBinding = FParse::Param(*Params, TEXT("ApplyGridViewBinding"));
    const bool bRequireGridViewBinding = FParse::Param(*Params, TEXT("RequireGridViewBinding"));
    const int32 GridViewModes = int32(bAuditGridViewBinding) + int32(bDryRunGridViewBinding) + int32(bApplyGridViewBinding);
    const bool bAuditWarehouseFactory = FParse::Param(*Params, TEXT("AuditWarehouseFactory"));
    const bool bDryRunWarehouseFactory = FParse::Param(*Params, TEXT("DryRunWarehouseFactory"));
    const bool bApplyWarehouseFactory = FParse::Param(*Params, TEXT("ApplyWarehouseFactory"));
    const bool bRequireWarehouseFactory = FParse::Param(*Params, TEXT("RequireWarehouseFactory"));
    const int32 WarehouseModes = int32(bAuditWarehouseFactory) + int32(bDryRunWarehouseFactory) +
        int32(bApplyWarehouseFactory);
    if (WarehouseModes > 0)
    {
        if (!Check(WarehouseModes == 1 && GridViewModes == 0 && !bRequireGridViewBinding && AuditModes == 0 &&
            !bApply && !bApplyDefaults && !bRequireAuthored &&
            (!bRequireWarehouseFactory || bAuditWarehouseFactory),
            TEXT("Warehouse factory flags are exclusive; RequireWarehouseFactory requires its read-only audit")))
        { return 1; }
        return AuditOrRepairWarehouseFactory(Params, bDryRunWarehouseFactory || bApplyWarehouseFactory,
            bApplyWarehouseFactory, bRequireWarehouseFactory) ? 0 : 1;
    }
    if (!Check(!bRequireWarehouseFactory, TEXT("RequireWarehouseFactory requires AuditWarehouseFactory")))
    { return 1; }
    if (GridViewModes > 0)
    {
        if (!Check(GridViewModes == 1 && AuditModes == 0 && !bApply && !bApplyDefaults && !bRequireAuthored &&
            (!bRequireGridViewBinding || bAuditGridViewBinding),
            TEXT("Grid view binding flags are exclusive; RequireGridViewBinding requires its read-only audit"))) { return 1; }
        return AuditOrRepairGridViewBinding(Params, bDryRunGridViewBinding || bApplyGridViewBinding,
            bApplyGridViewBinding, bRequireGridViewBinding) ? 0 : 1;
    }
    if (!Check(!bRequireGridViewBinding, TEXT("RequireGridViewBinding requires AuditGridViewBinding"))) { return 1; }
    if (AuditModes > 0)
    {
        if (!Check(!bApply && !bApplyDefaults && !bRequireAuthored && AuditModes == 1,
            TEXT("Asset audit flags are exclusive read-only modes"))) { return 1; }
        const EGridUIAssetAuditMode Mode = bAuditInteractionParents ? EGridUIAssetAuditMode::Parents :
            bAuditEquipmentCollision ? EGridUIAssetAuditMode::EquipmentCollision :
            bAuditEquipmentInput ? EGridUIAssetAuditMode::EquipmentInput : EGridUIAssetAuditMode::Interaction;
        return AuditInteraction(Mode) ? 0 : 1;
    }
    if (!Check(!(bApply && bApplyDefaults), TEXT("Apply and ApplyDefaults are separate modes"))) { return 1; }
    if (!Check(!(bRequireAuthored && (bApply || bApplyDefaults)), TEXT("RequireAuthored is a read-only audit mode")))
    { return 1; }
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
    if (!AuditOrApplyDefaults(Params, bApplyDefaults)) { return 1; }
    if (bApplyDefaults) { return 0; }
    UWidgetBlueprint* Panel = Assets[0].Get();
    UWidgetTree* Tree = Panel->WidgetTree;
    const FName GuidNames[] = { LayoutName, FooterNames[0], FooterNames[1] };
    for (FName Name : GuidNames)
    {
        const FGuid* Guid = Panel->WidgetVariableNameToGuidMap.Find(Name);
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_GUID|Name=%s|Present=%d|Valid=%d|Guid=%s"),
            *Name.ToString(), !!Guid, Guid && Guid->IsValid(), Guid ? *Guid->ToString() : TEXT("None"));
    }
    const bool bAuthored = AuthoredLayout(Panel, Style);
    if (!bApply || bAuthored)
    {
        UE_LOG(LogGridWeightUIAssets, Display, TEXT("GRID_UI_AUDIT|Authored=%d|Writes=0"), bAuthored);
        if (!Check(!bRequireAuthored || bAuthored, TEXT("Required authored panel layout/GUIDs are incomplete")) ||
            !CompileFixedWidgets(Assets)) { return 1; }
        if (bAuthored && (!Check(AuthoredLayout(Panel, Style), TEXT("Authored panel layout/GUIDs changed during compile")) ||
            !NativeFooterBindingsValid(Panel))) { return 1; }
        return 0;
    }
    TArray<UWidget*> Widgets;
    Tree->GetAllWidgets(Widgets);
    if (!Check(!Panel->GetOutermost()->IsDirty() && PanelWidgetGuidsValid(Panel) && Widgets.Num() == 4 &&
        OriginalOverlay(Cast<UOverlay>(Tree->RootWidget), Tree) && !Tree->RootWidget->GetParent() &&
        !Panel->WidgetVariableNameToGuidMap.Contains(LayoutName) &&
        !Panel->WidgetVariableNameToGuidMap.Contains(FooterNames[0]) &&
        !Panel->WidgetVariableNameToGuidMap.Contains(FooterNames[1]) &&
        !FindObject<UWidget>(Tree, *LayoutName.ToString()) &&
        !FindObject<UWidget>(Tree, *FooterNames[0].ToString()) &&
        !FindObject<UWidget>(Tree, *FooterNames[1].ToString()),
        TEXT("Unexpected/dirty panel layout, GUIDs or existing footer; refusing mutation"))) { return 1; }
    if (!CompareFile(Filename, Expected)) { return 1; }
    Panel->Modify();
    Tree->Modify();
    UWidget* Overlay = Tree->RootWidget;
    UVerticalBox* Layout = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), LayoutName);
    Tree->RootWidget = Layout;
    Panel->OnVariableAdded(Layout->GetFName());
    Layout->AddChildToVerticalBox(Overlay)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    for (FName Name : FooterNames)
    {
        UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
        Panel->OnVariableAdded(Text->GetFName());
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
    if (!Check(PanelWidgetGuidsValid(Panel), TEXT("Panel widget GUIDs are incomplete or duplicated; no compile/save")))
    { return 1; }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Panel);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Panel,
        EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    if (!Check(!Results.NumErrors && Panel->Status != BS_Error && Panel->GeneratedClass && AuthoredLayout(Panel, Style),
        TEXT("Panel compile/layout validation failed; no package saved")) || !NativeFooterBindingsValid(Panel) ||
        !CompareFile(Filename, Expected))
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
