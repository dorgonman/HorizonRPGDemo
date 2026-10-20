// Copyright Epic Games, Inc. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/LinkerLoad.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Blueprint/UserWidget.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Components/BoxComponent.h"
#include "DataRegistrySubsystem.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "Engine/CollisionProfile.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "HorizonRPGDemoAttributeSet.h"
#include "HorizonGameItemUseAction.h"
#include "Interface/HorizonGameItemContextInterface.h"
#include "Misc/AutomationTest.h"
#include "UObject/StructOnScope.h"
#include "UObject/StrongObjectPtr.h"
#include "Widget/HorizonInventoryGridBasedPanelWidget.h"
#include "Widgets/SWidget.h"

namespace HorizonDemoCookWarningsTest
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext
    | EAutomationTestFlags::ProductFilter;

struct FWorldFixture
{
    UWorld* World = nullptr;
    TStrongObjectPtr<UGameInstance> GameInstance;

    bool Initialize()
    {
        if (!GEngine) { return false; }
        World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!World) { return false; }
        FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
        Context.SetCurrentWorld(World);
        GameInstance.Reset(NewObject<UGameInstance>(GEngine));
        Context.OwningGameInstance = GameInstance.Get();
        World->SetGameInstance(GameInstance.Get());
        World->InitializeActorsForPlay(FURL{});
        return true;
    }

    ~FWorldFixture()
    {
        if (!World) { return; }
        World->EndPlay(EEndPlayReason::Quit);
        if (GEngine) { GEngine->DestroyWorldContext(World); }
        World->DestroyWorld(false);
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoNoCollisionWeaponAOETest,
    "_Validation.HorizonRPGDemo.CookWarnings.NoCollisionWeaponAOE", HorizonDemoCookWarningsTest::Flags)

bool FHorizonDemoNoCollisionWeaponAOETest::RunTest(const FString& Parameters)
{
    using namespace HorizonDemoCookWarningsTest;
    UCollisionProfile* Profiles = UCollisionProfile::Get();
    if (!TestNotNull(TEXT("Configured collision profiles are available"), Profiles)) { return false; }
    const FName ExpectedChannels[] = {
        TEXT("Interactor"), TEXT("InteractObject"), TEXT("Weapon_Melee"), TEXT("WeaponTraceTarget"),
        TEXT("GameItem"), TEXT("Weapon_Projectile"), TEXT("ItemMagnet"), TEXT("Weapon_AOE")};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ExpectedChannels); ++Index)
    {
        TestEqual(FString::Printf(TEXT("Existing custom channel %d keeps its authored display name"), Index + 1),
            Profiles->ReturnChannelNameFromContainerIndex(int32(ECC_GameTraceChannel1) + Index), ExpectedChannels[Index]);
    }

    FCollisionResponseTemplate NoCollision;
    FCollisionResponseTemplate WeaponTraceTarget;
    if (!TestTrue(TEXT("Actual NoCollision profile resolves"), Profiles->GetProfileTemplate(TEXT("NoCollision"), NoCollision))
        || !TestTrue(TEXT("Authored positive-control profile resolves"),
            Profiles->GetProfileTemplate(TEXT("WeaponTraceTarget"), WeaponTraceTarget))) { return false; }
    TestTrue(TEXT("NoCollision keeps its disabled component mode"),
        NoCollision.CollisionEnabled == ECollisionEnabled::NoCollision);
    TestTrue(TEXT("Positive-control profile keeps its existing object channel"),
        WeaponTraceTarget.ObjectType == ECC_GameTraceChannel4);
    TestTrue(TEXT("Positive-control profile overlaps the existing Weapon_AOE channel"),
        WeaponTraceTarget.ResponseToChannels.GetResponse(ECC_GameTraceChannel8) == ECR_Overlap);
    TestTrue(TEXT("Actual NoCollision ignores the existing Weapon_AOE channel"),
        NoCollision.ResponseToChannels.GetResponse(ECC_GameTraceChannel8) == ECR_Ignore);

    FWorldFixture Fixture;
    if (!TestTrue(TEXT("Collision query world initializes"), Fixture.Initialize())) { return false; }
    AActor* Target = Fixture.World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Query target actor spawns"), Target)) { return false; }
    auto* Box = NewObject<UBoxComponent>(Target);
    Target->SetRootComponent(Box);
    Target->AddInstanceComponent(Box);
    Box->SetBoxExtent(FVector(10.0f));
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionObjectType(ECC_GameTraceChannel8);
    Box->SetCollisionResponseToAllChannels(ECR_Overlap);
    Box->SetGenerateOverlapEvents(false);
    Box->RegisterComponent();
    Target->SetActorLocation(FVector(50.0f, 0.0f, 0.0f));
    if (!TestTrue(TEXT("Weapon_AOE query target is registered with reciprocal overlap responses"),
        Box->IsRegistered() && Box->GetCollisionEnabled() == ECollisionEnabled::QueryOnly
        && Box->GetCollisionObjectType() == ECC_GameTraceChannel8
        && Box->GetCollisionResponseToChannel(NoCollision.ObjectType) == ECR_Overlap
        && Box->GetCollisionResponseToChannel(WeaponTraceTarget.ObjectType) == ECR_Overlap)) { return false; }

    TArray<FHitResult> IgnoredHits;
    TArray<FHitResult> PositiveHits;
    const FVector Start = FVector::ZeroVector;
    const FVector End(100.0f, 0.0f, 0.0f);
    const FCollisionShape Shape = FCollisionShape::MakeSphere(5.0f);
    FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DemoCookWarningWeaponAOE), false);
    const bool bNoCollisionBlocking = Fixture.World->SweepMultiByProfile(IgnoredHits, Start, End, FQuat::Identity,
        TEXT("NoCollision"), Shape, QueryParams);
    const bool bPositiveBlocking = Fixture.World->SweepMultiByProfile(PositiveHits, Start, End, FQuat::Identity,
        TEXT("WeaponTraceTarget"), Shape, QueryParams);
    TestEqual(TEXT("Actual NoCollision profile sweep returns no channel-eight hits"), IgnoredHits.Num(), 0);
    TestTrue(TEXT("Authored profile sweep finds the same live channel-eight primitive"),
        PositiveHits.Num() == 1 && PositiveHits[0].GetActor() == Target && PositiveHits[0].GetComponent() == Box);
    FCollisionResponseTemplate NoCollisionAfter;
    if (!TestTrue(TEXT("Actual NoCollision profile remains available after public queries"),
        Profiles->GetProfileTemplate(TEXT("NoCollision"), NoCollisionAfter))) { return false; }
    FString ResponsesBefore;
    FString ResponsesAfter;
    for (int32 Channel = 0; Channel < 32; ++Channel)
    {
        const auto Before = NoCollision.ResponseToChannels.GetResponse(ECollisionChannel(Channel));
        const auto After = NoCollisionAfter.ResponseToChannels.GetResponse(ECollisionChannel(Channel));
        ResponsesBefore += FString::Printf(TEXT("%d:%d;"), Channel, int32(Before));
        ResponsesAfter += FString::Printf(TEXT("%d:%d;"), Channel, int32(After));
        if (Channel != int32(ECC_GameTraceChannel8))
        {
            TestTrue(FString::Printf(TEXT("Unaffected NoCollision channel %d retains its observed response"), Channel),
                Before == After);
        }
    }
    AddInfo(TEXT("Actual NoCollision responses before=") + ResponsesBefore + TEXT(" after=") + ResponsesAfter);
    AddInfo(FString::Printf(TEXT("Actual Weapon_AOE channel=%d NoCollision response=%d mode=%d "
        "ignoredHits=%d positiveHits=%d blockingReturns=%d,%d; GUIAcceptance=0"), int32(ECC_GameTraceChannel8),
        int32(NoCollision.ResponseToChannels.GetResponse(ECC_GameTraceChannel8)), int32(NoCollision.CollisionEnabled),
        IgnoredHits.Num(), PositiveHits.Num(), int32(bNoCollisionBlocking), int32(bPositiveBlocking)));
    return true;
}


