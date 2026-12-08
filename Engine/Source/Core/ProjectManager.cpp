#include "rvelapch.h"
#include "Core/ProjectManager.h"
#include "Core/VFS.h"
#include "Core/Time.h"
#include "Core/Path.h"
#include "Audio/AudioManager.h"
#include "json.hpp"
#include <fstream>
#include <algorithm>

using namespace rv;
using json = nlohmann::json;

namespace {

void SaveProjectFile(const Project& project, const std::string& path)
{
	try
	{
		std::filesystem::create_directories(std::filesystem::path(path).parent_path());

		std::ofstream file(path);
		if (!file.is_open())
		{
			LOG_ERROR("File can not be opened: {}", path);
			return;
		}

		file << project.Serialize();
		file.close();
	}
	catch (const std::exception& e)
	{
		LOG_ERROR("ProjectManager::SaveProjectFile error: {}", e.what());
	}
}

void LoadProjectFile(Project& project, const std::string& path)
{
	if (VFS::Get().IsMounted())
	{
		std::string str;
		if (VFS::Get().ReadTextFile(path, str))
		{
			project.Deserialize(str);
			return;
		}
	}

	std::ifstream file(path);
	if (!file.is_open())
	{
		LOG_ERROR("File can not be opened: {}", path);
		return;
	}
	std::string str((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	project.Deserialize(str);
}

}

std::shared_ptr<Project> ProjectManager::m_ActiveProject;
std::filesystem::path ProjectManager::m_ProjectFolderPath;

bool ProjectManager::CreateProject(const std::string& name, const std::string& parentPath)
{
	std::filesystem::path projectRoot = std::filesystem::path(parentPath) / name;
	std::filesystem::path assetsDir = projectRoot / "Assets";
	std::filesystem::path materialsDir = assetsDir / "Materials";
	std::filesystem::path shadersDir = assetsDir / "Shaders";
	std::filesystem::path modelsDir = assetsDir / "Models";
	std::filesystem::path texturesDir = assetsDir / "Textures";
	std::filesystem::path animationsDir = assetsDir / "Animations";
	std::filesystem::path soundsDir = assetsDir / "Sounds";
	std::filesystem::path prefabsDir = assetsDir / "Prefabs";
	std::filesystem::path scriptsDir = assetsDir / "Scripts";
	std::filesystem::path scenesDir = assetsDir / "Scenes";
	std::filesystem::path projectFile = projectRoot / (name + ".rproj");

	std::error_code ec;
	std::filesystem::create_directories(assetsDir, ec);
	std::filesystem::create_directories(materialsDir, ec);
	std::filesystem::create_directories(shadersDir, ec);
	std::filesystem::create_directories(modelsDir, ec);
	std::filesystem::create_directories(texturesDir, ec);
	std::filesystem::create_directories(animationsDir, ec);
	std::filesystem::create_directories(soundsDir, ec);
	std::filesystem::create_directories(prefabsDir, ec);
	std::filesystem::create_directories(scriptsDir, ec);
	std::filesystem::create_directories(scenesDir, ec);

	std::filesystem::path templateAssets = EDITOR_PATH("TemplateProject/Assets").GetAbsolute();
	if (std::filesystem::exists(templateAssets))
	{
		std::filesystem::copy(templateAssets, assetsDir, 
			std::filesystem::copy_options::recursive | std::filesystem::copy_options::skip_existing, ec);
	}

	std::filesystem::path templateGitignore = EDITOR_PATH("TemplateProject/.gitignore").GetAbsolute();
	if (std::filesystem::exists(templateGitignore))
	{
		std::filesystem::copy_file(templateGitignore, projectRoot / ".gitignore",
			std::filesystem::copy_options::skip_existing, ec);
	}

	std::filesystem::path templateGitattributes = EDITOR_PATH("TemplateProject/.gitattributes").GetAbsolute();
	if (std::filesystem::exists(templateGitattributes))
	{
		std::filesystem::copy_file(templateGitattributes, projectRoot / ".gitattributes",
			std::filesystem::copy_options::skip_existing, ec);
	}

	auto project = std::make_shared<Project>(name, projectRoot.string());
	ProjectSettings settings;
	settings.name = name;
	settings.startScene = "Assets/Scenes/main.rscene";
	project->SetSettings(settings);

	m_ActiveProject = project;
	m_ProjectFolderPath = projectRoot;

	SaveProjectFile(*m_ActiveProject, projectFile.string());
	AddRecentProject(projectFile.string());

	return true;
}

bool ProjectManager::LoadProject(const std::string& projectFilePath)
{
	if (VFS::Get().IsMounted())
	{
		std::string targetPath = projectFilePath;
		if (!VFS::Get().FileExists(targetPath))
		{
			auto files = VFS::Get().ListFiles();
			for (const auto& f : files)
			{
				if (f.ends_with(".rproj"))
				{
					targetPath = f;
					break;
				}
			}
		}

		if (VFS::Get().FileExists(targetPath))
		{
			auto project = std::make_shared<Project>();
			LoadProjectFile(*project, targetPath);
			if (!project->GetBusLayoutJson().empty())
				AudioManager::Get().LoadBusLayout(project->GetBusLayoutJson());
			project->projectFolderPath = "";
			m_ActiveProject = project;
			m_ProjectFolderPath = "";
			return true;
		}
	}

	if (!std::filesystem::exists(projectFilePath))
		return false;

	std::filesystem::path resolvedFolder = std::filesystem::path(projectFilePath).parent_path();
	if (resolvedFolder.filename().string() == "TemplateProject")
	{
		LOG_WARN("Cannot open TemplateProject directly. It is a readonly template!");
		return false;
	}

	auto project = std::make_shared<Project>();
	LoadProjectFile(*project, projectFilePath);
	if (!project->GetBusLayoutJson().empty())
		AudioManager::Get().LoadBusLayout(project->GetBusLayoutJson());

	project->projectFolderPath = resolvedFolder;
	m_ActiveProject = project;
	m_ProjectFolderPath = resolvedFolder;
	Time::SetFixedDeltaTime(1.0f / static_cast<float>(std::max(1, project->GetSettings().physicsTicksPerSecond)));
	SaveActiveProject();

	AddRecentProject(projectFilePath);
	return true;
}

void ProjectManager::SaveActiveProject()
{
	if (m_ActiveProject)
	{
		m_ActiveProject->SetBusLayoutJson(AudioManager::Get().SaveBusLayout().dump());
		std::filesystem::path filePath = m_ActiveProject->projectFolderPath / (m_ActiveProject->name + ".rproj");
		SaveProjectFile(*m_ActiveProject, filePath.string());
	}
}

void ProjectManager::CloseProject()
{
	m_ActiveProject.reset();
	m_ProjectFolderPath.clear();
}

std::filesystem::path ProjectManager::GetAssetDirectory()
{
	return m_ProjectFolderPath / ProjectSettings::AssetDirectory;
}

std::filesystem::path ProjectManager::GetCacheDirectory()
{
	return m_ProjectFolderPath / ProjectSettings::CacheDirectory;
}

std::filesystem::path ProjectManager::GetRecentProjectsFilePath()
{
	return EDITOR_PATH("recent_projects.json").GetAbsolute();
}

std::vector<std::string> ProjectManager::GetRecentProjects()
{
	std::vector<std::string> recents;
	std::filesystem::path filePath = GetRecentProjectsFilePath();

	if (!std::filesystem::exists(filePath))
		return recents;

	std::ifstream file(filePath);
	if (!file.is_open())
		return recents;

	try
	{
		json j;
		file >> j;
		if (j.contains("recentProjects") && j["recentProjects"].is_array())
		{
			for (const auto& item : j["recentProjects"])
			{
				if (item.is_string())
				{
					std::string pathStr = item.get<std::string>();
					if (std::filesystem::exists(pathStr))
					{
						std::filesystem::path p(pathStr);
						if (p.parent_path().filename().string() != "TemplateProject")
						{
							recents.push_back(pathStr);
						}
					}
				}
			}
		}
	}
	catch (...)
	{
	}

	return recents;
}

void ProjectManager::AddRecentProject(const std::string& projectFilePath)
{
	std::vector<std::string> recents = GetRecentProjects();
	std::filesystem::path normalized = std::filesystem::path(projectFilePath).lexically_normal();
	std::string normalizedStr = normalized.string();

	recents.erase(std::remove(recents.begin(), recents.end(), normalizedStr), recents.end());
	recents.insert(recents.begin(), normalizedStr);

	constexpr size_t maxRecent = 10;
	if (recents.size() > maxRecent)
	{
		recents.resize(maxRecent);
	}

	json j;
	j["recentProjects"] = recents;

	std::filesystem::path filePath = GetRecentProjectsFilePath();
	std::error_code ec;
	std::filesystem::create_directories(filePath.parent_path(), ec);

	std::ofstream file(filePath);
	if (file.is_open())
	{
		file << j.dump(4);
	}
}

void ProjectManager::RemoveRecentProject(const std::string& projectFilePath)
{
	std::vector<std::string> recents = GetRecentProjects();
	std::filesystem::path normalized = std::filesystem::path(projectFilePath).lexically_normal();
	std::string normalizedStr = normalized.string();

	recents.erase(std::remove(recents.begin(), recents.end(), normalizedStr), recents.end());

	json j;
	j["recentProjects"] = recents;

	std::filesystem::path filePath = GetRecentProjectsFilePath();
	std::error_code ec;
	std::filesystem::create_directories(filePath.parent_path(), ec);

	std::ofstream file(filePath);
	if (file.is_open())
	{
		file << j.dump(4);
	}
}

void ProjectManager::ClearRecentProjects()
{
	std::filesystem::path filePath = GetRecentProjectsFilePath();
	std::error_code ec;
	std::filesystem::remove(filePath, ec);
}
