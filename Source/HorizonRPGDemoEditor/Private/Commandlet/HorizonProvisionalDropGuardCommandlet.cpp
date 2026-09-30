#include "Commandlet/HorizonProvisionalDropGuardCommandlet.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Components/ActorComponent.h"
#include "EdGraphSchema_K2.h"
#include "HorizonGameItem.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogProvisionalDropGuard, Log, All);

namespace
{
const FString GuardMarker(TEXT("HRR-BUG-0020: preparation admission"));

UEdGraphNode* FindNode(UBlueprint* Blueprint, const TCHAR* GraphName, const TCHAR* NodeId)
{
    FGuid Id;
    if (!FGuid::Parse(NodeId, Id)) { return nullptr; }
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs)
    {
        if (Graph->GetName() != GraphName) { continue; }
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (Node->NodeGuid == Id) { return Node; }
        }
    }
    return nullptr;
}

bool Connect(UEdGraphPin* A, UEdGraphPin* B)
{
    if (!A || !B || !GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(A, B))
    {
        UE_LOG(LogProvisionalDropGuard, Error, TEXT("Guard pin connection failed"));
        return false;
    }
    return true;
}

UK2Node_CallFunction* AddCall(UEdGraph* Graph, const UFunction* Function, int32 X, int32 Y)
{
    if (!Function) { return nullptr; }
    FGraphNodeCreator<UK2Node_CallFunction> Creator(*Graph);
    UK2Node_CallFunction* Call = Creator.CreateNode(false);
    Call->SetFromFunction(Function);
    Call->NodePosX = X;
    Call->NodePosY = Y;
    Call->NodeComment = GuardMarker;
    Creator.Finalize();
    return Call;
}

UEdGraphPin* AddPreparationValue(UEdGraphNode* Anchor, bool bComponent)
{
    UEdGraph* Graph = Anchor->GetGraph();
    UK2Node_CallFunction* Call = AddCall(Graph, AHorizonGameItem::StaticClass()->FindFunctionByName(
        bComponent ? TEXT("IsActorPreparingDrop") : TEXT("IsPreparingDrop")), Anchor->NodePosX, Anchor->NodePosY - 240);
    if (!Call) { return nullptr; }
    if (bComponent)
    {
        UK2Node_CallFunction* Owner = AddCall(Graph,
            UActorComponent::StaticClass()->FindFunctionByName(TEXT("GetOwner")), Anchor->NodePosX - 200, Anchor->NodePosY - 240);
        if (!Owner || !Connect(Owner->FindPin(UEdGraphSchema_K2::PN_ReturnValue), Call->FindPin(TEXT("InActor"))))
        { return nullptr; }
    }
    return Call->FindPin(UEdGraphSchema_K2::PN_ReturnValue);
}

bool GuardExec(UEdGraphNode* Entry, bool bComponent)
{
    UEdGraphPin* Then = Entry ? Entry->FindPin(UEdGraphSchema_K2::PN_Then) : nullptr;
    if (!Then || Then->LinkedTo.Num() != 1) { return false; }
    UEdGraphPin* Original = Then->LinkedTo[0];
    FGraphNodeCreator<UK2Node_IfThenElse> Creator(*Entry->GetGraph());
    UK2Node_IfThenElse* Branch = Creator.CreateNode(false);
    Branch->NodePosX = Entry->NodePosX + 240;
    Branch->NodePosY = Entry->NodePosY;
    Branch->NodeComment = GuardMarker;
    Creator.Finalize();
    Then->BreakLinkTo(Original);
    // Preparing=true has no continuation. Committed/non-item preserves the original link.
    return Connect(AddPreparationValue(Entry, bComponent), Branch->GetConditionPin()) &&
        Connect(Then, Branch->FindPin(UEdGraphSchema_K2::PN_Execute)) &&
        Connect(Branch->GetElsePin(), Original);
}

