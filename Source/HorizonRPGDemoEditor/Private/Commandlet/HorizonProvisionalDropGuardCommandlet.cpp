#include "Commandlet/HorizonProvisionalDropGuardCommandlet.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Components/ActorComponent.h"
#include "Component/HorizonInventoryBaseManagerComponent.h"
#include "EdGraphSchema_K2.h"
#include "HorizonGameItem.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "HAL/FileManager.h"
#include "Hash/Blake3.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectHash.h"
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

namespace Purchase
{
const TCHAR* PackageName = TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_PlayerState");
const TCHAR* AddId = TEXT("B3BBB2484F17E28A2205E58777ED15F5");
const TCHAR* TruncId = TEXT("046E35104E632D9847E5D18C18A43E05");
const TCHAR* PriceId = TEXT("658A34124FAE1CE58F563FB1183664E2");
const TCHAR* TotalId = TEXT("F40962144923C4CA3AE0E6B691B9A82C");
const TCHAR* CompareId = TEXT("308842734B2D8957E0D98C8C22DF7499");

bool Check(bool Condition, const TCHAR* Message)
{
    if (!Condition) { UE_LOG(LogProvisionalDropGuard, Error, TEXT("PURCHASE_ASSET_ERROR|%s"), Message); }
    return Condition;
}

bool Fingerprint(const FString& Filename, FString& Value)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Filename)) { return false; }
    Value = LexToString(FBlake3::HashBuffer(Bytes.GetData(), Bytes.Num()));
    return true;
}

bool Digest(const FString& Value)
{
    if (Value.Len() != 64) { return false; }
    for (TCHAR Character : Value) if (!FChar::IsHexDigit(Character)) { return false; }
    return true;
}

UEdGraphNode* Node(UBlueprint* Blueprint, const TCHAR* Guid)
{
    FGuid Id;
    if (!FGuid::ParseExact(Guid, EGuidFormats::Digits, Id)) { return nullptr; }
    UEdGraphNode* Found = nullptr;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (UEdGraph* Graph : Graphs) if (Graph && Graph->GetName() == TEXT("BuyItem"))
        for (UEdGraphNode* Entry : Graph->Nodes) if (Entry && Entry->NodeGuid == Id)
        { if (Found) return nullptr; Found = Entry; }
    return Found;
}

UEdGraphPin* Pin(UEdGraphNode* Owner, const TCHAR* Name, const TCHAR* Guid,
    EEdGraphPinDirection Direction, FName Category, FName SubCategory = NAME_None)
{
    FGuid Id;
    if (!Owner || !FGuid::ParseExact(Guid, EGuidFormats::Digits, Id)) { return nullptr; }
    UEdGraphPin* Found = nullptr;
    for (UEdGraphPin* Value : Owner->Pins) if (Value && Value->PinName == Name)
    {
        if (Found || Value->PinId != Id || Value->Direction != Direction || Value->PinType.PinCategory != Category
            || Value->PinType.PinSubCategory != SubCategory || Value->PinType.ContainerType != EPinContainerType::None
            || Value->ParentPin || !Value->SubPins.IsEmpty() || Value->bOrphanedPin) return nullptr;
        Found = Value;
    }
    return Found;
}

bool Links(UEdGraphPin* From, const TArray<UEdGraphPin*>& Expected)
{
    if (!From || From->LinkedTo.Num() != Expected.Num()) { return false; }
    for (UEdGraphPin* To : Expected)
        if (!To || !From->LinkedTo.Contains(To) || !To->LinkedTo.Contains(From)) return false;
    return true;
}

struct FShape
{
    UEdGraphPin* Partial = nullptr;
    UEdGraphPin* Trunc = nullptr;
    UEdGraphPin* Price = nullptr;
    UEdGraphPin* Total = nullptr;
    UEdGraphPin* LoadGeneratedTolerance = nullptr;
    bool bFixed = false;
};

