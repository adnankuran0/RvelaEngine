project "GLAD"
    kind "StaticLib"
    language "C"
    staticruntime "off"
    warnings "Off"

    files
    {
        "GLAD/include/**.h",
        "GLAD/src/**.c"
    }

    includedirs
    {
        "GLAD/include"
    }

    targetdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("../Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    filter "system:windows"
        systemversion "latest"
        buildoptions { "/utf-8", "/MP" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "On"

    filter "configurations:Dist"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "Off"

project "ImGui"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    warnings "Off"

    files
    {
        "ImGui/*.h",
        "ImGui/*.cpp",
        "ImGui/*.c"
    }

    includedirs
    {
        "ImGui",
        "GLFW/include",
        "GLAD/include"
    }

    defines
    {
        "GLFW_INCLUDE_NONE"
    }

    targetdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("../Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    filter "system:windows"
        systemversion "latest"
        buildoptions { "/utf-8", "/MP" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "On"

    filter "configurations:Dist"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "Off"

project "miniz"
    kind "StaticLib"
    language "C"
    staticruntime "off"
    warnings "Off"

    files
    {
        "miniz/miniz.h",
        "miniz/miniz.c"
    }

    includedirs
    {
        "miniz"
    }

    targetdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("../Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    filter "system:windows"
        systemversion "latest"
        buildoptions { "/utf-8", "/MP" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "On"

    filter "configurations:Dist"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "Off"

project "RecastNavigation"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    warnings "Off"

    files
    {
        "recastnavigation/Recast/Include/**.h",
        "recastnavigation/Recast/Source/**.cpp",
        "recastnavigation/Detour/Include/**.h",
        "recastnavigation/Detour/Source/**.cpp",
        "recastnavigation/DetourCrowd/Include/**.h",
        "recastnavigation/DetourCrowd/Source/**.cpp"
    }

    includedirs
    {
        "recastnavigation/Recast/Include",
        "recastnavigation/Detour/Include",
        "recastnavigation/DetourCrowd/Include"
    }

    targetdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("../Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    filter "system:windows"
        systemversion "latest"
        buildoptions { "/utf-8", "/MP" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "On"

    filter "configurations:Dist"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "Off"

project "Jolt"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    warnings "Off"

    files
    {
        "JoltPCH.cpp",
        "Jolt/Jolt/**.h",
        "Jolt/Jolt/**.cpp"
    }

    pchheader "Jolt/Jolt.h"
    pchsource "JoltPCH.cpp"

    includedirs
    {
        "Jolt"
    }

    defines
    {
        "JPH_DEBUG_RENDERER",
        "JPH_OBJECT_STREAM",
        "JPH_USE_SSE4_1",
        "JPH_USE_SSE4_2"
    }

    targetdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("../Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    filter "system:windows"
        systemversion "latest"
        buildoptions { "/utf-8", "/MP" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "On"

    filter "configurations:Dist"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "Off"


project "DirectXTex"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    warnings "Off"

    files
    {
        "DirectXTex/DirectXTex/*.h",
        "DirectXTex/DirectXTex/*.inl",
        "DirectXTex/DirectXTex/*.cpp"
    }

    removefiles
    {
        "DirectXTex/DirectXTex/BCDirectCompute.*",
        "DirectXTex/DirectXTex/DirectXTexCompressGPU.cpp",
        "DirectXTex/DirectXTex/DirectXTexD3D11.cpp",
        "DirectXTex/DirectXTex/DirectXTexD3D12.cpp"
    }

    includedirs
    {
        "DirectXTex/DirectXTex"
    }

    defines
    {
        "_LIB",
        "NOMINMAX"
    }

    targetdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("../Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    filter "system:windows"
        systemversion "latest"
        buildoptions { "/utf-8", "/MP", "/openmp" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "On"

    filter "configurations:Dist"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "Off"

project "meshoptimizer"
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    staticruntime "off"
    warnings "Off"

    files
    {
        "meshoptimizer/src/**.h",
        "meshoptimizer/src/**.cpp"
    }

    includedirs
    {
        "meshoptimizer/src"
    }

    targetdir ("../Binaries/" .. OutputDir .. "/%{prj.name}")
    objdir ("../Binaries/Intermediates/" .. OutputDir .. "/%{prj.name}")

    filter "system:windows"
        systemversion "latest"
        buildoptions { "/utf-8", "/MP" }

    filter "configurations:Debug"
        runtime "Debug"
        symbols "On"

    filter "configurations:Release"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "On"

    filter "configurations:Dist"
        defines { "NDEBUG" }
        runtime "Release"
        optimize "On"
        symbols "Off"