namespace HorizonDemoCookWarningsTest
{
// These are the actual modern source, target and target Anim Blueprint paths identified by the asset scout.
constexpr const TCHAR* MannyMeshPath = TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny");
constexpr const TCHAR* UE4MeshPath = TEXT("/Game/Mannequin/Character/Mesh/SK_Mannequin.SK_Mannequin");
constexpr const TCHAR* UE4AnimPath = TEXT(
    "/Game/_HorizonRPGDemo/_Character/Hero/UE4Mannequin/Animation/ABP_UE4Mannequin.ABP_UE4Mannequin_C");
constexpr const TCHAR* ModernRetargeterPath = TEXT(
    "/Game/Characters/Mannequin_UE4/Rigs/RTG_UE5Manny_UE4Manny.RTG_UE5Manny_UE4Manny");

struct FRetargetPoseWitness
{
    TArray<FTransform> SourceFirstPose;
    TArray<FTransform> SourceSecondPose;
    TArray<FTransform> TargetFirstPose;
    TArray<FTransform> TargetSecondPose;
    int32 SourceMovingLimbs = 0;
    int32 TargetMovingLimbs = 0;
    int32 SourceNonReferenceLimbs = 0;
    int32 TargetNonReferenceLimbs = 0;
};

bool ReadLimbWitness(const FReferenceSkeleton& Reference, const TArray<FTransform>& First,
    const TArray<FTransform>& Second, int32& MovingLimbs, int32& NonReferenceLimbs)
{
    if (First.Num() != Reference.GetNum() || Second.Num() != Reference.GetNum()) { return false; }
    for (const FTransform& Transform : First)
    {
        if (Transform.ContainsNaN()) { return false; }
    }
    for (const FTransform& Transform : Second)
    {
        if (Transform.ContainsNaN()) { return false; }
    }
    const TCHAR* Limbs[] = {TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"),
        TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("upperarm_r"), TEXT("lowerarm_r"),
        TEXT("hand_r"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")};
    MovingLimbs = 0;
    NonReferenceLimbs = 0;
    for (const TCHAR* Limb : Limbs)
    {
        const int32 Index = Reference.FindBoneIndex(FName(Limb));
        if (!First.IsValidIndex(Index) || !Reference.GetRefBonePose().IsValidIndex(Index)) { return false; }
        if (!First[Index].Equals(Second[Index], 0.001f)) { ++MovingLimbs; }
        if (!First[Index].Equals(Reference.GetRefBonePose()[Index], 0.001f)
            || !Second[Index].Equals(Reference.GetRefBonePose()[Index], 0.001f)) { ++NonReferenceLimbs; }
    }
    return true;
}

bool HasActualParentRetargeter(const UAnimInstance* Instance)
{
    if (!Instance) { return false; }
    int32 Matches = 0;
    for (TFieldIterator<FStructProperty> It(Instance->GetClass()); It; ++It)
    {
        if (It->Struct->GetFName() != FName(TEXT("AnimNode_RetargetPoseFromMesh"))) { continue; }
        ++Matches;
        const void* Node = It->ContainerPtrToValuePtr<void>(Instance);
        const auto* Asset = FindFProperty<FObjectPropertyBase>(It->Struct, TEXT("IKRetargeterAsset"));
        const auto* Mode = FindFProperty<FEnumProperty>(It->Struct, TEXT("RetargetFrom"));
        const UObject* Retargeter = Asset ? Asset->GetObjectPropertyValue_InContainer(Node) : nullptr;
        if (!Retargeter || Retargeter->GetPathName() != ModernRetargeterPath || !Mode || !Mode->GetEnum())
        {
            return false;
        }
        const int64 ParentMode = Mode->GetEnum()->GetValueByNameString(TEXT("ParentSkeletalMeshComponent"));
        const int64 ActualMode = Mode->GetUnderlyingProperty()->GetSignedIntPropertyValue(
            Mode->ContainerPtrToValuePtr<void>(Node));
        if (ParentMode == INDEX_NONE || ActualMode != ParentMode) { return false; }
    }
    return Matches == 1;
}

bool CaptureModernRetargetPose(UWorld* World, USkeletalMesh* Manny, USkeletalMesh* UE4Mesh,
    UClass* ActualUE4AnimClass, UAnimSequence* ActualCompatibleSourceSequence,
    float FirstTime, float SecondTime, FRetargetPoseWitness& Witness)
{
    Witness = FRetargetPoseWitness{};
    if (!World || !Manny || !UE4Mesh || !ActualUE4AnimClass || !ActualCompatibleSourceSequence
        || Manny->GetPathName() != MannyMeshPath || UE4Mesh->GetPathName() != UE4MeshPath
        || ActualUE4AnimClass->GetPathName() != UE4AnimPath
        || ActualCompatibleSourceSequence->GetSkeleton() != Manny->GetSkeleton()
        || FirstTime < 0.0f || SecondTime <= FirstTime
        || SecondTime >= ActualCompatibleSourceSequence->GetPlayLength()) { return false; }

    AActor* Owner = World->SpawnActor<AActor>();
    if (!Owner) { return false; }
    auto* Source = NewObject<USkeletalMeshComponent>(Owner);
    Owner->SetRootComponent(Source);
    Owner->AddInstanceComponent(Source);
    Source->SetSkeletalMesh(Manny);
    Source->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Source->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Source->RegisterComponent();

    auto* Target = NewObject<USkeletalMeshComponent>(Owner);
    Owner->AddInstanceComponent(Target);
    Target->SetupAttachment(Source);
    Target->SetSkeletalMesh(UE4Mesh);
    Target->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Target->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Target->RegisterComponent();
    Target->SetAnimInstanceClass(ActualUE4AnimClass);
    Source->PlayAnimation(ActualCompatibleSourceSequence, false);
    UAnimSingleNodeInstance* SourceInstance = Source->GetSingleNodeInstance();
    if (!SourceInstance || !Target->GetAnimInstance()
        || Target->GetAnimInstance()->GetClass() != ActualUE4AnimClass
        || Target->GetAttachParent() != Source || !HasActualParentRetargeter(Target->GetAnimInstance()))
    {
        return false;
    }
    SourceInstance->SetPlaying(false);

    const auto Sample = [Source, Target](float Time, TArray<FTransform>& SourcePose, TArray<FTransform>& TargetPose)
    {
        Source->SetPosition(Time, false);
        Source->TickAnimation(0.0f, false);
        Source->RefreshBoneTransforms();
        SourcePose = Source->GetBoneSpaceTransforms();
        // The first retarget evaluation initializes its processor; later PreUpdate calls copy the source pose.
        for (int32 Warmup = 0; Warmup < 3; ++Warmup)
        {
            Target->TickAnimation(1.0f / 60.0f, false);
            Target->RefreshBoneTransforms();
            TargetPose = Target->GetBoneSpaceTransforms();
        }
    };
    Sample(FirstTime, Witness.SourceFirstPose, Witness.TargetFirstPose);
    Sample(SecondTime, Witness.SourceSecondPose, Witness.TargetSecondPose);
    if (!ReadLimbWitness(Manny->GetRefSkeleton(), Witness.SourceFirstPose, Witness.SourceSecondPose,
        Witness.SourceMovingLimbs, Witness.SourceNonReferenceLimbs)
        || !ReadLimbWitness(UE4Mesh->GetRefSkeleton(), Witness.TargetFirstPose, Witness.TargetSecondPose,
            Witness.TargetMovingLimbs, Witness.TargetNonReferenceLimbs)) { return false; }
    return Witness.SourceMovingLimbs > 0 && Witness.TargetMovingLimbs > 0
        && Witness.SourceNonReferenceLimbs > 0 && Witness.TargetNonReferenceLimbs > 0;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoBackpackCanonicalCustodyTest,
    "_Validation.HorizonRPGDemo.CookWarnings.BackpackCanonicalCustody", HorizonDemoCookWarningsTest::Flags)

bool FHorizonDemoBackpackCanonicalCustodyTest::RunTest(const FString& Parameters)
{
    using namespace HorizonDemoCookWarningsTest;
    FWorldFixture Fixture;
    if (!TestTrue(TEXT("Backpack headless world initializes"), Fixture.Initialize())) { return false; }
    auto* Controller = Fixture.World->SpawnActor<APlayerController>();
    if (!TestNotNull(TEXT("Native Backpack owner controller spawns"), Controller)) { return false; }
    // Match InitPlayerState: the controller owns its PlayerState and the second container actor.
    FActorSpawnParameters OwnedSpawn;
    OwnedSpawn.Owner = Controller;
    auto* State = Fixture.World->SpawnActor<APlayerState>(OwnedSpawn);
    auto* OtherOwner = Fixture.World->SpawnActor<AActor>(OwnedSpawn);
    auto* Pawn = Fixture.World->SpawnActor<AHorizonRPGDemoCharacter>();
    if (!TestNotNull(TEXT("Native PlayerState container owner spawns"), State)
        || !TestNotNull(TEXT("Native destination owner spawns"), OtherOwner)
        || !TestNotNull(TEXT("Native real item-target pawn spawns"), Pawn)) { return false; }
    TStrongObjectPtr<ULocalPlayer> LocalPlayer{NewObject<ULocalPlayer>(GEngine, NAME_None, RF_Transient)};
    Controller->SetPlayer(LocalPlayer.Get());
    Controller->SetPlayerState(State);
    Controller->Possess(Pawn);
    bool bOwnedFixture = TestTrue(TEXT("Actual PlayerState resolves its owning controller"),
        State->GetOwningController() == Controller);
    bOwnedFixture &= TestTrue(TEXT("Distinct destination actor retains the same controller owner"),
        OtherOwner->GetOwner() == Controller && OtherOwner != State);
    bOwnedFixture &= TestTrue(TEXT("Real target pawn retains the fixture controller possession"),
        Pawn->GetController() == Controller);
    bOwnedFixture &= TestTrue(TEXT("Real target pawn implements the saved click's item-context interface"),
        Pawn->GetClass()->ImplementsInterface(UHorizonGameItemContextInterface::StaticClass()));
    if (!bOwnedFixture) { return false; }
    auto* ASC = Pawn->GetAbilitySystemComponent();
    auto* Attributes = Pawn->GetOrCreateRPGDemoAttributeSet();
    if (!TestTrue(TEXT("Saved menu has genuine local ownership and an actual GAS pawn target"),
        Controller->GetPawn() == Pawn && Controller->PlayerState == State && Controller->IsLocalController()
        && ASC && Attributes)) { return false; }
    ASC->InitAbilityActorInfo(Pawn, Pawn);
    ASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetMaxHealthAttribute(), 100.0f);
    ASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetHealthAttribute(), 10.0f);
    Attributes->SetAlive(true);
    const auto MakeGrid = [](AActor* Owner)
    {
        auto* Grid = NewObject<UHorizonInventoryGridBasedManagerComponent>(Owner);
        Owner->AddInstanceComponent(Grid);
        Grid->RegisterComponent();
        Grid->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(4, 4), false);
        return Grid;
    };
    auto* GridA = MakeGrid(State);
    auto* GridB = MakeGrid(OtherOwner);
    auto* Registries = UDataRegistrySubsystem::Get();
    if (!TestNotNull(TEXT("Actual item registry subsystem is available"), Registries)) { return false; }
    Registries->LoadRegistryPath(FSoftObjectPath(TEXT(
        "/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/DR_GameItem.DR_GameItem")));
    FHorizonGameItemDefinition Definition;
    Definition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("HealingPotion01")));
    const FHorizonGameItemTableRow* Row = Definition.GetGameItemTableRow();
    if (!TestTrue(TEXT("Real potion definition supports the three-dose fixture"),
        Row && Row->UsageType == EHorizonGameItemUsageType::Consumable && Row->MaxStackAmount >= 3)) { return false; }
    auto* Potion = GridA->CreateInventoryItemInstance(UHorizonInventoryGridBasedItemInstance::StaticClass(),
        Definition, false);
    if (!TestNotNull(TEXT("Public factory creates the real potion"), Potion)) { return false; }
    Potion->SetGameItemAmount(3);
    if (!TestTrue(TEXT("Public Add establishes real canonical PlayerState custody"),
        GridA->AddItemInstanceAtSlotID(0, Potion) && Potion->GetInventoryManager() == GridA
        && Potion->GetOuter() == GridA && GridA->ContainItemInstance(Potion))) { return false; }
    const FGuid ItemId = Potion->GetInstanceId();
    UClass* MenuClass = LoadClass<UUserWidget>(nullptr, TEXT(
        "/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/"
        "WBP_InventoryMenu_GridBased_Backpack.WBP_InventoryMenu_GridBased_Backpack_C"));
    if (!TestNotNull(TEXT("Actual saved Backpack menu class loads"), MenuClass)) { return false; }
    struct FMenuLifetime
    {
        TStrongObjectPtr<UUserWidget> Widget;
        TSharedPtr<SWidget> Slate;
        void Close()
        {
            Slate.Reset();
            if (Widget.IsValid()) { Widget->ReleaseSlateResources(true); }
        }
        ~FMenuLifetime() { Close(); }
    } Menu;
    Menu.Widget.Reset(CreateWidget<UUserWidget>(Controller, MenuClass));
    if (!TestTrue(TEXT("Actual saved Backpack menu instance initializes"),
        Menu.Widget.IsValid() && Menu.Widget->GetClass() == MenuClass)) { return false; }
    UUserWidget* View = Cast<UUserWidget>(Menu.Widget->GetWidgetFromName(TEXT("WBP_InventoryView_GridBased")));
    auto* Panel = View ? Cast<UHorizonInventoryGridBasedPanelWidget>(
        View->GetWidgetFromName(TEXT("WBP_InventoryPanel_GridBased"))) : nullptr;
    const auto* Cache = FindFProperty<FObjectPropertyBase>(MenuClass, TEXT("CachedInventoryManager"));
    bool bInitialized = TestTrue(TEXT("Saved menu retains its actual owning controller"),
        Menu.Widget->GetOwningPlayer() == Controller);
    bInitialized &= TestTrue(TEXT("Saved menu exposes its authored Grid manager cache"),
        Cache && Cache->PropertyClass == UHorizonInventoryGridBasedManagerComponent::StaticClass());
    bInitialized &= TestTrue(TEXT("Saved OnInitialized resolves the actual PlayerState Grid into the menu cache"),
        Cache && Cache->GetObjectPropertyValue_InContainer(Menu.Widget.Get()) == GridA);
    bInitialized &= TestNotNull(TEXT("Saved Backpack contains its actual Grid View"), View);
    bInitialized &= TestNotNull(TEXT("Saved Grid View contains its actual native Panel"), Panel);
    bInitialized &= TestTrue(TEXT("Saved OnInitialized subscribes its container-dirty event to the actual Grid"),
        GridA->OnInventoryContainerDirtyEvent.Contains(Menu.Widget.Get(), FName(TEXT("OnInventoryContainerDirtyEvent"))));
    bInitialized &= TestTrue(TEXT("Saved OnInitialized subscribes its network event to the actual Grid"),
        GridA->OnNetworkReplicatedEvent.Contains(Menu.Widget.Get(), FName(TEXT("OnNetworkReplicatedEvent_Event"))));
    AddInfo(FString::Printf(TEXT("Backpack initialized owner=%s expectedOwner=%s menuCache=%s expectedGrid=%s "
        "view=%s panel=%s panelCacheBeforeConstruct=%s; GUIAcceptance=0"),
        *GetNameSafe(Menu.Widget->GetOwningPlayer()), *GetNameSafe(Controller),
        *GetNameSafe(Cache ? Cache->GetObjectPropertyValue_InContainer(Menu.Widget.Get()) : nullptr),
        *GetNameSafe(GridA), *GetNameSafe(View), *GetNameSafe(Panel),
        *GetNameSafe(Panel ? Panel->GetCachedInventoryManager() : nullptr)));
    if (!bInitialized)
    {
        return false;
    }
    // OnInitialized caches the owner; actual Slate construction drives the saved Synchronize/View binding path.
    Menu.Slate = Menu.Widget->TakeWidget();
    if (!TestTrue(TEXT("Actual Backpack Slate construction resolves the original Grid into its native Panel"),
        Menu.Slate.IsValid() && Panel->GetCachedInventoryManager() == GridA)) { return false; }
    const auto PanelBound = [GridA, Panel](bool Expected)
    {
        return GridA->OnInventoryContainerDirtyEventNative.IsBoundToObject(Panel) == Expected
            && GridA->OnNetworkReplicatedEventNative.IsBoundToObject(Panel) == Expected;
    };
    if (!TestTrue(TEXT("Actual Backpack Slate construction binds the native panel"), PanelBound(true))) { return false; }
    UFunction* Click = Menu.Widget->FindFunction(TEXT("OnItemClicked"));
    FObjectPropertyBase* ItemParameter = Click ? FindFProperty<FObjectPropertyBase>(Click, TEXT("InItem")) : nullptr;
    int32 ParameterCount = 0;
    if (Click) for (TFieldIterator<FProperty> It(Click); It; ++It)
    {
        if (It->HasAnyPropertyFlags(CPF_Parm)) { ++ParameterCount; }
    }
    if (!TestTrue(TEXT("Actual saved OnItemClicked signature is one ordinary native item input"),
        Click && Click->GetOuter() == MenuClass && ParameterCount == 1 && ItemParameter
        && ItemParameter->PropertyClass == UHorizonInventoryItemInstance::StaticClass()
        && !ItemParameter->HasAnyPropertyFlags(CPF_OutParm | CPF_ReturnParm | CPF_ReferenceParm))) { return false; }
    const UFunction* Ubergraph = Menu.Widget->FindFunction(
        TEXT("ExecuteUbergraph_WBP_InventoryMenu_GridBased_Backpack"));
    AddInfo(FString::Printf(TEXT("Backpack saved entrypoint function=%s scriptBytes=%d flags=%u "
        "parmsSize=%d numParms=%d inItemOffset=%d ubergraph=%s ubergraphScriptBytes=%d; readonly reflection"),
        *Click->GetPathName(), Click->Script.Num(), uint32(Click->FunctionFlags), int32(Click->ParmsSize),
        int32(Click->NumParms), ItemParameter->GetOffset_ForInternal(), *GetNameSafe(Ubergraph),
        Ubergraph ? Ubergraph->Script.Num() : INDEX_NONE));
