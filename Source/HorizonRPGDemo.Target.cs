// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class HorizonRPGDemoTarget : TargetRules
{
	public HorizonRPGDemoTarget( TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		ExtraModuleNames.AddRange( new string[] { "HorizonRPGDemo" } );
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
	}
}
