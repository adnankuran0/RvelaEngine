#include "rvelapch.h"
#include "Log.h"
#include "spdlog/sinks/stdout_color_sinks.h"
#include "spdlog/sinks/rotating_file_sink.h"

using namespace rv;

std::shared_ptr<spdlog::logger> RvelaLog::s_Logger;
std::function<void(const std::string&)> RvelaLog::s_LuaLogCallback;

void RvelaLog::Init(const std::string& filePath)
{
    if (s_Logger)
        return;

    auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    consoleSink->set_pattern("[%^%l%$] %v");

    std::vector<spdlog::sink_ptr> sinks{ consoleSink };

    if (!filePath.empty())
    {
        try
        {
            auto fileSink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(filePath, 1024 * 1024 * 5, 3);
            fileSink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
            sinks.push_back(fileSink);
        }
        catch (const spdlog::spdlog_ex& ex)
        {
            std::cerr << "Failed to initialize file log sink: " << ex.what() << std::endl;
        }
    }

    s_Logger = std::make_shared<spdlog::logger>("Rvela", sinks.begin(), sinks.end());
    s_Logger->set_level(spdlog::level::trace);
    s_Logger->flush_on(spdlog::level::warn);
    spdlog::set_default_logger(s_Logger);
}

std::shared_ptr<spdlog::logger>& RvelaLog::GetLogger()
{
    if (!s_Logger)
    {
        Init("log.txt");
    }
    return s_Logger;
}

void RvelaLog::AddSink(spdlog::sink_ptr sink)
{
    if (!sink)
        return;

    auto& logger = GetLogger();
    auto& sinks = logger->sinks();
    if (std::find(sinks.begin(), sinks.end(), sink) == sinks.end())
    {
        sinks.push_back(std::move(sink));
    }
}

void RvelaLog::SetLuaLogCallback(std::function<void(const std::string&)> callback)
{
    s_LuaLogCallback = std::move(callback);
}

void RvelaLog::LogLua(const std::string& text)
{
    if (s_LuaLogCallback)
    {
        s_LuaLogCallback(text);
    }
}
