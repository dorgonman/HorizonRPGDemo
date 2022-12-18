// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class HorizonRPGDemoEditorTarget : TargetRules
{
	public HorizonRPGDemoEditorTarget( TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V2;
		ExtraModuleNames.AddRange( new string[] { "HorizonRPGDemo", "HorizonRPGDemoEditor" } );
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_1;
	}
}
