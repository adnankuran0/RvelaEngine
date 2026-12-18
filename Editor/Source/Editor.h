#pragma once 
#include "Core/Engine.h"
#include <cstdint>
#include <string>

struct EditorLaunchOptions
{
	bool enableAgentBridge = false;
	bool headless = false;
	uint16_t agentBridgePort = 47777;
	std::string projectPath;
};

class Editor
{
public:
	explicit Editor(const EditorLaunchOptions& options = {});
	void Run();

private:
	rv::Engine m_Engine;

};
