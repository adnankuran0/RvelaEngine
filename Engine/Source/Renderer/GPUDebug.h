#pragma once
#include "GLAD/gl.h"

namespace rv {

#if !defined(DIST)

class ScopedGPUDebugGroup
{
public:
	explicit ScopedGPUDebugGroup(const char* name)
	{
		if (glPushDebugGroup && name)
		{
			glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, name);
			m_Active = true;
		}
	}

	~ScopedGPUDebugGroup()
	{
		if (m_Active && glPopDebugGroup)
		{
			glPopDebugGroup();
		}
	}

	ScopedGPUDebugGroup(const ScopedGPUDebugGroup&) = delete;
	ScopedGPUDebugGroup& operator=(const ScopedGPUDebugGroup&) = delete;

private:
	bool m_Active = false;
};

inline void LabelGPUObject(GLenum identifier, GLuint id, const char* name)
{
	if (glObjectLabel && id != 0 && name)
	{
		glObjectLabel(identifier, id, -1, name);
	}
}

#define RV_GPU_DEBUG_CONCAT_IMPL(a, b) a##b
#define RV_GPU_DEBUG_CONCAT(a, b) RV_GPU_DEBUG_CONCAT_IMPL(a, b)
#define RV_GPU_DEBUG_GROUP(name) rv::ScopedGPUDebugGroup RV_GPU_DEBUG_CONCAT(_rvGpuDebugGroup_, __LINE__)(name)
#define RV_GPU_OBJECT_LABEL(identifier, id, name) rv::LabelGPUObject(identifier, id, name)

#else

#define RV_GPU_DEBUG_GROUP(name) ((void)0)
#define RV_GPU_OBJECT_LABEL(identifier, id, name) ((void)0)

#endif

}
