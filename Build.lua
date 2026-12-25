-- premake5.lua
workspace "Rvela"
    architecture "x64"
    configurations { "Debug", "Release", "Dist" }
    startproject "RvelaEditor"

    filter "system:windows"
        editandcontinue "Off"
        buildoptions { "/EHsc", "/Zc:preprocessor", "/Zc:__cplusplus", "/MP", "/bigobj", "/Zc:inline" }
        defines { 'RVELA_ROOT_DIR="' .. _MAIN_SCRIPT_DIR:gsub('\\', '/') .. '"' }

    filter { "system:windows", "kind:ConsoleApp or WindowedApp" }
        linkoptions { "/ignore:4099", "/ignore:4098" }

    filter { "system:windows", "configurations:Dist", "kind:ConsoleApp or WindowedApp" }
        linkoptions { "/cgthreads:8" }

    filter "configurations:Dist"
        linktimeoptimization "On"

    filter { "configurations:Debug", "kind:ConsoleApp or WindowedApp" }
        linkoptions { "/DEBUG:FASTLINK", "/NODEFAULTLIB:LIBCMT", "/NODEFAULTLIB:LIBCMTD" }

    filter { "configurations:Release", "kind:ConsoleApp or WindowedApp" }
        linkoptions { "/DEBUG:FASTLINK", "/NODEFAULTLIB:LIBCMT" }

    filter {}

OutputDir = "%{cfg.system}-%{cfg.architecture}/%{cfg.buildcfg}"

group "Dependencies"
    include "Vendor/Build-Dependencies.lua"
group ""

include "Editor/Build-Editor.lua"
include "Engine/Build-Engine.lua"
include "Runtime/Build-Runtime.lua"