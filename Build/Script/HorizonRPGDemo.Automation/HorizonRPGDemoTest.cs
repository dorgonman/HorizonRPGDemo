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
        public string AutomationFilterFile = "";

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
			// The CI shard lane selects one Automation filter per fresh client process.
			// The filter is read from a per-shard file instead of being passed inline,
			// because the shared runner forwards UAT arguments through RunUAT.bat and
			// cmd.exe splits the argument at the first space and eats one caret per
			// level. An inline filter therefore reached the client truncated: the
			// anchored shards ran zero tests and the main shard missed cases
			// (Jenkins Build/Development #137 and #141).
			string Filter = AutomationFilter ?? string.Empty;
			if (!string.IsNullOrEmpty(AutomationFilterFile ?? string.Empty))
			{
				try
				{
					Filter = System.IO.File.ReadAllText(AutomationFilterFile).Trim();
				}
				catch (System.Exception error)
				{
					System.Console.Error.WriteLine("Unable to read the shard Automation filter file {0}: {1}", AutomationFilterFile, error.Message);
				}
			}
			string Command = string.IsNullOrEmpty(Filter)
				? ExecCmds
				: "automation RunTests " + Filter + ";Quit";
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
