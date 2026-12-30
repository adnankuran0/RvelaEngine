#include "editorpch.h"
#include "Editor.h"

int main(int argc, char** argv)
{
	EditorLaunchOptions options;
	for (int i = 1; i < argc; ++i)
	{
		std::string arg = argv[i];
		if (arg == "--agent-bridge")
		{
			options.enableAgentBridge = true;
		}
		else if (arg == "--no-agent-bridge")
		{
			options.enableAgentBridge = false;
		}
		else if (arg == "--headless")
		{
			options.headless = true;
		}
		else if (arg == "--agent-port" && i + 1 < argc)
		{
			try
			{
				int parsed = std::stoi(argv[++i]);
				if (parsed > 0 && parsed <= 65535)
					options.agentBridgePort = static_cast<uint16_t>(parsed);
			}
			catch (...) {}
		}
		else if (arg == "--project" && i + 1 < argc)
		{
			options.projectPath = argv[++i];
		}
		else if (arg.ends_with(".rproj") && options.projectPath.empty())
		{
			options.projectPath = arg;
		}
	}

	Editor editor(options);
	editor.Run();
}