bool Shape(UBlueprint* Blueprint, FShape& Out)
{
    auto* Add = Cast<UK2Node_CallFunction>(Node(Blueprint, AddId));
    auto* Trunc = Cast<UK2Node_CallFunction>(Node(Blueprint, TruncId));
    auto* Price = Cast<UK2Node_CallFunction>(Node(Blueprint, PriceId));
    auto* Total = Cast<UK2Node_CallFunction>(Node(Blueprint, TotalId));
    auto* Compare = Cast<UK2Node_CallFunction>(Node(Blueprint, CompareId));
    UClass* SelfClass = Price ? Price->GetBlueprintClassFromNode() : nullptr;
    UClass* ExpectedSelfClass = Blueprint->SkeletonGeneratedClass ? Blueprint->SkeletonGeneratedClass.Get() : Blueprint->GeneratedClass.Get();
    const FFloatProperty* PriceOutput = Price && Price->GetTargetFunction()
        ? FindFProperty<FFloatProperty>(Price->GetTargetFunction(), TEXT("ItemPrice")) : nullptr;
    if (!Add || !Trunc || !Price || !Total || !Compare || !Blueprint->GeneratedClass
        || !SelfClass || SelfClass != ExpectedSelfClass || SelfClass->ClassGeneratedBy != Blueprint
        || !PriceOutput || !PriceOutput->HasAllPropertyFlags(CPF_Parm | CPF_OutParm)
        || Add->GetTargetFunction() != UHorizonInventoryBaseManagerComponent::StaticClass()->FindFunctionByName(TEXT("AddItem"))
        || Trunc->GetTargetFunction() != UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("FTrunc"))
        || !Price->FunctionReference.IsSelfContext() || Price->FunctionReference.GetMemberName() != TEXT("GetItemDefinitionAndPrice")
        || Price->GetTargetFunction() != SelfClass->FindFunctionByName(TEXT("GetItemDefinitionAndPrice"))
        || Price->GetTargetFunction()->GetOuterUClass() != SelfClass
        || Total->GetClass()->GetPathName() != TEXT("/Script/BlueprintGraph.K2Node_PromotableOperator")
        || Total->GetTargetFunction() != UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("Multiply_DoubleDouble"))
        || Compare->GetClass()->GetPathName() != TEXT("/Script/BlueprintGraph.K2Node_PromotableOperator")
        || Compare->GetTargetFunction() != UKismetMathLibrary::StaticClass()->FindFunctionByName(TEXT("GreaterEqual_DoubleDouble"))) return false;
    Out.Partial = Pin(Add, TEXT("bAllowToFillSlotStack"), TEXT("1003F6D64F3B41E83B13B1921476B18D"), EGPD_Input, UEdGraphSchema_K2::PC_Boolean);
    Out.Trunc = Pin(Trunc, TEXT("A"), TEXT("815F6CF04C99F4C8923972966CA759EF"), EGPD_Input, UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double);
    Out.Price = Pin(Price, TEXT("ItemPrice"), TEXT("41974C2645AC0B092C16BD90EE8A382F"), EGPD_Output, UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Float);
    Out.Total = Pin(Total, TEXT("ReturnValue"), TEXT("5E9CDA304ED641D7D6C239A71E55FCB9"), EGPD_Output, UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double);
    UEdGraphPin* TotalPrice = Pin(Total, TEXT("B"), TEXT("84901DC24822FCB648DD4993B330DB46"), EGPD_Input, UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double);
    UEdGraphPin* Comparison = Pin(Compare, TEXT("B"), TEXT("EB933D7E452EF2E3B6F9C68BD58E5F86"), EGPD_Input, UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double);
    Out.LoadGeneratedTolerance = Compare->FindPin(TEXT("ErrorTolerance"), EGPD_Input);
    if (Compare->Pins.Num() != 4 || !Out.LoadGeneratedTolerance
        || !Out.LoadGeneratedTolerance->bHidden || !Out.LoadGeneratedTolerance->LinkedTo.IsEmpty()
        || Out.LoadGeneratedTolerance->PinType != FEdGraphPinType()
        || Out.LoadGeneratedTolerance->PersistentGuid.IsValid() || Out.LoadGeneratedTolerance->ParentPin
        || !Out.LoadGeneratedTolerance->SubPins.IsEmpty() || Out.LoadGeneratedTolerance->bOrphanedPin
        || !Out.LoadGeneratedTolerance->DefaultValue.IsEmpty()
        || !Out.LoadGeneratedTolerance->AutogeneratedDefaultValue.IsEmpty()
        || Out.LoadGeneratedTolerance->DefaultObject || !Out.LoadGeneratedTolerance->DefaultTextValue.IsEmpty()) return false;
    if (!Out.Partial || !Out.Partial->LinkedTo.IsEmpty() || !Links(TotalPrice, {Out.Price}) || !Links(Comparison, {Out.Total})) return false;
    const bool Old = Out.Partial->DefaultValue == TEXT("true") && Links(Out.Trunc, {Out.Price})
        && Links(Out.Price, {TotalPrice, Out.Trunc}) && Links(Out.Total, {Comparison});
    const bool Fixed = Out.Partial->DefaultValue == TEXT("false") && Links(Out.Trunc, {Out.Total})
        && Links(Out.Price, {TotalPrice}) && Links(Out.Total, {Comparison, Out.Trunc});
    Out.bFixed = Fixed;
    return Old != Fixed;
}