bool GuardBoolean(UEdGraphNode* Node, FName PinName, bool bComponent, bool bLiteralTrue)
{
    UEdGraphPin* Input = Node ? Node->FindPin(PinName) : nullptr;
    if (!Input || (bLiteralTrue ? Input->LinkedTo.Num() != 0 || Input->DefaultValue != TEXT("true")
                               : Input->LinkedTo.Num() != 1)) { return false; }
    UK2Node_CallFunction* Not = AddCall(Node->GetGraph(),
        UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Not_PreBool")), Node->NodePosX - 240, Node->NodePosY - 160);
    if (!Not || !Connect(AddPreparationValue(Node, bComponent), Not->FindPin(TEXT("A")))) { return false; }
    if (bLiteralTrue) { return Connect(Not->FindPin(UEdGraphSchema_K2::PN_ReturnValue), Input); }
    UEdGraphPin* Original = Input->LinkedTo[0];
    UK2Node_CallFunction* And = AddCall(Node->GetGraph(),
        UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("BooleanAND")), Node->NodePosX - 120, Node->NodePosY - 160);
    if (!And) { return false; }
    Input->BreakLinkTo(Original);
    return Connect(Original, And->FindPin(TEXT("A"))) &&
        Connect(Not->FindPin(UEdGraphSchema_K2::PN_ReturnValue), And->FindPin(TEXT("B"))) &&
        Connect(And->FindPin(UEdGraphSchema_K2::PN_ReturnValue), Input);
}

