// Copyright 1998-2019 Epic Games, Inc. All Rights Reserved.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using Gauntlet;
using System.IO;
using System.IO.Compression;

namespace UnrealGame
{

	public class HorizonRPGDemoTestConfig : UnrealTestConfiguration
	{
		/// <summary>
		/// Map to use
		/// </summary>

		
		[AutoParam]
		public string AdditionalCommandLine = "";
		
		[AutoParam]
		public string ExecCmds = "automation RunTests StartsWith:Plugin+StartsWith:_Game+StartsWith:Project.Functional Tests;Quit";
        
        [AutoParam]
        public string AutomationFilter = "";
        
        [AutoParam]
        public string FixtureDirectory = "";
        

        /// <summary>
        /// Applies these options to the provided app config
        /// </summary>
        /// <param name="AppConfig"></param>
        public override void ApplyToConfig(UnrealAppConfig AppConfig, UnrealSessionRole ConfigRole, IEnumerable<UnrealSessionRole> OtherRoles)
		{
			base.ApplyToConfig(AppConfig, ConfigRole, OtherRoles);

			string Additional = AdditionalCommandLine ?? string.Empty;
			// The CI shard lane selects one Automation filter per fresh client process
			// through -testparam:AutomationFilter=<filter>. The filter is routed through
			// this node instead of AdditionalCommandLine because Build/Base hands
			// AdditionalCommandLine to RunUAT.bat, whose %* forwarding splits a quoted
			// Automation command at its first space and leaves the client with a
			// truncated "-ExecCmds=automation" that never runs a test.
			string Command = string.IsNullOrEmpty(AutomationFilter ?? string.Empty)
				? ExecCmds
				: "automation RunTests " + AutomationFilter + ";Quit";
			// Add the default only when the launch has no explicit ExecCmds.
			if (Additional.IndexOf("-ExecCmds=", StringComparison.OrdinalIgnoreCase) < 0
				&& AppConfig.CommandLine.IndexOf("-ExecCmds=", StringComparison.OrdinalIgnoreCase) < 0)
			{
				AppConfig.CommandLine += " -ExecCmds=\"" + Command + "\"";
			}
			// The frozen published V2 fixture is read from the client command line by
			// Plugin.HorizonRPG.UseCase.LogicalSnapshot.Capacity.FrozenPublishedV2.
			if (!string.IsNullOrEmpty(FixtureDirectory ?? string.Empty))
			{
				AppConfig.CommandLine += " -HorizonCapacityV2FixtureDir=" + FixtureDirectory;
			}
			AppConfig.CommandLine += " -FORCELOGFLUSH " + Additional;
			
	
		}
	}
	public class HorizonRPGDemoTest : UnrealTestNode<HorizonRPGDemoTestConfig>
	{
		public HorizonRPGDemoTest(UnrealTestContext InContext) : base(InContext)
		{
		}

		public override HorizonRPGDemoTestConfig GetConfiguration()
		{
			// Default to one game client; EditorContext selects actual Editor automation.
			HorizonRPGDemoTestConfig Config = base.GetConfiguration();
			Config.MaxDuration = Context.TestParams.ParseValue("MaxDuration", 3000);
			if (Context.TestParams.ParseParam("EditorContext"))
			{
				Config.RequireRole(UnrealTargetRole.Editor);
				return Config;
			}
			int ClientCount = Context.TestParams.ParseValue("numclients", 1);
			bool WithServer = Context.TestParams.ParseParam("server");

			if (ClientCount > 0)
			{
				Config.RequireRoles(UnrealTargetRole.Client, ClientCount);
			}

			if (WithServer)
			{
				Config.RequireRoles(UnrealTargetRole.Server, 1);
			}

			UnrealTestRole ClientRole = Config.RequireRole(UnrealTargetRole.Client);

			//ClientRole.Controllers.Add("HorizonRPGDemo");
			return Config;
		}

	}

}
