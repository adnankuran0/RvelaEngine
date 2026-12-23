#pragma once
#include <cstdint>

namespace rv {

constexpr uint32_t MAGIC_TERRAIN = 0x52565452; // "RVTR"
constexpr uint16_t TERRAIN_FILE_VERSION = 1;
constexpr uint16_t TERRAIN_FLAG_COMPRESSED = 1 << 0;
constexpr uint16_t TERRAIN_FLAG_PROP_SAMPLES = 1 << 1;

#pragma pack(push, 1)
struct TerrainTreeInstancePacked
{
    float normX = 0.5f;
    float normZ = 0.5f;
    float rotationY = 0.0f;
    float scale = 1.0f;
    uint32_t prototypeIndex = 0;
    float verticalOffset = 0.0f;
};

struct TerrainPropSamplesPacked
{
    float yaw;
    float scale;
    float orientationX;
    float orientationY;
};

struct TerrainFileHeader
{
    uint32_t magic = MAGIC_TERRAIN;
    uint16_t version = TERRAIN_FILE_VERSION;
    uint16_t flags = TERRAIN_FLAG_COMPRESSED;
    uint32_t heightResolution = 513;
    uint32_t splatResolution = 512;
    uint32_t grassResolution = 512;
    uint32_t grassPrototypeCount = 0;
    uint32_t treeInstanceCount = 0;
    float worldWidth = 256.0f;
    float worldLength = 256.0f;
    float maxHeight = 64.0f;
    uint32_t metadataJsonBytes = 0;
    uint64_t uncompressedPayloadBytes = 0;
    uint64_t compressedPayloadBytes = 0;
};
#pragma pack(pop)

}