#if UE_BLUEPRINT_EVENTGRAPH_FASTCALLS
    AddInfo(FString::Printf(TEXT("Backpack saved fastcall enabled=1 eventGraphFunction=%s eventGraphCallOffset=%d "
        "eventGraphScriptBytes=%d; readonly reflection"), *GetNameSafe(Click->EventGraphFunction),
        Click->EventGraphCallOffset, Click->EventGraphFunction ? Click->EventGraphFunction->Script.Num() : INDEX_NONE));
#else
    AddInfo(TEXT("Backpack saved fastcall enabled=0; EventGraphFunction and EventGraphCallOffset unavailable"));
#endif
    const auto InvokeClick = [&Menu, Click, ItemParameter](UHorizonInventoryItemInstance* Item)
    {
        FStructOnScope Inputs(Click);
        ItemParameter->SetObjectPropertyValue_InContainer(Inputs.GetStructMemory(), Item);
        Menu.Widget->ProcessEvent(Click, Inputs.GetStructMemory());
    };
    int32 UsesA = 0;
    int32 UsesB = 0;
    bool SuccessfulA = false;
    bool SuccessfulB = false;
    bool LastSuccessA = false;
    bool LastSuccessB = false;
    int32 LastSlotA = INDEX_NONE;
    int32 LastSlotB = INDEX_NONE;
    FDataRegistryId LastDefinitionA;
    FDataRegistryId LastDefinitionB;
    struct FUseLifetime
    {
        UHorizonInventoryGridBasedManagerComponent* A;
        UHorizonInventoryGridBasedManagerComponent* B;
        FDelegateHandle First;
        FDelegateHandle Second;
        ~FUseLifetime() { A->OnUseItemEventNative.Remove(First); B->OnUseItemEventNative.Remove(Second); }
    } Uses{GridA, GridB,
        GridA->OnUseItemEventNative.AddLambda([&](bool Success, int32 Slot, const FHorizonGameItemDefinition& Used)
            {
                ++UsesA;
                LastSuccessA = Success;
                LastSlotA = Slot;
                LastDefinitionA = Used.RegistryId;
                SuccessfulA = Success && Used.RegistryId == Definition.RegistryId;
            }),
        GridB->OnUseItemEventNative.AddLambda([&](bool Success, int32 Slot, const FHorizonGameItemDefinition& Used)
            {
                ++UsesB;
                LastSuccessB = Success;
                LastSlotB = Slot;
                LastDefinitionB = Used.RegistryId;
                SuccessfulB = Success && Used.RegistryId == Definition.RegistryId;
            })};
    const auto LogUseSnapshot = [&](const TCHAR* Phase)
    {
        AddInfo(FString::Printf(TEXT("Backpack use phase=%s item=%s expectedDefinition=%s "
            "usesA=%d successA=%d definitionA=%s slotA=%d usesB=%d successB=%d definitionB=%s slotB=%d "
            "quantity=%d health=%.1f maxHealth=%.1f alive=%d canonicalManager=%s outer=%s "
            "stateController=%s destinationOwner=%s pawnController=%s; GUIAcceptance=0"),
            Phase, *Potion->GetInstanceId().ToString(), *Definition.RegistryId.ToString(),
            UsesA, int32(LastSuccessA), *LastDefinitionA.ToString(), LastSlotA,
            UsesB, int32(LastSuccessB), *LastDefinitionB.ToString(), LastSlotB,
            Potion->GetGameItemAmount(), Attributes->GetHealth(), Attributes->GetMaxHealth(),
            int32(Attributes->IsAlive()), *GetNameSafe(Potion->GetInventoryManager()),
            *GetNameSafe(Potion->GetOuter()), *GetNameSafe(State->GetOwningController()),
            *GetNameSafe(OtherOwner->GetOwner()), *GetNameSafe(Pawn->GetController())));
    };
    UFunction* ManagerGetter = Potion->FindFunction(TEXT("GetInventoryManager"));
    auto* ManagerReturn = ManagerGetter
        ? FindFProperty<FObjectPropertyBase>(ManagerGetter, TEXT("ReturnValue")) : nullptr;
    int32 GetterParameterCount = 0;
    if (ManagerGetter) for (TFieldIterator<FProperty> It(ManagerGetter); It; ++It)
    {
        if (It->HasAnyPropertyFlags(CPF_Parm)) { ++GetterParameterCount; }
    }
    if (!TestTrue(TEXT("Saved click's manager query resolves the original pure native item getter signature"),
        ManagerGetter && ManagerGetter->GetOuter() == UHorizonInventoryItemInstance::StaticClass()
        && ManagerGetter->HasAllFunctionFlags(FUNC_Native | FUNC_BlueprintPure | FUNC_Const)
        && GetterParameterCount == 1 && ManagerReturn && ManagerReturn->HasAnyPropertyFlags(CPF_ReturnParm)
        && ManagerReturn->PropertyClass == UHorizonInventoryBaseManagerComponent::StaticClass())) { return false; }
    TScriptInterface<IHorizonGameItemContextInterface> TargetContext;
    TargetContext.SetObject(Pawn);
    TargetContext.SetInterface(Cast<IHorizonGameItemContextInterface>(Pawn));
    const auto CheckUseAdmission = [&](const TCHAR* Phase, UHorizonInventoryGridBasedManagerComponent* Manager)
    {
        FStructOnScope Query(ManagerGetter);
        Potion->ProcessEvent(ManagerGetter, Query.GetStructMemory());
        UObject* ReflectedManager = ManagerReturn->GetObjectPropertyValue_InContainer(Query.GetStructMemory());
        const bool bCanRemove = Manager->CanRemoveItem(Potion, 1);
        const int32 QuantityBeforeDiagnostics = Potion->GetGameItemAmount();
        const float HealthBeforeDiagnostics = Attributes->GetHealth();
        UObject* OuterBeforeDiagnostics = Potion->GetOuter();
        FHorizonGameItemActionContext ActionContext;
        ActionContext.OperationId = FGuid::NewGuid();
        ActionContext.SourceObject = Potion;
        ActionContext.ItemOwner = Manager->GetOwner();
        ActionContext.ItemTarget = TargetContext;
        ActionContext.ItemDefinition = Potion->GetGameItemDefinition();
        ActionContext.bConsumptionRequired = true;
        const UClass* LoadedDemoPlayerStateClass = FindObject<UClass>(nullptr, TEXT(
            "/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_PlayerState.BP_Demo_PlayerState_C"));
        AddInfo(FString::Printf(TEXT("Backpack action admission phase=%s busy=UnobservedProtected canRemove=%d "
            "managerOwner=%s ownerClassImplementsContext=%d convertedOwnerObject=%s convertedOwnerInterface=%d "
            "resolvedRow=%d actions=%d targetAttributes=%d sameHealthAttributes=%d targetASCAuthority=%d "
            "ascOwner=%s ascAvatar=%s loadedDemoPlayerStateClass=%s loadedDemoStateImplementsContext=%d; "
            "diagnostic CDO validation has no consumption participation"),
            Phase, int32(bCanRemove), *GetNameSafe(Manager->GetOwner()),
            int32(Manager->GetOwner()->GetClass()->ImplementsInterface(UHorizonGameItemContextInterface::StaticClass())),
            *GetNameSafe(ActionContext.ItemOwner.GetObject()), int32(ActionContext.ItemOwner.GetInterface() != nullptr),
            int32(Row != nullptr), Row ? Row->ActionSequence.Num() : 0, ASC->GetSpawnedAttributes().Num(),
            int32(Pawn->GetRPGDemoAttributeSet() == Attributes), int32(ASC->IsOwnerActorAuthoritative()),
            *GetNameSafe(ASC->GetOwnerActor()), *GetNameSafe(ASC->GetAvatarActor()),
            *GetNameSafe(LoadedDemoPlayerStateClass), LoadedDemoPlayerStateClass
                ? int32(LoadedDemoPlayerStateClass->ImplementsInterface(UHorizonGameItemContextInterface::StaticClass()))
                : INDEX_NONE));
        if (Row) for (int32 Index = 0; Index < Row->ActionSequence.Num(); ++Index)
        {
            const auto& Step = Row->ActionSequence[Index];
            const auto* Action = Step.ActionType ? Step.ActionType.GetDefaultObject() : nullptr;
            FHorizonGameItemActionPlan Plan;
            FString Reason;
            ActionContext.ActionIndex = Index;
            const bool bParameterTypeMatches = Action && Step.Parameters.IsValid()
                && Step.Parameters.GetScriptStruct() == Action->GetSupportedParametersType();
            const bool bActionValid = bParameterTypeMatches
                && Action->ValidateAction(ActionContext, Step.Parameters, Plan, Reason);
            if (!bParameterTypeMatches) { Reason = TEXT("Diagnostic found a missing action or mismatched parameters"); }
            const auto* GAS = Step.Parameters.GetPtr<FHorizonGameItemGASActionParameters>();
            AddInfo(FString::Printf(TEXT("Backpack actual action phase=%s index=%d class=%s parameters=%s "
                "exactParameters=%d valid=%d policy=%d changesAdmission=%d requiresInitialState=%d reason=%s "
                "gasAbilities=%d gasAbilityList=%d gasEffects=%d gasEffectList=%d; readonly CDO validation"),
                Phase, Index, *GetNameSafe(Step.ActionType.Get()), *GetNameSafe(Step.Parameters.GetScriptStruct()),
                int32(bParameterTypeMatches), int32(bActionValid), int32(Plan.Policy),
                int32(Plan.bChangesAdmissionState), int32(Plan.bRequiresInitialState), *Reason,
                GAS ? GAS->AbilityDatas.Num() : 0, GAS ? GAS->AbilityList.Num() : 0,
                GAS ? GAS->AbilityEffectDatas.Num() : 0, GAS ? GAS->AbilityEffectList.Num() : 0));
        }
        const bool bCanUse = Manager->CanUseItemByInstance(Potion, TargetContext, false);
        const auto ServerAdmission = Manager->ValidateServerUseItemCommand(Potion, Pawn, false);
        const bool bContextASC = TargetContext.GetInterface()
            && TargetContext.GetInterface()->GetAbilitySystemComponent() == ASC;
        AddInfo(FString::Printf(TEXT("Backpack admission phase=%s validItem=%d owningPawn=%s expectedPawn=%s "
            "contextInterface=%d contextASC=%d nativeManager=%s reflectedManager=%s expectedManager=%s "
            "canUse=%d serverAdmission=%d actorsInitialized=%d worldBegunPlay=%d "
            "clickScriptBytes=%d clickFlags=%u; readonly queries; GUIAcceptance=0"), Phase, int32(IsValid(Potion)),
            *GetNameSafe(Menu.Widget->GetOwningPlayerPawn()), *GetNameSafe(Pawn),
            int32(TargetContext.GetInterface() != nullptr), int32(bContextASC),
            *GetNameSafe(Potion->GetInventoryManager()), *GetNameSafe(ReflectedManager), *GetNameSafe(Manager),
            int32(bCanUse), int32(ServerAdmission), int32(Fixture.World->AreActorsInitialized()),
            int32(Fixture.World->HasBegunPlay()), Click->Script.Num(), uint32(Click->FunctionFlags)));
        bool bReady = TestTrue(TEXT("Public click admission observes a valid actual item"), IsValid(Potion));
        bReady &= TestTrue(TEXT("Saved menu's actual owning pawn is the prepared target"),
            Menu.Widget->GetOwningPlayerPawn() == Pawn);
        bReady &= TestTrue(TEXT("Actual target context interface resolves the prepared native ASC"), bContextASC);
        bReady &= TestTrue(TEXT("Native and reflected public item getters agree on canonical custody"),
            Potion->GetInventoryManager() == Manager && ReflectedManager == Manager);
        bReady &= TestTrue(TEXT("Public admission diagnostics preserve quantity, health and canonical custody"),
            Potion->GetGameItemAmount() == QuantityBeforeDiagnostics
            && Attributes->GetHealth() == HealthBeforeDiagnostics && Potion->GetOuter() == OuterBeforeDiagnostics
            && Potion->GetInventoryManager() == Manager);
        bReady &= TestTrue(TEXT("Public CanUseItemByInstance admits the prepared potion and real target"), bCanUse);
        bReady &= TestTrue(TEXT("Public server-use validation accepts the prepared item and actual owner chain"),
            ServerAdmission == EHorizonInventoryServerCommandValidationResult::Accepted);
        return bReady;
    };
    LogUseSnapshot(TEXT("BeforeA"));
    if (!CheckUseAdmission(TEXT("BeforeA"), GridA)) { return false; }
    InvokeClick(Potion);
    LogUseSnapshot(TEXT("AfterA"));
    bool bUsedA = TestEqual(TEXT("Actual saved click publishes exactly one use callback on A"), UsesA, 1);
    bUsedA &= TestEqual(TEXT("Actual saved click publishes no use callback on B before transfer"), UsesB, 0);
    bUsedA &= TestTrue(TEXT("Actual saved click reports a successful use of the exact potion definition"), SuccessfulA);
    bUsedA &= TestEqual(TEXT("Actual saved click consumes exactly one dose from A"), Potion->GetGameItemAmount(), 2);
    bUsedA &= TestTrue(TEXT("Actual saved click retains canonical custody in A"), Potion->GetInventoryManager() == GridA);
    bUsedA &= TestTrue(TEXT("Actual saved click heals the real target"), Attributes->GetHealth() > 10.0f);
    if (!bUsedA) { return false; }
    FHorizonInventoryOperationRequest Move;
    Move.OperationId = FGuid::NewGuid();
    Move.Operation = EHorizonInventoryOperationType::Move;
    Move.SourceItem = Potion;
    Move.TargetInventory = GridB;
    Move.TargetAnchorSlotID = 0;
    Move.Amount = 2;
    Move.bPreferExistingStacks = false;
    const auto Moved = GridA->ExecuteInventoryOperation(Move);
    LogUseSnapshot(TEXT("AfterMoveToB"));
    if (!TestTrue(TEXT("Public Move retains potion identity while moving canonical custody to B"),
        Moved.IsCommitted() && Potion->GetInstanceId() == ItemId && Potion->GetGameItemAmount() == 2
        && Potion->GetOuter() == GridB && Potion->GetInventoryManager() == GridB
        && !GridA->ContainItemInstance(Potion) && GridB->ContainItemInstance(Potion))) { return false; }
    ASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetHealthAttribute(), 10.0f);
    LogUseSnapshot(TEXT("BeforeB"));
    if (!CheckUseAdmission(TEXT("BeforeB"), GridB)) { return false; }
    InvokeClick(Potion);
    LogUseSnapshot(TEXT("AfterB"));
    TestTrue(TEXT("Same saved click follows live item custody B independently of the menu's PlayerState cache A"),
        UsesA == 1 && UsesB == 1 && SuccessfulB && Potion->GetGameItemAmount() == 1
        && Potion->GetInstanceId() == ItemId && Potion->GetInventoryManager() == GridB
        && Potion->GetOuter() == GridB && Attributes->GetHealth() > 10.0f
        && Cache->GetObjectPropertyValue_InContainer(Menu.Widget.Get()) == GridA);
    InvokeClick(nullptr);
    TestTrue(TEXT("Saved null-item guard publishes no additional use callback"), UsesA == 1 && UsesB == 1);
    Menu.Close();
    TestTrue(TEXT("Actual Slate teardown removes native panel dirty and network bindings"), PanelBound(false));
    Menu.Slate = Menu.Widget->TakeWidget();
    TestTrue(TEXT("Same actual Backpack panel rebinds on Slate reopening"),
        Panel->GetCachedInventoryManager() == GridA && PanelBound(true));
    Menu.Close();
    TestTrue(TEXT("Second actual Slate teardown removes native bindings again"), PanelBound(false));
    FHorizonInventoryOperationRequest Remove;
    Remove.OperationId = FGuid::NewGuid();
    Remove.Operation = EHorizonInventoryOperationType::Remove;
    Remove.SourceItem = Potion;
    Remove.Amount = 1;
    const auto Removed = GridB->ExecuteInventoryOperation(Remove);
    TestTrue(TEXT("Public final Remove clears canonical membership without rewriting the menu's owner binding"),
        Removed.IsCommitted() && !GridA->ContainItemInstance(Potion) && !GridB->ContainItemInstance(Potion)
        && Potion->GetInventoryManager() == nullptr && UsesA == 1 && UsesB == 1);
    AddInfo(FString::Printf(TEXT("Actual saved Backpack OnItemClicked: item=%s usesA=%d usesB=%d "
        "moved=%d removed=%d Health=%.1f; explicit Blueprint event and Slate lifecycle; GUIAcceptance=0"),
        *ItemId.ToString(), UsesA, UsesB, int32(Moved.IsCommitted()), int32(Removed.IsCommitted()), Attributes->GetHealth()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoLegacyRigModernRetargetTest,
    "_Validation.HorizonRPGDemo.CookWarnings.LegacyRigModernRetarget", HorizonDemoCookWarningsTest::Flags)

bool FHorizonDemoLegacyRigModernRetargetTest::RunTest(const FString& Parameters)
{
    using namespace HorizonDemoCookWarningsTest;
    auto* UE4Skeleton = LoadObject<USkeleton>(nullptr, TEXT(
        "/Game/Mannequin/Character/Mesh/UE4_Mannequin_Skeleton.UE4_Mannequin_Skeleton"));
    auto* MixamoSkeleton = LoadObject<USkeleton>(nullptr, TEXT(
        "/Game/ExternalAsset/MixamoUE/Mesh/SK_MixamoUE_Skeleton.SK_MixamoUE_Skeleton"));
    auto* Manny = LoadObject<USkeletalMesh>(nullptr, MannyMeshPath);
    auto* UE4Mesh = LoadObject<USkeletalMesh>(nullptr, UE4MeshPath);
    auto* MixamoMesh = LoadObject<USkeletalMesh>(nullptr, TEXT(
        "/Game/ExternalAsset/MixamoUE/Mesh/SK_MixamoUE.SK_MixamoUE"));
    auto* Sequence = LoadObject<UAnimSequence>(nullptr, TEXT(
        "/Game/Characters/Mannequins/Animations/Manny/MM_Walk_Fwd.MM_Walk_Fwd"));
    UClass* AnimClass = LoadClass<UAnimInstance>(nullptr, UE4AnimPath);
    if (!TestNotNull(TEXT("Actual UE4 skeleton loads"), UE4Skeleton)
        || !TestNotNull(TEXT("Actual Mixamo skeleton loads"), MixamoSkeleton)
        || !TestNotNull(TEXT("Actual Manny source mesh loads"), Manny)
        || !TestNotNull(TEXT("Actual UE4 target mesh loads"), UE4Mesh)
        || !TestNotNull(TEXT("Actual Mixamo mesh loads"), MixamoMesh)
        || !TestNotNull(TEXT("Actual Manny walk sequence loads"), Sequence)
        || !TestNotNull(TEXT("Actual UE4 retarget Anim Blueprint loads"), AnimClass)) { return false; }
    TestTrue(TEXT("Published UE4 and Mixamo meshes retain their real skeleton links"),
        UE4Mesh->GetSkeleton() == UE4Skeleton && MixamoMesh->GetSkeleton() == MixamoSkeleton);
    TestTrue(TEXT("Published sequence retains its actual Manny skeleton and duration"),
        Sequence->GetSkeleton() == Manny->GetSkeleton()
        && FMath::IsNearlyEqual(Sequence->GetPlayLength(), 2.733333f, 0.00001f));
    TestEqual(TEXT("UE4 mesh retains its 68 reference bones"), UE4Mesh->GetRefSkeleton().GetNum(), 68);
    TestEqual(TEXT("Mixamo mesh retains its 66 reference bones"), MixamoMesh->GetRefSkeleton().GetNum(), 66);
    for (USkeleton* Skeleton : {UE4Skeleton, MixamoSkeleton})
    {
        const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
        TestEqual(TEXT("Repaired skeleton retains its 68 reference bones"), Reference.GetNum(), 68);
        TestTrue(TEXT("Repaired skeleton retains its empty sockets, virtual bones and compatibility list"),
            Skeleton->Sockets.IsEmpty() && Skeleton->GetVirtualBones().IsEmpty()
            && Skeleton->GetCompatibleSkeletons().IsEmpty());
        const int32 Pelvis = Reference.FindBoneIndex(TEXT("pelvis"));
        if (!TestTrue(TEXT("Actual skeleton retains root-to-pelvis hierarchy"), Pelvis == 1
            && Reference.GetParentIndex(Pelvis) == 0)) { return false; }
        const double ExpectedPelvisHeight = Skeleton == UE4Skeleton ? 96.750603 : 113.033379;
        TestTrue(TEXT("Actual skeleton retains captured pelvis reference translation"),
            FMath::IsNearlyEqual(Reference.GetRefBonePose()[Pelvis].GetTranslation().Z, ExpectedPelvisHeight, 0.0001));
#if WITH_EDITOR
        FLinkerLoad* Linker = Skeleton->GetPackage()->GetLinker();
        if (!TestNotNull(TEXT("Native skeleton import table remains inspectable"), Linker)) { return false; }
        int32 ObsoleteImports = 0;
        for (int32 Index = 0; Index < Linker->ImportMap.Num(); ++Index)
        {
            const FString Path = Linker->GetImportPathName(Index);
            if (Path == TEXT("/Game/Mannequin/Character/Mesh/Mannequin_SkeletonRig")
                || Path == TEXT("/Game/Mannequin/Character/Mesh/Mannequin_SkeletonRig.Mannequin_SkeletonRig"))
            {
                ++ObsoleteImports;
            }
        }
        TestEqual(TEXT("Saved skeleton no longer imports the obsolete Rig metadata asset"), ObsoleteImports, 0);
#endif
    }

    FWorldFixture Fixture;
    if (!TestTrue(TEXT("Modern retarget evaluation world initializes"), Fixture.Initialize())) { return false; }
    FRetargetPoseWitness Witness;
    if (!TestTrue(TEXT("Actual attached Manny-to-UE4 Anim Blueprint evaluates finite non-reference moving limbs"),
        CaptureModernRetargetPose(Fixture.World, Manny, UE4Mesh, AnimClass, Sequence, 0.10f, 0.45f, Witness)))
    {
        return false;
    }
    TestEqual(TEXT("Actual source pose retains 161 bones"), Witness.SourceFirstPose.Num(), 161);
    TestEqual(TEXT("All twelve sampled source limbs move"), Witness.SourceMovingLimbs, 12);
    TestEqual(TEXT("All twelve sampled retargeted limbs move"), Witness.TargetMovingLimbs, 12);
    TestEqual(TEXT("All twelve source limbs differ from reference pose"), Witness.SourceNonReferenceLimbs, 12);
    TestEqual(TEXT("All twelve target limbs differ from reference pose"), Witness.TargetNonReferenceLimbs, 12);
    // Frozen from unmodified published content: Commandlet-Probe-C3/animation-pose-witness.txt.
    struct FExpectedLimbPose { const TCHAR* Name; FQuat First; FQuat Second; };
    const FExpectedLimbPose Expected[] = {
        {TEXT("hand_l"), FQuat(-0.682714, 0.183733, 0.233830, -0.667433),
            FQuat(-0.745699, 0.141347, 0.160265, -0.631086)},
        {TEXT("hand_r"), FQuat(-0.733274, 0.208401, 0.116028, -0.636722),
            FQuat(-0.766235, 0.208725, 0.051021, -0.605570)},
        {TEXT("foot_l"), FQuat(0.000412, 0.027017, -0.110143, 0.993548),
            FQuat(-0.085042, -0.003192, -0.174126, 0.981039)},
        {TEXT("foot_r"), FQuat(-0.052128, 0.004347, -0.307268, 0.950184),
            FQuat(-0.017683, 0.010885, -0.050174, 0.998525)}};
    for (const FExpectedLimbPose& Limb : Expected)
    {
        const int32 Index = UE4Mesh->GetRefSkeleton().FindBoneIndex(FName(Limb.Name));
        if (!TestTrue(TEXT("Baseline limb is present in both actual retarget poses"),
            Witness.TargetFirstPose.IsValidIndex(Index) && Witness.TargetSecondPose.IsValidIndex(Index))) { return false; }
        TestTrue(FString::Printf(TEXT("Actual %s rotation preserves the 0.10-second native baseline"), Limb.Name),
            Witness.TargetFirstPose[Index].GetRotation().Equals(Limb.First, 0.001));
        TestTrue(FString::Printf(TEXT("Actual %s rotation preserves the 0.45-second native baseline"), Limb.Name),
            Witness.TargetSecondPose[Index].GetRotation().Equals(Limb.Second, 0.001));
    }
    AddInfo(FString::Printf(TEXT("Actual modern retarget %s -> %s using %s: source/target moving=%d/%d "
        "nonReference=%d/%d at0.10/0.45; explicit component evaluation; GUIAcceptance=0"), *Manny->GetPathName(),
        *UE4Mesh->GetPathName(), *AnimClass->GetPathName(), Witness.SourceMovingLimbs, Witness.TargetMovingLimbs,
        Witness.SourceNonReferenceLimbs, Witness.TargetNonReferenceLimbs));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