bool ApplyGuards(const TArray<UBlueprint*>& Blueprints)
{
    struct FEntry { int32 Asset; const TCHAR* Graph; const TCHAR* Id; bool bComponent; };
    const FEntry Entries[] = {
        {0, TEXT("OnInteractStarted"), TEXT("A54714B5426CB2F38B7039B3BDCEC5F2"), false},
        {1, TEXT("OnInteractStarted"), TEXT("81B5BA13416BE04FD00B9BAFF8043BA9"), false},
        {2, TEXT("SetItemPickable"), TEXT("B7BF0CE546CEF3C716B6A7A8C0A93923"), false},
        {2, TEXT("SetMovementVelocity"), TEXT("59FE18FA43EDE6407F8D309FD3958BDE"), false},
        {2, TEXT("EventGraph"), TEXT("F4147B20466C7927D1820780DFC9BB42"), false},
        {3, TEXT("OnInteractPressed"), TEXT("65B8021A4E8D2F0FA6C65095A301FBF3"), true},
        {3, TEXT("OnInteractReleased"), TEXT("11733B5F47A955A1312683936274F12C"), true},
        {3, TEXT("OnInteractStarted"), TEXT("93BC52184CDBEB664D703698FD20403E"), true},
        {3, TEXT("OnInteractFinished"), TEXT("69EA2C4D4B672494100C8C9E63828BC8"), true},
        {3, TEXT("EventGraph"), TEXT("869FF18243C246B3E531AFBC03B1F5FE"), true},
        {3, TEXT("EventGraph"), TEXT("9D17288D4D8F9E1A325D3CB33DC1B723"), true}
    };
    // Fail closed on prior/partial application or unexpected editable topology.
    // Audit mode remains available after application; rerunning Apply never duplicates guards.
    for (int32 Index = 0; Index < 4; ++Index)
    {
        TArray<UEdGraph*> Graphs;
        Blueprints[Index]->GetAllGraphs(Graphs);
        for (UEdGraph* Graph : Graphs)
        {
            for (UEdGraphNode* Node : Graph->Nodes)
            {
                if (Node->NodeComment == GuardMarker)
                {
                    UE_LOG(LogProvisionalDropGuard, Error, TEXT("Guard already present; use read-only audit, do not reapply"));
                    return false;
                }
            }
        }
    }
    TArray<UEdGraphNode*> Nodes;
    for (const FEntry& Entry : Entries)
    {
        UEdGraphNode* Node = FindNode(Blueprints[Entry.Asset], Entry.Graph, Entry.Id);
        UEdGraphPin* Then = Node ? Node->FindPin(UEdGraphSchema_K2::PN_Then) : nullptr;
        if (!Then || Then->LinkedTo.Num() != 1) { return false; }
        Nodes.Add(Node);
    }
    UEdGraphNode* Result = FindNode(Blueprints[0], TEXT("CanInteract"), TEXT("50E27E784F82860BE80D179EDBA88404"));
    UEdGraphNode* Visibility = FindNode(Blueprints[3], TEXT("SetHintWidgetVisibility"), TEXT("B67F9D694FD3C997D2263280A02591EC"));
    UEdGraphPin* Allowed = Result ? Result->FindPin(TEXT("bCanInteract")) : nullptr;
    UEdGraphPin* Visible = Visibility ? Visibility->FindPin(TEXT("bNewVisibility")) : nullptr;
    if (!Allowed || Allowed->LinkedTo.Num() || Allowed->DefaultValue != TEXT("true") ||
        !Visible || Visible->LinkedTo.Num() != 1) { return false; }

    // Preserve only Arrow's local BeginPlay tail. Parent/component initialization
    // has already run once; the narrow commit event resumes the same tail once.
    UEdGraphPin* ArrowTail = Nodes[4]->FindPin(UEdGraphSchema_K2::PN_Then)->LinkedTo[0];
    UEdGraphNode* ExpectedTail = FindNode(Blueprints[2], TEXT("EventGraph"), TEXT("8B741AC748C45F4F1AA807B3B4F5F5C2"));
    if (!ExpectedTail || ArrowTail != ExpectedTail->FindPin(UEdGraphSchema_K2::PN_Execute)) { return false; }
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    {
        if (Index == 4) { continue; } // Parent BeginPlay will call the shared guarded event.
        if (!GuardExec(Nodes[Index], Entries[Index].bComponent)) { return false; }
    }
    if (!GuardBoolean(Result, TEXT("bCanInteract"), false, true) ||
        !GuardBoolean(Visibility, TEXT("bNewVisibility"), true, false)) { return false; }
    FGraphNodeCreator<UK2Node_Event> Creator(*Nodes[4]->GetGraph());
    UK2Node_Event* Event = Creator.CreateNode(false);
    Event->EventReference.SetExternalMember(TEXT("BP_InitializeGameItemGameplay"), AHorizonGameItem::StaticClass());
    Event->bOverrideFunction = true;
    Event->NodePosX = Nodes[4]->NodePosX;
    Event->NodePosY = Nodes[4]->NodePosY + 360;
    Event->NodeComment = GuardMarker;
    Creator.Finalize();
    UEdGraphPin* ParentThen = Nodes[4]->FindPin(UEdGraphSchema_K2::PN_Then);
    ParentThen->BreakLinkTo(ArrowTail);
    UK2Node_CallFunction* Initialize = AddCall(Nodes[4]->GetGraph(),
        AHorizonGameItem::StaticClass()->FindFunctionByName(TEXT("BP_InitializeGameItemGameplay")),
        Nodes[4]->NodePosX + 240, Nodes[4]->NodePosY);
    if (!Initialize || !Connect(ParentThen, Initialize->FindPin(UEdGraphSchema_K2::PN_Execute)) ||
        !Connect(Event->FindPin(UEdGraphSchema_K2::PN_Then), ArrowTail) || !GuardExec(Event, false)) { return false; }
    // Both callers dispatch one guarded event. This authored topology deliberately
    // keeps one input to the original tail, so normal and prepared initialization agree.
    UEdGraphPin* EventThen = Event->FindPin(UEdGraphSchema_K2::PN_Then);
    UK2Node_IfThenElse* EntryGuard = EventThen && EventThen->LinkedTo.Num() == 1
        ? Cast<UK2Node_IfThenElse>(EventThen->LinkedTo[0]->GetOwningNode()) : nullptr;
    if (ParentThen->LinkedTo.Num() != 1 || ParentThen->LinkedTo[0]->GetOwningNode() != Initialize ||
        !EntryGuard || ArrowTail->LinkedTo.Num() != 1 || ArrowTail->LinkedTo[0] != EntryGuard->GetElsePin())
    {
        UE_LOG(LogProvisionalDropGuard, Error, TEXT("Normal and prepared Arrow initialization topology diverged"));
        return false;
    }

    // Compile the full allowed batch before any save; never save all dirty packages.
    for (int32 Index = 0; Index < 4; ++Index)
    {
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprints[Index]);
        FCompilerResultsLog Results;
        FKismetEditorUtilities::CompileBlueprint(Blueprints[Index],
            EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        if (Results.NumErrors || Blueprints[Index]->Status == BS_Error)
        {
            UE_LOG(LogProvisionalDropGuard, Error, TEXT("Guard compilation failed: %s"), *Blueprints[Index]->GetPathName());
            return false;
        }
    }
    for (int32 Index = 0; Index < 4; ++Index)
    {
        UBlueprint* Blueprint = Blueprints[Index];
        UPackage* Package = Blueprint->GetOutermost();
        const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
        FSavePackageArgs SaveArgs;
        SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
        SaveArgs.SaveFlags = SAVE_NoError;
        if (!UPackage::SavePackage(Package, Blueprint, *Filename, SaveArgs)) { return false; }
        UE_LOG(LogProvisionalDropGuard, Display, TEXT("SAVED_GUARD|Package=%s"), *Package->GetName());
    }
    return true;
}
}

