#include "Commandlet/HorizonWeightDemoAssetsCommandlet.h"

#include "GameFramework/HorizonWeightDemoGameMode.h"
#include "GameFramework/HorizonWeightDemoHUD.h"
#include "GameFramework/HorizonWeightDemoInventoryActor.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Component/HorizonInventoryWeightBasedManagerComponent.h"
#include "DataRegistry.h"
#include "DataRegistrySource_DataTable.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/SpectatorPawn.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogWeightDemoAssets, Log, All);

namespace
{
enum EWeightDemoPackage : int32 { ItemTable, ItemRegistry, HUD, GameMode, Map, PackageCount };

const TCHAR* const PackageNames[PackageCount] = {
    TEXT("/Game/_HorizonRPGWeightDemo/Data/DT_WeightDemoItems"),
    TEXT("/Game/_HorizonRPGWeightDemo/Data/DR_WeightDemoItems"),
    TEXT("/Game/_HorizonRPGWeightDemo/Blueprint/BP_WeightDemoHUD"),
    TEXT("/Game/_HorizonRPGWeightDemo/Blueprint/BP_WeightDemoGameMode"),
    TEXT("/Game/_HorizonRPGWeightDemo/Map/L_WeightDemo")
};

const FName RegistryType(TEXT("DR_WeightDemo"));
const FName BagContents(TEXT("BagContents"));

struct FWeightDemoAssets
{
    TStrongObjectPtr<UDataTable> Table;
    TStrongObjectPtr<UDataRegistry> Registry;
    TStrongObjectPtr<UBlueprint> HUDBlueprint;
    TStrongObjectPtr<UBlueprint> GameModeBlueprint;
    TStrongObjectPtr<UWorld> World;

