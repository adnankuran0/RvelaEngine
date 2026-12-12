#ifndef CUSTOM_SHADER_MACROS_GLSL
#define CUSTOM_SHADER_MACROS_GLSL

#define TIME u_Time
#define MODEL_MATRIX model
#define MODEL model
#define VIEW_MATRIX view
#define PROJECTION_MATRIX projection
#define PROJECTION projection
#define INV_VIEW_MATRIX invView
#define INV_VIEW invView
#define INV_PROJECTION_MATRIX invProjection
#define INV_PROJECTION invProjection
#define CAMERA_POSITION camPos
#define CAMERA_POS camPos
#define VIEWPORT_SIZE windowSize
#define NEAR_PLANE nearPlane
#define FAR_PLANE farPlane

#ifdef RVELA_CUSTOM_VS
#define VIEW view
#endif

#ifdef RVELA_CUSTOM_FS
#define FRAGCOORD gl_FragCoord
#define FRONT_FACING gl_FrontFacing
#define SCREEN_UV (gl_FragCoord.xy / windowSize)
#ifdef RVELA_CUSTOM_FS_WORLDPOS
#define VIEW normalize(camPos - WorldPos)
#else
#define VIEW normalize(camPos - FragPos)
#endif
#endif

#endif