UHorizonProvisionalDropGuardCommandlet::UHorizonProvisionalDropGuardCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UHorizonProvisionalDropGuardCommandlet::Main(const FString& Params)
{
    const bool bApply = FParse::Param(*Params, TEXT("Apply"));
    const TCHAR* Paths[] = {
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Base/Blueprint/BP_GameItem_Base"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Misc/CatCoin/Blueprint/BP_MiscItem_CatCoin"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Equip/Weapon/Arrow/_Base/BP_WeaponItem_Arrow_Base"),
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/Interact/Blueprint/Component/BP_InteractObjectComponent"),
        TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_PlayerState"),
        // Read-only consumer evidence; ApplyGuards saves only indices 0..3.
        TEXT("/Game/_HorizonRPGDemo/_Subsystem/Interact/Blueprint/Component/BP_InteractorComponent")
    };
    TArray<UBlueprint*> Blueprints;
    for (const TCHAR* Path : Paths)
    {
        UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, Path);
        if (!Blueprint)
        {
            UE_LOG(LogProvisionalDropGuard, Error, TEXT("Could not load %s"), Path);
            return 1;
        }
        Blueprints.Add(Blueprint);
        if (Blueprint->GetOutermost()->GetName() != Path)
        {
            UE_LOG(LogProvisionalDropGuard, Error, TEXT("Redirected package is outside exact allowlist: %s"), Path);
            return 1;
        }
        if (bApply) { continue; }
        TArray<UEdGraph*> Graphs;
        Blueprint->GetAllGraphs(Graphs);
        for (UEdGraph* Graph : Graphs)
        {
            UE_LOG(LogProvisionalDropGuard, Display, TEXT("GRAPH|Asset=%s|Graph=%s|Nodes=%d"),
                Path, *Graph->GetName(), Graph->Nodes.Num());
            for (UEdGraphNode* Node : Graph->Nodes)
            {
                FString Title = Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString().Replace(TEXT("\n"), TEXT(" "));
                UE_LOG(LogProvisionalDropGuard, Display, TEXT("NODE|Graph=%s|Id=%s|Class=%s|Title=%s"),
                    *Graph->GetName(), *Node->NodeGuid.ToString(), *Node->GetClass()->GetName(), *Title);
                for (UEdGraphPin* Pin : Node->Pins)
                {
                    TArray<FString> Links;
                    for (const UEdGraphPin* Link : Pin->LinkedTo)
                    {
                        Links.Add(Link->GetOwningNode()->NodeGuid.ToString() + TEXT(":") + Link->PinName.ToString());
                    }
                    Links.Sort();
                    UE_LOG(LogProvisionalDropGuard, Display,
                        TEXT("PIN|Node=%s|Name=%s|Direction=%d|Type=%s|Default=%s|Links=%s"),
                        *Node->NodeGuid.ToString(), *Pin->PinName.ToString(), static_cast<int32>(Pin->Direction),
                        *Pin->PinType.PinCategory.ToString(), *Pin->DefaultValue, *FString::Join(Links, TEXT(",")));
                }
            }
        }
        if (Blueprint->GeneratedClass)
        {
            for (TFieldIterator<FProperty> Property(Blueprint->GeneratedClass, EFieldIterationFlags::None);
                Property; ++Property)
            {
                UE_LOG(LogProvisionalDropGuard, Display, TEXT("PROPERTY|Asset=%s|Name=%s|Type=%s"),
                    Path, *Property->GetName(), *Property->GetCPPType());
            }
        }
    }
    return bApply ? (ApplyGuards(Blueprints) ? 0 : 1) : 0;
}