    ~FWeightDemoAssets()
    {
        // Release initialized world subsystems before the strong reference, on success and failure.
        if (World.IsValid() && World->IsInitialized()) { World->DestroyWorld(false); }
        World.Reset();
    }
};

FString ObjectPath(int32 Index)
{
    const FString PackageName(PackageNames[Index]);
    return PackageName + TEXT(".") + FPackageName::GetLongPackageAssetName(PackageName);
}

FString PackageFilename(int32 Index)
{
    return FPackageName::LongPackageNameToFilename(PackageNames[Index], Index == Map
        ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension());
}

bool Check(bool bCondition, const FString& Error)
{
    if (!bCondition) { UE_LOG(LogWeightDemoAssets, Error, TEXT("%s"), *Error); }
    return bCondition;
}

bool CheckPackagePaths(bool bApply)
{
    const FString ContentDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
    for (int32 Index = 0; Index < PackageCount; ++Index)
    {
        const FString Filename = FPaths::ConvertRelativePathToFull(PackageFilename(Index));
        if (!Check(FPaths::IsUnderDirectory(Filename, ContentDirectory),
            FString::Printf(TEXT("Package is outside project Content: %s"), *Filename))) { return false; }
        if (bApply)
        {
            // Refuse existing or partial authoring, including alternate headers and bulk sidecars.
            const FString Stem = FPaths::ChangeExtension(Filename, TEXT(""));
            const TCHAR* Extensions[] = {
                TEXT("uasset"), TEXT("umap"), TEXT("uexp"), TEXT("ubulk"), TEXT("uptnl")
            };
            for (const TCHAR* Extension : Extensions)
            {
                if (!Check(!IFileManager::Get().FileExists(*FPaths::SetExtension(Stem, Extension)),
                    FString::Printf(TEXT("Apply refuses an existing package file: %s.%s"), *Stem, Extension)))
                { return false; }
            }
            if (!Check(!FPackageName::DoesPackageExist(PackageNames[Index]) &&
                !FindPackage(nullptr, PackageNames[Index]),
                FString::Printf(TEXT("Apply refuses an existing/loaded package: %s"), PackageNames[Index])))
            { return false; }
        }
        else if (!Check(IFileManager::Get().FileExists(*Filename),
            FString::Printf(TEXT("Saved package is missing: %s"), *Filename))) { return false; }
    }
    return true;
}

FHorizonGameItemTableRow MakeRow(FName RowName)
{
    FHorizonGameItemTableRow Row;
    Row.bAutoCreateGameItemActor = false;
    Row.MaxStackAmount = RowName == TEXT("CanvasBag") ? 1 : 99;
    Row.Title = FText::FromName(RowName);
    FHorizonInventoryWeightTableRowFragment Weight;
    Weight.UnitWeightUnits = RowName == TEXT("Cargo") ? 1000000 : 250000;
    Row.InventoryDataFragments.Add(FInstancedStruct::Make(Weight));
    if (RowName == TEXT("CanvasBag"))
    {
        FHorizonInventoryOwnedContainerDefinition Container;
        Container.ContainerKey = BagContents;
        Container.Layout = EHorizonInventoryOwnedContainerLayout::Slot;
        Container.Capacity = 8;
        Container.WeightPolicy.bEnabled = true;
        Container.WeightPolicy.bHasLimit = true;
        Container.WeightPolicy.MaxWeightUnits = 5000000;
        FHorizonInventoryContainerTableRowFragment Fragment;
        Fragment.OwnedContainers.Add(Container);
        Row.InventoryDataFragments.Add(FInstancedStruct::Make(Fragment));
    }
    return Row;
}

TArray<FHorizonWeightDemoSeedItem> MakeSeeds(EHorizonWeightDemoInventoryRole Role)
{
    TArray<FHorizonWeightDemoSeedItem> Seeds;
    if (Role == EHorizonWeightDemoInventoryRole::Source)
    {
        FHorizonWeightDemoSeedItem Bag;
        Bag.RowName = TEXT("CanvasBag");
        Bag.Amount = 1;
        FHorizonWeightDemoSeedContent Contents;
        Contents.ContainerKey = BagContents;
        Contents.RowName = TEXT("Cargo");
        Contents.Amount = 5;
        Bag.Contents.Add(Contents);
        Seeds.Add(Bag);
        FHorizonWeightDemoSeedItem Cargo;
        Cargo.RowName = TEXT("Cargo");
        Cargo.Amount = 1;
        Seeds.Add(Cargo);
    }
    FHorizonWeightDemoSeedItem Quarter;
    Quarter.RowName = TEXT("QuarterMass");
    Quarter.Amount = Role == EHorizonWeightDemoInventoryRole::Source ? 1 : 2;
    Seeds.Add(Quarter);
    return Seeds;
}

bool VerifyTable(const UDataTable* Table)
{
    if (!Check(Table->GetClass() == UDataTable::StaticClass() &&
        Table->RowStruct == FHorizonGameItemTableRow::StaticStruct() && Table->GetRowNames().Num() == 3,
        TEXT("Item table must contain exactly three FHorizonGameItemTableRow rows"))) { return false; }
    const FName RowNames[] = { TEXT("CanvasBag"), TEXT("Cargo"), TEXT("QuarterMass") };
    for (FName RowName : RowNames)
    {
        const FHorizonGameItemTableRow* Row = Table->FindRow<FHorizonGameItemTableRow>(RowName,
            TEXT("Weight Demo asset audit"), false);
        const FHorizonGameItemTableRow Expected = MakeRow(RowName);
        if (!Check(Row && FHorizonGameItemTableRow::StaticStruct()->CompareScriptStruct(Row, &Expected, 0),
            FString::Printf(TEXT("Item row defaults differ: %s"), *RowName.ToString()))) { return false; }
    }
    return true;
}

bool VerifyRegistry(const UDataRegistry* Registry, const UDataTable* Table)
{
    const auto& Sources = Registry->GetDataSources();
    if (!Check(Registry->GetClass() == UDataRegistry::StaticClass() && Registry->GetRegistryType() == RegistryType &&
        Registry->GetItemStruct() == FHorizonGameItemTableRow::StaticStruct() && Sources.Num() == 1,
        TEXT("Registry type, item struct or saved DataSources differs"))) { return false; }
    const UDataRegistrySource_DataTable* Source = Cast<UDataRegistrySource_DataTable>(Sources[0]);
    return Check(Source && Source->GetClass() == UDataRegistrySource_DataTable::StaticClass() &&
        Source->GetOuter() == Registry && !Source->HasAnyFlags(RF_Transient) &&
        Source->SourceTable.ToSoftObjectPath() == FSoftObjectPath(Table) && Source->TableRules.bPrecacheTable &&
        Source->TableRules.CachedTableKeepSeconds == -1.0f,
        TEXT("Registry must own a persistent precached source pointing to the exact item table"));
}

bool VerifyBlueprint(UBlueprint* Blueprint, UClass* ParentClass)
{
    return Check(Blueprint->ParentClass == ParentClass && Blueprint->GeneratedClass &&
        Blueprint->GeneratedClass->IsChildOf(ParentClass) && Blueprint->Status != BS_Error &&
        Blueprint->GeneratedClass->GetDefaultObject(),
        FString::Printf(TEXT("Blueprint parent, generated class or defaults invalid: %s"), *Blueprint->GetPathName()));
}

bool VerifyHUDDefaults(const UBlueprint* Blueprint)
{
    const AHorizonWeightDemoHUD* Defaults = Cast<AHorizonWeightDemoHUD>(Blueprint->GeneratedClass->GetDefaultObject());
    const AHorizonWeightDemoHUD* Expected = GetDefault<AHorizonWeightDemoHUD>();
    return Check(Defaults && Defaults->Heading.ToString() == Expected->Heading.ToString() &&
        Defaults->Margin == Expected->Margin && Defaults->TextScale == Expected->TextScale &&
        Defaults->BackgroundColor == Expected->BackgroundColor && Defaults->PanelColor == Expected->PanelColor &&
        Defaults->TextColor == Expected->TextColor && Defaults->AccentColor == Expected->AccentColor,
        TEXT("HUD Blueprint presentation defaults differ from the authored native defaults"));
}

bool VerifyActor(const AHorizonWeightDemoInventoryActor* Actor, UDataRegistry* Registry)
{
    const bool bSource = Actor->InventoryRole == EHorizonWeightDemoInventoryRole::Source;
    const TArray<FHorizonWeightDemoSeedItem> Expected = MakeSeeds(Actor->InventoryRole);
    const UHorizonInventoryBaseManagerComponent* Inventory = Actor->GetInventory();
    if (!Check(Actor->GetClass() == AHorizonWeightDemoInventoryActor::StaticClass() &&
        Inventory && Inventory->GetClass() == UHorizonInventoryWeightBasedManagerComponent::StaticClass() &&
        Inventory->GetOwner() == Actor &&
        Actor->ItemRegistry.ToSoftObjectPath() == FSoftObjectPath(Registry) &&
        Actor->MaxWeightUnits == (bSource ? 12000000 : 6000000) &&
        Actor->InventoryTitle.ToString() == (bSource ? TEXT("Source inventory") : TEXT("Target inventory")) &&
        Actor->InitialItems.Num() == Expected.Num(),
        FString::Printf(TEXT("Inventory actor authored defaults differ: %s"), *Actor->GetPathName()))) { return false; }
    for (int32 Index = 0; Index < Expected.Num(); ++Index)
    {
        if (!Check(FHorizonWeightDemoSeedItem::StaticStruct()->CompareScriptStruct(
            &Actor->InitialItems[Index], &Expected[Index], 0),
            FString::Printf(TEXT("Inventory actor seed differs: %s index %d"), *Actor->GetPathName(), Index)))
        { return false; }
    }
    return true;
}

bool VerifyAssets(const FWeightDemoAssets& Assets)
{
    UObject* Objects[PackageCount] = { Assets.Table.Get(), Assets.Registry.Get(), Assets.HUDBlueprint.Get(),
        Assets.GameModeBlueprint.Get(), Assets.World.Get() };
    for (int32 Index = 0; Index < PackageCount; ++Index)
    {
        if (!Check(Objects[Index] && Objects[Index]->GetPathName() == ObjectPath(Index),
            FString::Printf(TEXT("Missing or redirected object: %s"), *ObjectPath(Index)))) { return false; }
    }
    if (!VerifyTable(Assets.Table.Get()) || !VerifyRegistry(Assets.Registry.Get(), Assets.Table.Get()) ||
        !VerifyBlueprint(Assets.HUDBlueprint.Get(), AHorizonWeightDemoHUD::StaticClass()) ||
        !VerifyBlueprint(Assets.GameModeBlueprint.Get(), AHorizonWeightDemoGameMode::StaticClass()) ||
        !VerifyHUDDefaults(Assets.HUDBlueprint.Get())) { return false; }
    const AHorizonWeightDemoGameMode* Defaults = Cast<AHorizonWeightDemoGameMode>(
        Assets.GameModeBlueprint->GeneratedClass->GetDefaultObject());
    if (!Check(Defaults && Defaults->HUDClass == Assets.HUDBlueprint->GeneratedClass &&
        Defaults->DefaultPawnClass == ASpectatorPawn::StaticClass(),
        TEXT("GameMode Blueprint defaults must use the authored HUD Blueprint and SpectatorPawn"))) { return false; }
    UWorld* World = Assets.World.Get();
    AWorldSettings* Settings = World->GetWorldSettings(false, false);
    if (!Check(World->GetClass() == UWorld::StaticClass() && Settings &&
        Settings->DefaultGameMode == Assets.GameModeBlueprint->GeneratedClass &&
        World->PersistentLevel && !World->PersistentLevel->IsUsingExternalActors() &&
        !World->PersistentLevel->MapBuildData && World->GetOutermost()->GetExternalPackages().IsEmpty() &&
        !World->GetWorldPartition() && World->GetStreamingLevels().IsEmpty(),
        TEXT("Map must use the authored GameMode and one level without partition/external/build-data packages")))
    { return false; }
    int32 SourceCount = 0;
    int32 TargetCount = 0;
    for (AActor* Actor : World->PersistentLevel->Actors)
    {
        const AHorizonWeightDemoInventoryActor* Inventory = Cast<AHorizonWeightDemoInventoryActor>(Actor);
        if (!Inventory) { continue; }
        if (!VerifyActor(Inventory, Assets.Registry.Get())) { return false; }
        if (Inventory->InventoryRole == EHorizonWeightDemoInventoryRole::Source) { ++SourceCount; }
        else if (Inventory->InventoryRole == EHorizonWeightDemoInventoryRole::Target) { ++TargetCount; }
        else { return Check(false, TEXT("Map inventory actor has an unknown role")); }
    }
    return Check(SourceCount == 1 && TargetCount == 1,
        TEXT("Map must contain exactly one Source and one different Target inventory actor"));
}

bool LoadAssets(FWeightDemoAssets& Assets)
{
    Assets.Table.Reset(LoadObject<UDataTable>(nullptr, *ObjectPath(ItemTable)));
    Assets.Registry.Reset(LoadObject<UDataRegistry>(nullptr, *ObjectPath(ItemRegistry)));
    Assets.HUDBlueprint.Reset(LoadObject<UBlueprint>(nullptr, *ObjectPath(HUD)));
    Assets.GameModeBlueprint.Reset(LoadObject<UBlueprint>(nullptr, *ObjectPath(GameMode)));
    Assets.World.Reset(LoadObject<UWorld>(nullptr, *ObjectPath(Map)));
    return VerifyAssets(Assets);
}

bool ConfigureRegistry(UDataRegistry* Registry, UDataTable* Table)
{
    FNameProperty* TypeProperty = FindFProperty<FNameProperty>(UDataRegistry::StaticClass(), TEXT("RegistryType"));
    FObjectPropertyBase* StructProperty = FindFProperty<FObjectPropertyBase>(
        UDataRegistry::StaticClass(), TEXT("ItemStruct"));
    FArrayProperty* SourcesProperty = FindFProperty<FArrayProperty>(UDataRegistry::StaticClass(), TEXT("DataSources"));
    FObjectPropertyBase* InnerProperty = SourcesProperty
        ? CastField<FObjectPropertyBase>(SourcesProperty->Inner) : nullptr;
    if (!Check(TypeProperty && StructProperty && StructProperty->PropertyClass == UScriptStruct::StaticClass() &&
        InnerProperty && InnerProperty->PropertyClass == UDataRegistrySource::StaticClass(),
        TEXT("DataRegistry saved property layout is unsupported; no packages were saved"))) { return false; }
    TypeProperty->SetPropertyValue_InContainer(Registry, RegistryType);
    StructProperty->SetObjectPropertyValue_InContainer(Registry, FHorizonGameItemTableRow::StaticStruct());
    UDataRegistrySource_DataTable* Source = NewObject<UDataRegistrySource_DataTable>(
        Registry, TEXT("WeightDemoTableSource"), RF_Transactional);
    FDataRegistrySource_DataTableRules Rules;
    Rules.bPrecacheTable = true;
    Rules.CachedTableKeepSeconds = -1.0f;
    Source->SetSourceTable(TSoftObjectPtr<UDataTable>(Table), Rules);
    auto* Sources = SourcesProperty->ContainerPtrToValuePtr<TArray<TObjectPtr<UDataRegistrySource>>>(Registry);
    Sources->Reset();
    Sources->Add(Source);
    return VerifyRegistry(Registry, Table);
}

bool CompileBlueprint(UBlueprint* Blueprint)
{
    if (!Check(Blueprint != nullptr, TEXT("Blueprint creation failed"))) { return false; }
    FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Blueprint,
        EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    return Check(!Results.NumErrors && Blueprint->Status != BS_Error && Blueprint->GeneratedClass,
        FString::Printf(TEXT("Blueprint compilation/default generation failed: %s"), *Blueprint->GetPathName()));
}

bool CreateAssets(FWeightDemoAssets& Assets)
{
    UPackage* Packages[PackageCount];
    for (int32 Index = 0; Index < PackageCount; ++Index)
    {
        Packages[Index] = CreatePackage(PackageNames[Index]);
        if (!Check(Packages[Index] != nullptr, FString::Printf(TEXT("Package creation failed: %s"),
            PackageNames[Index]))) { return false; }
    }
    constexpr EObjectFlags AssetFlags = RF_Public | RF_Standalone | RF_Transactional;
    Assets.Table.Reset(NewObject<UDataTable>(Packages[ItemTable],
        *FPackageName::GetLongPackageAssetName(PackageNames[ItemTable]), AssetFlags));
    Assets.Table->RowStruct = FHorizonGameItemTableRow::StaticStruct();
    for (FName RowName : { FName(TEXT("CanvasBag")), FName(TEXT("Cargo")), FName(TEXT("QuarterMass")) })
    { Assets.Table->AddRow(RowName, MakeRow(RowName)); }
    Assets.Registry.Reset(NewObject<UDataRegistry>(Packages[ItemRegistry],
        *FPackageName::GetLongPackageAssetName(PackageNames[ItemRegistry]), AssetFlags));
    if (!ConfigureRegistry(Assets.Registry.Get(), Assets.Table.Get())) { return false; }
    Assets.HUDBlueprint.Reset(FKismetEditorUtilities::CreateBlueprint(AHorizonWeightDemoHUD::StaticClass(),
        Packages[HUD], *FPackageName::GetLongPackageAssetName(PackageNames[HUD]), BPTYPE_Normal));
    if (!CompileBlueprint(Assets.HUDBlueprint.Get())) { return false; }
    Assets.GameModeBlueprint.Reset(FKismetEditorUtilities::CreateBlueprint(AHorizonWeightDemoGameMode::StaticClass(),
        Packages[GameMode], *FPackageName::GetLongPackageAssetName(PackageNames[GameMode]), BPTYPE_Normal));
    if (!CompileBlueprint(Assets.GameModeBlueprint.Get())) { return false; }
    AHorizonWeightDemoGameMode* Defaults = Cast<AHorizonWeightDemoGameMode>(
        Assets.GameModeBlueprint->GeneratedClass->GetDefaultObject());
    if (!Check(Defaults != nullptr, TEXT("GameMode Blueprint has no expected defaults"))) { return false; }
    Defaults->HUDClass = Assets.HUDBlueprint->GeneratedClass;
    if (!CompileBlueprint(Assets.GameModeBlueprint.Get())) { return false; }
    UWorld::InitializationValues Initialization;
    Initialization.RequiresHitProxies(false).ShouldSimulatePhysics(false).EnableTraceCollision(false)
        .CreateNavigation(false).CreateAISystem(false).AllowAudioPlayback(false).CreatePhysicsScene(false)
        .CreateWorldPartition(false);
    Assets.World.Reset(UWorld::CreateWorld(EWorldType::Editor, false,
        *FPackageName::GetLongPackageAssetName(PackageNames[Map]), Packages[Map], false,
        ERHIFeatureLevel::Num, &Initialization));
    if (!Check(Assets.World.IsValid() && Assets.World->GetWorldSettings(false, false),
        TEXT("Editor map creation/world defaults failed"))) { return false; }
    Assets.World->GetWorldSettings()->DefaultGameMode = Assets.GameModeBlueprint->GeneratedClass;
    for (EHorizonWeightDemoInventoryRole Role :
        { EHorizonWeightDemoInventoryRole::Source, EHorizonWeightDemoInventoryRole::Target })
    {
        const bool bSource = Role == EHorizonWeightDemoInventoryRole::Source;
        FActorSpawnParameters Spawn;
        Spawn.Name = bSource ? TEXT("WeightDemoSource") : TEXT("WeightDemoTarget");
        Spawn.ObjectFlags = RF_Transactional;
        AHorizonWeightDemoInventoryActor* Actor = Assets.World->SpawnActor<AHorizonWeightDemoInventoryActor>(
            FVector(bSource ? -200.0 : 200.0, 0.0, 0.0), FRotator::ZeroRotator, Spawn);
        if (!Check(Actor != nullptr, TEXT("Inventory actor placement failed"))) { return false; }
        Actor->InventoryRole = Role;
        Actor->InventoryTitle = FText::FromString(bSource ? TEXT("Source inventory") : TEXT("Target inventory"));
        Actor->ItemRegistry = Assets.Registry.Get();
        Actor->MaxWeightUnits = bSource ? 12000000 : 6000000;
        Actor->InitialItems = MakeSeeds(Role);
        Actor->SetActorLabel(bSource ? TEXT("Weight Demo Source") : TEXT("Weight Demo Target"));
    }
    return VerifyAssets(Assets);
}

bool SaveAssets(const FWeightDemoAssets& Assets)
{
    UObject* Objects[PackageCount] = { Assets.Table.Get(), Assets.Registry.Get(), Assets.HUDBlueprint.Get(),
        Assets.GameModeBlueprint.Get(), Assets.World.Get() };
    for (int32 Index = 0; Index < PackageCount; ++Index)
    {
        // Every write uses this fixed allowlist; never save all dirty packages.
        const FString Filename = PackageFilename(Index);
        if (!Check(!FPackageName::DoesPackageExist(PackageNames[Index]),
            FString::Printf(TEXT("Package appeared before save; refusing overwrite: %s"), PackageNames[Index])))
        { return false; }
        if (!Check(IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true),
            FString::Printf(TEXT("Could not create package directory: %s"), *Filename))) { return false; }
        bool bSaved = false;
        if (Index == Map) { bSaved = FEditorFileUtils::SaveMap(Assets.World.Get(), Filename); }
        else
        {
            FSavePackageArgs SaveArgs;
            SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
            SaveArgs.SaveFlags = SAVE_NoError;
            bSaved = UPackage::SavePackage(Objects[Index]->GetOutermost(), Objects[Index], *Filename, SaveArgs);
        }
        if (!Check(bSaved && IFileManager::Get().FileExists(*Filename),
            FString::Printf(TEXT("Package save failed: %s; partial files are preserved"), PackageNames[Index])))
        { return false; }
        FAssetRegistryModule::AssetCreated(Objects[Index]);
        UE_LOG(LogWeightDemoAssets, Display, TEXT("SAVED_WEIGHT_DEMO|Package=%s|File=%s"),
            PackageNames[Index], *Filename);
    }
    return true;
}
}

UHorizonWeightDemoAssetsCommandlet::UHorizonWeightDemoAssetsCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UHorizonWeightDemoAssetsCommandlet::Main(const FString& Params)
{
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    if (!CheckPackagePaths(bApply)) { return 1; }
    FWeightDemoAssets Assets;
    if (bApply)
    {
        if (!CreateAssets(Assets) || !SaveAssets(Assets)) { return 1; }
        UE_LOG(LogWeightDemoAssets, Display,
            TEXT("WEIGHT_DEMO_AUTHORED|Packages=5|Run a fresh read-only commandlet to audit saved defaults"));
    }
    else
    {
        if (!LoadAssets(Assets)) { return 1; }
        UE_LOG(LogWeightDemoAssets, Display, TEXT("WEIGHT_DEMO_AUDIT|Packages=5|Defaults=Verified|Writes=0"));
    }
    return 0;
}
