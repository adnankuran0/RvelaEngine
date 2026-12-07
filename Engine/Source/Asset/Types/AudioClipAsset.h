#pragma once
#include "Asset/Asset.h"
#include "miniaudio/miniaudio.h"
#include <string>
#include <vector>

namespace rv {

    class AudioClipAsset : public Asset
    {
    public:
        static constexpr float STREAMING_DURATION_THRESHOLD = 10.0f;

        explicit AudioClipAsset(AssetUUID uuid) : Asset(uuid) {}

        bool IsValid() const
        {
            if (m_IsStreaming)
                return !m_FilePath.empty() || !m_EncodedData.empty();
            return !m_PCMData.empty();
        }

        bool IsStreaming() const { return m_IsStreaming; }

        void SetStreamingMetadata(ma_format format, ma_uint32 channels, ma_uint32 sampleRate, ma_uint64 frameCount)
        {
            m_IsStreaming = true;
            m_Format = format;
            m_Channels = channels;
            m_SampleRate = sampleRate;
            m_FrameCount = frameCount;
        }

        ma_format GetFormat()     const { return m_Format; }
        ma_uint32 GetChannels()   const { return m_Channels; }
        ma_uint32 GetSampleRate() const { return m_SampleRate; }
        ma_uint64 GetFrameCount() const { return m_FrameCount; }
        float     GetDuration()   const { return m_SampleRate ? (float)m_FrameCount / (float)m_SampleRate : 0.0f; }

        ma_result InitDataSource(ma_audio_buffer_ref* pBufferOut, ma_decoder* pDecoderOut, bool* outUsesDecoder) const
        {
            if (m_IsStreaming)
            {
                ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
                ma_result res = MA_ERROR;
                if (!m_FilePath.empty())
                {
                    res = ma_decoder_init_file(m_FilePath.c_str(), &config, pDecoderOut);
                }
                else if (!m_EncodedData.empty())
                {
                    res = ma_decoder_init_memory(m_EncodedData.data(), m_EncodedData.size(), &config, pDecoderOut);
                }

                if (outUsesDecoder)
                    *outUsesDecoder = (res == MA_SUCCESS);
                return res;
            }

            if (outUsesDecoder)
                *outUsesDecoder = false;
            return ma_audio_buffer_ref_init(m_Format, m_Channels, m_PCMData.data(), m_FrameCount, pBufferOut);
        }

        void CopyFrom(const AudioClipAsset& other)
        {
            m_PCMData = other.m_PCMData;
            m_EncodedData = other.m_EncodedData;
            m_FilePath = other.m_FilePath;
            m_IsStreaming = other.m_IsStreaming;
            m_Format = other.m_Format;
            m_Channels = other.m_Channels;
            m_SampleRate = other.m_SampleRate;
            m_FrameCount = other.m_FrameCount;
        }

    private:
        friend class AudioClipLoader;
        friend class AssetManager;

        std::vector<uint8_t> m_PCMData;
        std::vector<uint8_t> m_EncodedData;
        std::string m_FilePath;
        bool m_IsStreaming = false;
        ma_format m_Format = ma_format_unknown;
        ma_uint32 m_Channels = 0;
        ma_uint32 m_SampleRate = 0;
        ma_uint64 m_FrameCount = 0;
    };

}