FString Properties(UObject* Object)
{
    TArray<FString> Rows;
    for (TFieldIterator<FProperty> Property(Object->GetClass()); Property; ++Property)
    {
        const FName Name = Property->GetFName();
        // Match the established consumer capture: derived compiler diagnostics are not authored state.
        if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_DuplicateTransient | CPF_NonPIEDuplicateTransient)
            || Name == TEXT("Pins") || Name == TEXT("ErrorType") || Name == TEXT("ErrorMsg")
            || Name == TEXT("bHasCompilerMessage") || Name == TEXT("NodeUpgradeMessage")) continue;
        for (int32 Index = 0; Index < Property->ArrayDim; ++Index)
        {
            FString Value;
            Property->ExportText_InContainer(Index, Value, Object, nullptr, Object, PPF_Delimited);
            Rows.Add(FString::Printf(TEXT("%s[%d]=%s"), *Property->GetName(), Index, *Value));
        }
    }
    Rows.Sort();
    return FString::Join(Rows, TEXT("\n"));
}

bool NormalizePin(const FShape& Scope, UEdGraphPin* Pin, FString& Value, int32& Count)
{
    if (Pin == Scope.Partial)
    {
        const FString Field = FString(TEXT(",DefaultValue=\"")) + Pin->DefaultValue + TEXT("\"");
        if (Value.ReplaceInline(*Field, TEXT(",DefaultValue=\"<APPROVED_PURCHASE_POLICY>\""), ESearchCase::CaseSensitive) != 1) return false;
        ++Count;
    }
    else if (Pin == Scope.Trunc || Pin == Scope.Price || Pin == Scope.Total)
    {
        const FString Token(TEXT(",LinkedTo=("));
        const int32 Start = Value.Find(Token, ESearchCase::CaseSensitive);
        const int32 End = Value.Find(TEXT(")"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Start + Token.Len());
        if (Start == INDEX_NONE || End == INDEX_NONE || Value.Find(Token, ESearchCase::CaseSensitive,
            ESearchDir::FromStart, Start + 1) != INDEX_NONE) return false;
        Value = Value.Left(Start) + TEXT(",LinkedTo=<APPROVED_PURCHASE_EDGE>") + Value.Mid(End + 1);
        ++Count;
    }
    return true;
}

bool Capture(UBlueprint* Blueprint, const FShape& Scope, FString& Protected, FString& Raw)
{
    TArray<FString> Rows, Native;
    const auto Add = [&](const FString& Value) { Rows.Add(Value); Native.Add(Value); };
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    Add(FString::Printf(TEXT("GraphCount=%d"), Graphs.Num()));
    TSet<FGuid> NodeIds;
    int32 Normalized = 0;
    int32 LoadGeneratedIds = 0;
    for (int32 GraphIndex = 0; GraphIndex < Graphs.Num(); ++GraphIndex)
    {
        UEdGraph* Graph = Graphs[GraphIndex];
        if (!Graph) return false;
        Add(FString::Printf(TEXT("Graph[%d]=%s|Properties=%s"), GraphIndex, *Graph->GetPathName(), *Properties(Graph)));
        for (int32 Index = 0; Index < Graph->Nodes.Num(); ++Index)
        {
            UEdGraphNode* Node = Graph->Nodes[Index];
            if (!Node || !Node->NodeGuid.IsValid() || NodeIds.Contains(Node->NodeGuid)) return false;
            NodeIds.Add(Node->NodeGuid);
            Add(FString::Printf(TEXT("Node=%s|Index=%d|Class=%s|Properties=%s"),
                *Node->NodeGuid.ToString(), Index, *Node->GetClass()->GetPathName(), *Properties(Node)));
            TSet<FGuid> PinIds;
            for (int32 PinIndex = 0; PinIndex < Node->Pins.Num(); ++PinIndex)
            {
                UEdGraphPin* Pin = Node->Pins[PinIndex];
                if (!Pin || Pin->GetOwningNode() != Node || !Pin->PinId.IsValid() || PinIds.Contains(Pin->PinId)) return false;
                PinIds.Add(Pin->PinId);
                for (UEdGraphPin* Link : Pin->LinkedTo)
                    if (!Link || !Link->GetOwningNode() || !Link->LinkedTo.Contains(Pin)) return false;
                FString Export;
                if (!Pin->ExportTextItem(Export, PPF_Delimited)) return false;
                const FString Prefix = FString::Printf(TEXT("Pin=%s|Index=%d|"), *Node->NodeGuid.ToString(), PinIndex);
                Native.Add(Prefix + Export);
                if (Pin == Scope.LoadGeneratedTolerance)
                {
                    // UE creates this unused comparison pin on load (UpdatePinsFromFunction).
                    // Preserve its complete raw record; only its generated identity is not authored state.
                    const FString Field = FString::Printf(TEXT("(PinId=%s,"), *Pin->PinId.ToString());
                    if (Export.ReplaceInline(*Field, TEXT("(PinId=<LOAD_GENERATED_TOLERANCE_ID>,"), ESearchCase::CaseSensitive) != 1) return false;
                    ++LoadGeneratedIds;
                }
                if (!NormalizePin(Scope, Pin, Export, Normalized)) return false;
                Rows.Add(Prefix + Export);
            }
        }
    }
    const FProperty* Variables = FindFProperty<FProperty>(UBlueprint::StaticClass(), TEXT("NewVariables"));
    if (!Variables || !Blueprint->GeneratedClass) return false;
    FString Values;
    Variables->ExportText_InContainer(0, Values, Blueprint, nullptr, Blueprint, PPF_Delimited);
    Add(TEXT("VariableDefaults=") + Values);
    UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject();
    if (!CDO) return false;
    Add(TEXT("CDO=") + Properties(CDO));
    TArray<UObject*> Nested;
    GetObjectsWithOuter(CDO, Nested, EGetObjectsFlags::IncludeNestedObjects, RF_Transient);
    for (UObject* Object : Nested) Add(TEXT("CDOChild=") + Object->GetPathName() + TEXT("|") + Properties(Object));
    if (!Blueprint->SimpleConstructionScript) return false;
    Add(TEXT("SCS=") + Properties(Blueprint->SimpleConstructionScript));
    for (USCS_Node* Entry : Blueprint->SimpleConstructionScript->GetAllNodes())
    {
        if (!Entry || !Entry->ComponentTemplate) return false;
        Add(TEXT("SCSNode=") + Entry->GetPathName() + TEXT("|") + Properties(Entry));
        Add(TEXT("SCSTemplate=") + Entry->ComponentTemplate->GetPathName() + TEXT("|") + Properties(Entry->ComponentTemplate));
        TArray<UObject*> Children;
        GetObjectsWithOuter(Entry->ComponentTemplate, Children, EGetObjectsFlags::IncludeNestedObjects, RF_Transient);
        for (UObject* Child : Children) Add(TEXT("SCSTemplateChild=") + Child->GetPathName() + TEXT("|") + Properties(Child));
    }
    const FArrayProperty* Bindings = FindFProperty<FArrayProperty>(Blueprint->GeneratedClass->GetClass(), TEXT("DynamicBindingObjects"));
    const FObjectPropertyBase* Inner = Bindings ? CastField<FObjectPropertyBase>(Bindings->Inner) : nullptr;
    if (!Bindings || !Inner) return false;
    FScriptArrayHelper Entries(Bindings, Bindings->ContainerPtrToValuePtr<void>(Blueprint->GeneratedClass));
    Add(FString::Printf(TEXT("DynamicBindingCount=%d"), Entries.Num()));
    for (int32 Index = 0; Index < Entries.Num(); ++Index)
    {
        UObject* Binding = Inner->GetObjectPropertyValue(Entries.GetRawPtr(Index));
        if (!Binding) return false;
        Add(FString::Printf(TEXT("DynamicBinding[%d]=%s|%s"), Index, *Binding->GetPathName(), *Properties(Binding)));
    }
    Rows.Sort(); Native.Sort();
    Protected = FString::Join(Rows, TEXT("\n"));
    Raw = FString::Join(Native, TEXT("\n"));
    return Normalized == 4 && LoadGeneratedIds == 1 && !Protected.IsEmpty();
}

bool Run(const FString& Params, const FString& Mode)
{
    const bool Repair = Mode == TEXT("Repair");
    FString Directory, ExpectedProject, ExpectedAsset, ExpectedProtectedPath, ExpectedProtectedHash;
    FParse::Value(*Params, TEXT("PurchaseReportDir="), Directory);
    FParse::Value(*Params, TEXT("ExpectedPurchaseProject="), ExpectedProject);
    FParse::Value(*Params, TEXT("ExpectedPurchaseAssetBlake3="), ExpectedAsset);
    FParse::Value(*Params, TEXT("ExpectedPurchaseProtected="), ExpectedProtectedPath);
    FParse::Value(*Params, TEXT("ExpectedPurchaseProtectedBlake3="), ExpectedProtectedHash);
    if (!Check((Repair || Mode == TEXT("Audit")) && !FParse::Param(*Params, TEXT("Apply")), TEXT("Use exactly PurchaseMode=Audit or Repair without Apply"))
        || !Check(!Directory.IsEmpty() && !FPaths::IsRelative(Directory) && !IFileManager::Get().DirectoryExists(*Directory)
            && !IFileManager::Get().FileExists(*Directory), TEXT("PurchaseReportDir must be a fresh absolute directory"))) return false;
    Directory = FPaths::ConvertRelativePathToFull(Directory);
    const FString Filename = FPaths::ConvertRelativePathToFull(FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension()));
    if (!Check(FPaths::IsUnderDirectory(Filename, FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir()))
        && !FPaths::IsUnderDirectory(Directory, FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())), TEXT("Exact asset or report path is outside the allowed route"))
        || !Check(!ExpectedProject.IsEmpty() && !FPaths::IsRelative(ExpectedProject)
            && FPaths::IsSamePath(ExpectedProject, FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath())), TEXT("ExpectedPurchaseProject must match the actual project file"))) return false;
    FString BeforeHash, ExpectedProtected;
    if (!Check(Fingerprint(Filename, BeforeHash), TEXT("Cannot fingerprint exact PlayerState asset"))) return false;
    UE_LOG(LogProvisionalDropGuard, Display, TEXT("PURCHASE_ASSET_FILE|Asset=%s|Blake3=%s|Mode=%s"), PackageName, *BeforeHash, *Mode);
    if (!Check((!Repair && ExpectedAsset.IsEmpty()) || (Digest(ExpectedAsset) && BeforeHash.Equals(ExpectedAsset, ESearchCase::IgnoreCase)),
        TEXT("ExpectedPurchaseAssetBlake3 does not match the actual file"))) return false;
    if (!ExpectedProtectedPath.IsEmpty())
    {
        FString Hash;
        if (!Check(!FPaths::IsRelative(ExpectedProtectedPath) && Digest(ExpectedProtectedHash)
            && Fingerprint(ExpectedProtectedPath, Hash) && Hash.Equals(ExpectedProtectedHash, ESearchCase::IgnoreCase)
            && FFileHelper::LoadFileToString(ExpectedProtected, *ExpectedProtectedPath) && !ExpectedProtected.IsEmpty(),
            TEXT("Expected protected capture path or Blake3 is invalid"))) return false;
    }
    else if (!Check(!Repair && ExpectedProtectedHash.IsEmpty(), TEXT("Repair requires the independently pinned expected protected capture"))) return false;
    if (!Check(IFileManager::Get().MakeDirectory(*Directory, true), TEXT("Cannot create fresh report directory"))) return false;
    if (!Check(IFileManager::Get().Copy(*FPaths::Combine(Directory, TEXT("preimage.uasset")), *Filename, false) == COPY_OK,
        TEXT("Cannot preserve exact preimage"))) return false;
    FString PreimageHash;
    if (!Check(Fingerprint(FPaths::Combine(Directory, TEXT("preimage.uasset")), PreimageHash) && PreimageHash == BeforeHash,
        TEXT("Preserved preimage differs from the admitted file"))) return false;
    TStrongObjectPtr<UBlueprint> Blueprint(LoadObject<UBlueprint>(nullptr,
        *(FString(PackageName) + TEXT(".BP_Demo_PlayerState"))));
    bool Saved = false;
    int32 Errors = 0, Warnings = 0;
    FShape Scope;
    const auto WriteCapture = [&](const TCHAR* Phase, FString& Protected)
    {
        FString Raw;
        const bool Valid = Blueprint.IsValid() && Capture(Blueprint.Get(), Scope, Protected, Raw);
        const bool Written = FFileHelper::SaveStringToFile(Raw, *FPaths::Combine(Directory, FString(Phase) + TEXT("-raw.txt")))
            && FFileHelper::SaveStringToFile(Protected, *FPaths::Combine(Directory, FString(Phase) + TEXT("-protected.txt")));
        return Valid && Written;
    };
    const auto Fail = [&](const TCHAR* Message)
    {
        FString FailedProtected;
        const bool Captured = WriteCapture(TEXT("failed"), FailedProtected);
        const bool Copied = IFileManager::Get().Copy(*FPaths::Combine(Directory, TEXT("failed-current-disk.uasset")), *Filename, false) == COPY_OK;
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("success=false\nsaved=%s\nerrors=%d\nwarnings=%d\nfailedCaptureValid=%s\nfailedDiskPreserved=%s\nreason=%s\n"),
            Saved ? TEXT("true") : TEXT("false"), Errors, Warnings, Captured ? TEXT("true") : TEXT("false"),
            Copied ? TEXT("true") : TEXT("false"), Message), *FPaths::Combine(Directory, TEXT("receipt.txt")));
        return Check(false, Message);
    };
    if (!Blueprint.IsValid() || Blueprint->GetOutermost()->GetName() != PackageName
        || Blueprint->GetPathName() != FString(PackageName) + TEXT(".BP_Demo_PlayerState")
        || Blueprint->GetOutermost()->IsDirty() || !Shape(Blueprint.Get(), Scope)) return Fail(TEXT("Exact clean Blueprint or complete old/fixed purchase topology is unavailable"));
    FString Before;
    if (!WriteCapture(TEXT("before"), Before) || (!ExpectedProtected.IsEmpty() && ExpectedProtected != Before))
        return Fail(TEXT("Before capture failed or differs from the pinned protected baseline"));
    FString ProtectedBeforeHash, WrittenBefore;
    const FString ProtectedBeforeFile = FPaths::Combine(Directory, TEXT("before-protected.txt"));
    if (!Fingerprint(ProtectedBeforeFile, ProtectedBeforeHash)
        || !FFileHelper::LoadFileToString(WrittenBefore, *ProtectedBeforeFile) || WrittenBefore != Before)
        return Fail(TEXT("Written before-protected capture could not be fingerprinted and read back exactly"));
    const bool Changed = Repair && !Scope.bFixed;
    if (Changed)
    {
        const auto* Schema = GetDefault<UEdGraphSchema_K2>();
        if (Schema->CanCreateConnection(Scope.Total, Scope.Trunc).Response != CONNECT_RESPONSE_BREAK_OTHERS_B
            && Schema->CanCreateConnection(Scope.Total, Scope.Trunc).Response != CONNECT_RESPONSE_MAKE)
            return Fail(TEXT("Exact double connection requires an unexpected conversion or link replacement"));
        Blueprint->Modify();
        Scope.Partial->DefaultValue = TEXT("false");
        Scope.Trunc->BreakLinkTo(Scope.Price);
        if (Schema->CanCreateConnection(Scope.Total, Scope.Trunc).Response != CONNECT_RESPONSE_MAKE
            || !Schema->TryCreateConnection(Scope.Total, Scope.Trunc) || !Shape(Blueprint.Get(), Scope) || !Scope.bFixed)
            return Fail(TEXT("Approved two-change mutation did not yield the complete fixed topology"));
        FString After;
        if (!WriteCapture(TEXT("after"), After) || Before != After) return Fail(TEXT("Protected content changed outside the four approved pin fields"));
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint.Get());
        FCompilerResultsLog Results;
        FKismetEditorUtilities::CompileBlueprint(Blueprint.Get(),
            EBlueprintCompileOptions::SkipSave | EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        Errors = Results.NumErrors; Warnings = Results.NumWarnings;
        FString Compiled;
        if (!Shape(Blueprint.Get(), Scope) || !Scope.bFixed || !WriteCapture(TEXT("compiled"), Compiled)
            || Errors || Blueprint->Status == BS_Error || Compiled != Before)
            return Fail(TEXT("Structural compile or exact protected equality failed; target was not saved"));
        FString Current;
        if (!Fingerprint(Filename, Current) || Current != BeforeHash) return Fail(TEXT("Input file changed before the single permitted save"));
        FSavePackageArgs SaveArgs;
        SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
        SaveArgs.SaveFlags = SAVE_NoError;
        Saved = UPackage::SavePackage(Blueprint->GetOutermost(), Blueprint.Get(), *Filename, SaveArgs);
        if (!Saved) return Fail(TEXT("Exact target save failed; inspect retained current bytes without rollback"));
    }
    FString AfterHash;
    if (!Fingerprint(Filename, AfterHash) || (Changed ? AfterHash == BeforeHash : AfterHash != BeforeHash))
        return Fail(TEXT("Saved or read-only file fingerprint invariant failed"));
    const FString Receipt = FString::Printf(TEXT("success=true\nmode=%s\nasset=%s\nbeforeBlake3=%s\nafterBlake3=%s\nprotectedBeforeBlake3=%s\nfixed=%s\nchanged=%s\nsaved=%s\nerrors=%d\nwarnings=%d\nprotectedEqual=true\n"),
        *Mode, PackageName, *BeforeHash, *AfterHash, *ProtectedBeforeHash, Scope.bFixed ? TEXT("true") : TEXT("false"), Changed ? TEXT("true") : TEXT("false"),
        Saved ? TEXT("true") : TEXT("false"), Errors, Warnings);
    if (!FFileHelper::SaveStringToFile(Receipt, *FPaths::Combine(Directory, TEXT("receipt.txt")))) return Fail(TEXT("Cannot preserve final receipt"));
    UE_LOG(LogProvisionalDropGuard, Display, TEXT("PURCHASE_ASSET_COMPLETE|Success=1|Mode=%s|Fixed=%d|Changed=%d|Saved=%d|Errors=%d|Warnings=%d|Before=%s|After=%s|ProtectedBeforeBlake3=%s"),
        *Mode, Scope.bFixed, Changed, Saved, Errors, Warnings, *BeforeHash, *AfterHash, *ProtectedBeforeHash);
    return true;
}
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
    FString PurchaseMode;
    if (FParse::Value(*Params, TEXT("PurchaseMode="), PurchaseMode))
        return Purchase::Run(Params, PurchaseMode) ? 0 : 1;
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
