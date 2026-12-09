#pragma once
#include "GLAD/gl.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

namespace rv {

struct alignas(16) GPUInstanceData
{
    glm::mat4 model{ 1.0f };
    glm::mat4 normalMat4{ 1.0f };
    uint32_t entityId = 0;
    float visibilityFade = 1.0f;
    float padding0 = 0.0f;
    float padding1 = 0.0f;
};

class InstanceBatchBuffer
{
public:
    InstanceBatchBuffer() = default;
    ~InstanceBatchBuffer() { Shutdown(); }

    InstanceBatchBuffer(const InstanceBatchBuffer&) = delete;
    InstanceBatchBuffer& operator=(const InstanceBatchBuffer&) = delete;

    void Init(uint32_t initialCapacity = 1024, uint32_t bindingPoint = 7)
    {
        m_BindingPoint = bindingPoint;
        if (m_SSBO == 0)
            glCreateBuffers(1, &m_SSBO);
        Reserve(initialCapacity);
    }

    void Shutdown()
    {
        if (m_SSBO != 0)
        {
            glDeleteBuffers(1, &m_SSBO);
            m_SSBO = 0;
            m_Capacity = 0;
        }
    }

    void Reserve(uint32_t capacity)
    {
        if (capacity <= m_Capacity)
            return;
        m_Capacity = capacity;
        glNamedBufferData(m_SSBO, static_cast<GLsizeiptr>(m_Capacity) * sizeof(GPUInstanceData), nullptr, GL_DYNAMIC_DRAW);
    }

    void Upload(const std::vector<GPUInstanceData>& instances)
    {
        if (instances.empty())
            return;
        if (m_SSBO == 0)
            Init(static_cast<uint32_t>(instances.size()));
        if (instances.size() > m_Capacity)
            Reserve(static_cast<uint32_t>(instances.size() * 2));

        glNamedBufferSubData(m_SSBO, 0, static_cast<GLsizeiptr>(instances.size()) * sizeof(GPUInstanceData), instances.data());
    }

    void Bind() const
    {
        if (m_SSBO != 0)
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, m_BindingPoint, m_SSBO);
    }

    GLuint GetID() const noexcept { return m_SSBO; }
    uint32_t GetBindingPoint() const noexcept { return m_BindingPoint; }

private:
    GLuint m_SSBO = 0;
    uint32_t m_Capacity = 0;
    uint32_t m_BindingPoint = 7;
};

}
