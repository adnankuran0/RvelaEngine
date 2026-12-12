---@meta RvelaEngine Lua API Definitions
--- This file provides full IntelliSense, Autocomplete, and Type Checking for RvelaEngine in VS Code.
--- Generated for EmmyLua / Lua Language Server (LuaLS / sumneko.lua).

-------------------------------------------------------------------------------
-- MATH TYPES
-------------------------------------------------------------------------------

---@class Vec2
---@field x number
---@field y number
---@field ZERO Vec2 (0, 0)
---@field UP Vec2 (0, 1)
---@field RIGHT Vec2 (1, 0)
---@operator add(Vec2): Vec2
---@operator sub(Vec2): Vec2
---@operator mul(number): Vec2
---@operator div(number): Vec2
---@operator unm: Vec2
local Vec2 = {}

---Creates a new Vec2.
---@overload fun(): Vec2
---@overload fun(x: number, y: number): Vec2
---@param x? number
---@param y? number
---@return Vec2
function Vec2.new(x, y) end

---Returns the length (magnitude) of the vector.
---@return number
function Vec2:Length() end

---Returns the squared length of the vector.
---@return number
function Vec2:LengthSq() end

---Returns a normalized copy of the vector.
---@return Vec2
function Vec2:Normalized() end

---Calculates the dot product with another vector.
---@param other Vec2
---@return number
function Vec2:Dot(other) end

---Calculates the distance to another vector.
---@param other Vec2
---@return number
function Vec2:Distance(other) end

---Linearly interpolates between this vector and target.
---@param target Vec2
---@param t number
---@return Vec2
function Vec2:Lerp(target, t) end

_G.Vec2 = Vec2


---@class Vec3
---@field x number
---@field y number
---@field z number
---@field ZERO Vec3 (0, 0, 0)
---@field UP Vec3 (0, 1, 0)
---@field RIGHT Vec3 (1, 0, 0)
---@field FORWARD Vec3 (0, 0, -1)
---@operator add(Vec3): Vec3
---@operator sub(Vec3): Vec3
---@operator mul(number): Vec3
---@operator div(number): Vec3
---@operator unm: Vec3
local Vec3 = {}

---Creates a new Vec3.
---@overload fun(): Vec3
---@overload fun(x: number, y: number, z: number): Vec3
---@param x? number
---@param y? number
---@param z? number
---@return Vec3
function Vec3.new(x, y, z) end

---Returns the length of the vector.
---@return number
function Vec3:Length() end

---Returns the squared length of the vector.
---@return number
function Vec3:LengthSq() end

---Returns a normalized copy of the vector.
---@return Vec3
function Vec3:Normalized() end

---Calculates the dot product with another vector.
---@param other Vec3
---@return number
function Vec3:Dot(other) end

---Calculates the cross product with another vector.
---@param other Vec3
---@return Vec3
function Vec3:Cross(other) end

---Calculates the distance to another vector.
---@param other Vec3
---@return number
function Vec3:Distance(other) end

---Linearly interpolates between this vector and target.
---@param target Vec3
---@param t number
---@return Vec3
function Vec3:Lerp(target, t) end

---Reflects this vector off a surface normal.
---@param normal Vec3
---@return Vec3
function Vec3:Reflect(normal) end

_G.Vec3 = Vec3


---@class Vec4
---@field x number
---@field y number
---@field z number
---@field w number
---@field r number
---@field g number
---@field b number
---@field a number
---@field ZERO Vec4
---@field ONE Vec4
---@operator add(Vec4): Vec4
---@operator sub(Vec4): Vec4
---@operator mul(number|Vec4): Vec4
---@operator div(number): Vec4
---@operator unm: Vec4
local Vec4 = {}

---Creates a new Vec4 / Color.
---@overload fun(): Vec4
---@overload fun(scalar: number): Vec4
---@overload fun(x: number, y: number, z: number, w: number): Vec4
---@param x? number
---@param y? number
---@param z? number
---@param w? number
---@return Vec4
function Vec4.new(x, y, z, w) end

---Returns the length of the vector.
---@return number
function Vec4:Length() end

---Returns the squared length of the vector.
---@return number
function Vec4:LengthSq() end

---Returns a normalized copy of the vector.
---@return Vec4
function Vec4:Normalized() end

---Calculates the dot product.
---@param other Vec4
---@return number
function Vec4:Dot(other) end

---Calculates distance to another vector.
---@param other Vec4
---@return number
function Vec4:Distance(other) end

---Linearly interpolates between this vector and target.
---@param target Vec4
---@param t number
---@return Vec4
function Vec4:Lerp(target, t) end

_G.Vec4 = Vec4
---@class Color : Vec4
_G.Color = Vec4


---@class Quat
---@operator mul(Quat|Vec3): Quat|Vec3
local Quat = {}

---Creates a new Quaternion.
---@overload fun(): Quat
---@overload fun(w: number, x: number, y: number, z: number): Quat
---@param w? number
---@param x? number
---@param y? number
---@param z? number
---@return Quat
function Quat.new(w, x, y, z) end

---Returns a normalized copy of the quaternion.
---@return Quat
function Quat:Normalized() end

---Converts quaternion to Euler angles (in radians: pitch, yaw, roll).
---@return Vec3
function Quat:ToEuler() end

---Rotates a vector by this quaternion.
---@param v Vec3
---@return Vec3
function Quat:Rotate(v) end

_G.Quat = Quat


---@class Math
Math = {}

---Clamps a value between min and max.
---@param v number
---@param min number
---@param max number
---@return number
function Math.Clamp(v, min, max) end

---Linearly interpolates between a and b by t.
---@param a number
---@param b number
---@param t number
---@return number
function Math.Lerp(a, b, t) end

---Converts degrees to radians.
---@param degrees number
---@return number
function Math.Radians(degrees) end

---Converts radians to degrees.
---@param radians number
---@return number
function Math.Degrees(radians) end

_G.Math = Math


-------------------------------------------------------------------------------
-- ASSET TYPES
-------------------------------------------------------------------------------

---@class AssetHandle
local AssetHandle = {}

---Creates a new AssetHandle.
---@overload fun(): AssetHandle
---@overload fun(uuidStr: string): AssetHandle
---@param uuidStr? string
---@return AssetHandle
function AssetHandle.new(uuidStr) end

---Returns the string representation of the UUID.
---@return string
function AssetHandle:ToString() end

---Checks if this asset handle is valid.
---@return boolean
function AssetHandle:IsValid() end

---Checks if this asset handle is empty/invalid.
---@return boolean
function AssetHandle:IsEmpty() end

---Parses an AssetHandle from a UUID string.
---@param str string
---@return AssetHandle
function AssetHandle.FromString(str) end

---Returns an invalid AssetHandle.
---@return AssetHandle
function AssetHandle.Invalid() end

_G.AssetHandle = AssetHandle
_G.AssetUUID = AssetHandle


---@class AssetManager
AssetManager = {}

---Gets asset UUID by project-relative path (e.g. "Assets/Textures/stone.png").
---@param path string
---@return AssetHandle
function AssetManager.GetByPath(path) end

---Gets asset filesystem path from UUID handle.
---@param handle AssetHandle
---@return string
function AssetManager.GetPath(handle) end

---Checks if an asset with given UUID handle exists in registry.
---@param handle AssetHandle
---@return boolean
function AssetManager.Exists(handle) end

---Resolves an AssetHandle from an AssetHandle or UUID string.
---@param obj AssetHandle|string
---@return AssetHandle
function AssetManager.GetHandle(obj) end

_G.AssetManager = AssetManager
_G.Assets = AssetManager


-------------------------------------------------------------------------------
-- INPUT SYSTEM
-------------------------------------------------------------------------------

---@enum KeyCode
KeyCode = {
    Space = 32,
    Apostrophe = 39,
    Comma = 44,
    Minus = 45,
    Period = 46,
    Slash = 47,
    D0 = 48, D1 = 49, D2 = 50, D3 = 51, D4 = 52,
    D5 = 53, D6 = 54, D7 = 55, D8 = 56, D9 = 57,
    Semicolon = 59,
    Equal = 61,
    A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71, H = 72,
    I = 73, J = 74, K = 75, L = 76, M = 77, N = 78, O = 79, P = 80,
    Q = 81, R = 82, S = 83, T = 84, U = 85, V = 86, W = 87, X = 88,
    Y = 89, Z = 90,
    LeftBracket = 91,
    Backslash = 92,
    RightBracket = 93,
    GraveAccent = 96,
    World1 = 161,
    World2 = 162,
    Escape = 256,
    Enter = 257,
    Tab = 258,
    Backspace = 259,
    Insert = 260,
    Delete = 261,
    Right = 262,
    Left = 263,
    Down = 264,
    Up = 265,
    PageUp = 266,
    PageDown = 267,
    Home = 268,
    End = 269,
    CapsLock = 280,
    ScrollLock = 281,
    NumLock = 282,
    PrintScreen = 283,
    Pause = 284,
    F1 = 290, F2 = 291, F3 = 292, F4 = 293, F5 = 294, F6 = 295,
    F7 = 296, F8 = 297, F9 = 298, F10 = 299, F11 = 300, F12 = 301,
    F13 = 302, F14 = 303, F15 = 304, F16 = 305, F17 = 306,
    F18 = 307, F19 = 308, F20 = 309, F21 = 310, F22 = 311,
    F23 = 312, F24 = 313, F25 = 314,
    KP0 = 320, KP1 = 321, KP2 = 322, KP3 = 323, KP4 = 324,
    KP5 = 325, KP6 = 326, KP7 = 327, KP8 = 328, KP9 = 329,
    KPDecimal = 330,
    KPDivide = 331,
    KPMultiply = 332,
    KPSubtract = 333,
    KPAdd = 334,
    KPEnter = 335,
    KPEqual = 336,
    LeftShift = 340,
    LeftControl = 341,
    LeftAlt = 342,
    LeftSuper = 343,
    RightShift = 344,
    RightControl = 345,
    RightAlt = 346,
    RightSuper = 347,
    Menu = 348,
}
_G.KeyCode = KeyCode

---@enum MouseCode
MouseCode = {
    Button0 = 0,
    Button1 = 1,
    Button2 = 2,
    Button3 = 3,
    Button4 = 4,
    Button5 = 5,
    Button6 = 6,
    Button7 = 7,
    ButtonLast = 7,
    Left = 0,
    Right = 1,
    Middle = 2,
}
_G.MouseCode = MouseCode
_G.MouseButton = MouseCode

---@enum MouseMode
MouseMode = {
    VISIBLE = 0,
    HIDDEN = 1,
    CAPTURED = 2,
}
_G.MouseMode = MouseMode

---@class Input
---@field mouseDelta Vec2 Delta movement of the mouse cursor this frame
---@field mousePosition Vec2 Current mouse cursor position in screen coordinates
---@field mouseScroll Vec2 Scroll wheel delta vector (x, y) this frame
Input = {}

---Checks if a keyboard key is currently held down.
---@param key KeyCode|number
---@return boolean
function Input.IsKeyPressed(key) end

---Checks if a keyboard key was pressed this frame.
---@param key KeyCode|number
---@return boolean
function Input.IsKeyJustPressed(key) end

---Checks if a keyboard key was released this frame.
---@param key KeyCode|number
---@return boolean
function Input.IsKeyJustReleased(key) end

---Checks if a mouse button is currently held down.
---@param button MouseCode|number
---@return boolean
function Input.IsMouseButtonPressed(button) end

---Checks if a mouse button was clicked this frame.
---@param button MouseCode|number
---@return boolean
function Input.IsMouseButtonJustPressed(button) end

---Checks if a mouse button was released this frame.
---@param button MouseCode|number
---@return boolean
function Input.IsMouseButtonJustReleased(button) end

---Returns the current cursor position in screen pixels.
---@return Vec2
function Input.GetMousePosition() end

---Sets the cursor mode (MouseMode.VISIBLE, MouseMode.HIDDEN, MouseMode.CAPTURED).
---@param mode MouseMode|number
function Input.SetMouseMode(mode) end

---Returns the mouse cursor position delta between current and last frame.
---@return Vec2
function Input.GetMouseDelta() end

---Returns the horizontal mouse cursor delta.
---@return number
function Input.GetMouseDeltaX() end

---Returns the vertical mouse cursor delta.
---@return number
function Input.GetMouseDeltaY() end

---Returns the mouse scroll wheel delta vector (x, y).
---@return Vec2
function Input.GetMouseScrollDelta() end

---Returns the horizontal mouse scroll delta.
---@return number
function Input.GetMouseScrollX() end

---Returns the vertical mouse scroll delta.
---@return number
function Input.GetMouseScrollY() end

---Checks if the mouse is currently hovering over an interactive UI element.
---@return boolean
function Input.IsMouseOverUI() end

_G.Input = Input


-------------------------------------------------------------------------------
-- TIME SYSTEM
-------------------------------------------------------------------------------

---@class Time
---@field fps number Current frames per second
---@field deltaTime number Delta time of the last frame in seconds
---@field timeScale number Time scaling factor (e.g. for slow-motion)
---@field time number Total elapsed time since game start in seconds
Time = {}

---Returns the current frames per second (FPS).
---@return number
function Time.GetFPS() end

---Returns the time difference between current and last frame in seconds.
---@return number
function Time.GetDeltaTime() end

---Returns the fixed delta time used for physics updates.
---@return number
function Time.GetFixedDeltaTime() end

---Sets the fixed delta time in seconds used for physics updates.
---@param fixedDt number
function Time.SetFixedDeltaTime(fixedDt) end

---Returns the current time scale factor.
---@return number
function Time.GetTimeScale() end

---Sets the time scale factor (e.g. 0.5 for half speed slow-motion).
---@param scale number
function Time.SetTimeScale(scale) end

---Returns the total elapsed time in seconds.
---@return number
function Time.GetTime() end

---Returns the maximum target FPS (0 = unlimited / uncapped).
---@return integer
function Time.GetMaxFPS() end

---Sets the maximum target FPS (0 = unlimited / uncapped).
---@param maxFPS integer
function Time.SetMaxFPS(maxFPS) end

_G.Time = Time


-------------------------------------------------------------------------------
-- DEBUG & LOGGING SYSTEM
-------------------------------------------------------------------------------

---@class Debug
Debug = {}

---Draws a debug line between two points in 3D world space.
---@param from Vec3 Start position
---@param to Vec3 End position
---@param color? Vec4 Line color (default white)
function Debug.DrawLine(from, to, color) end

---Draws a debug triangle between three points in 3D world space.
---@param a Vec3 First vertex
---@param b Vec3 Second vertex
---@param c Vec3 Third vertex
---@param color? Vec4 Triangle wireframe color (default white)
function Debug.DrawTriangle(a, b, c, color) end

---Draws an axis-aligned debug bounding box in 3D world space.
---@param min Vec3 Minimum world bounds
---@param max Vec3 Maximum world bounds
---@param color? Vec4 Box wireframe color (default white)
function Debug.DrawBox(min, max, color) end

---Logs a message at Trace level.
---@param ... any Values to format and log
function Debug.Trace(...) end

---Logs a message at Debug level.
---@param ... any Values to format and log
function Debug.Debug(...) end

---Logs an informational message.
---@param ... any Values to format and log
function Debug.Info(...) end

---Logs a warning message.
---@param ... any Values to format and log
function Debug.Warn(...) end

---Logs an error message.
---@param ... any Values to format and log
function Debug.Error(...) end

---Logs a fatal/critical error message.
---@param ... any Values to format and log
function Debug.Fatal(...) end

---Alias for Trace.
---@param ... any
function Debug.LogTrace(...) end

---Alias for Debug.
---@param ... any
function Debug.LogDebug(...) end

---Alias for Info.
---@param ... any
function Debug.Log(...) end

---Alias for Info.
---@param ... any
function Debug.LogInfo(...) end

---Alias for Warn.
---@param ... any
function Debug.LogWarning(...) end

---Alias for Error.
---@param ... any
function Debug.LogError(...) end

---Alias for Fatal.
---@param ... any
function Debug.LogFatal(...) end

_G.Debug = Debug


-------------------------------------------------------------------------------
-- ENGINE & APPLICATION
-------------------------------------------------------------------------------

---@class Engine
Engine = {}

---Requests the engine to shut down and terminate the application cleanly.
function Engine.Quit() end

---Alias for Quit.
function Engine.Exit() end

_G.Engine = Engine

---@class Application
Application = {}

---Requests the application to terminate cleanly.
function Application.Quit() end

---Alias for Quit.
function Application.Exit() end

_G.Application = Application


-------------------------------------------------------------------------------
-- ENUMS (WINDOW & DISPLAY & TEXTURES)
-------------------------------------------------------------------------------

---@enum WindowMode
WindowMode = {
    Windowed = 0,
    Minimized = 1,
    Maximized = 2,
    Fullscreen = 3,
}
_G.WindowMode = WindowMode

---@enum StretchMode
StretchMode = {
    Disabled = 0,
    CanvasItems = 1,
    Viewport = 2,
}
_G.StretchMode = StretchMode

---@enum StretchAspect
StretchAspect = {
    Ignore = 0,
    Keep = 1,
    KeepWidth = 2,
    KeepHeight = 3,
    Expand = 4,
}
_G.StretchAspect = StretchAspect

---@enum ScalingFilter
ScalingFilter = {
    Linear = 0,
    Nearest = 1,
}
_G.ScalingFilter = ScalingFilter

---@enum TextureFilter
TextureFilter = {
    Nearest = 1,
    Linear = 2,
    NearestMipmap = 3,
    LinearMipmap = 4,
}
_G.TextureFilter = TextureFilter

---@enum TextureWrap
TextureWrap = {
    Repeat = 1,
    MirrorRepeat = 2,
    ClampToEdge = 3,
    ClampToBorder = 4,
    MirrorClampToEdge = 5,
}
_G.TextureWrap = TextureWrap

---@enum TextureAnisotropy
TextureAnisotropy = {
    Disabled = 1,
    Aniso2x = 2,
    Aniso4x = 3,
    Aniso8x = 4,
    Aniso16x = 5,
}
_G.TextureAnisotropy = TextureAnisotropy

---@enum CursorShape
CursorShape = {
    Arrow = 0,
    IBeam = 1,
    Crosshair = 2,
    Hand = 3,
    HResize = 4,
    VResize = 5,
}
_G.CursorShape = CursorShape

-------------------------------------------------------------------------------
-- WINDOW
-------------------------------------------------------------------------------

---@class Window
Window = {}

---Sets the window title.
---@param title string
function Window.SetTitle(title) end

---Returns the window title.
---@return string
function Window.GetTitle() end

---Sets the window resolution in pixels.
---@param width integer
---@param height integer
function Window.SetSize(width, height) end

---Returns the window width in pixels.
---@return integer
function Window.GetWidth() end

---Returns the window height in pixels.
---@return integer
function Window.GetHeight() end

---Returns the window size as a Vec2.
---@return Vec2
function Window.GetSize() end

---Centers the window on the current monitor.
function Window.Center() end

---Enables or disables vertical synchronization.
---@param vsync boolean
function Window.SetVSync(vsync) end

---Returns whether VSync is enabled.
---@return boolean
function Window.IsVSync() end

---Sets the window mode.
---@param mode WindowMode|integer
function Window.SetWindowMode(mode) end

---Sets the window to fullscreen or windowed mode.
---@param fullscreen boolean
function Window.SetFullscreen(fullscreen) end

---Maximizes or restores the window.
---@param max boolean
function Window.SetMaximized(max) end

---Returns whether the window is maximized.
---@return boolean
function Window.IsMaximized() end

---Sets whether the window is borderless.
---@param borderless boolean
function Window.SetBorderless(borderless) end

---Sets whether the window is resizable.
---@param resizable boolean
function Window.SetResizable(resizable) end

---Sets the window icon from an image path.
---@param path string
---@return boolean success
function Window.SetIcon(path) end

---Resets the window icon to the default icon.
function Window.ResetIcon() end

---Sets a custom cursor icon with an optional hotspot offset.
---@param path string
---@param hotX? integer
---@param hotY? integer
---@return boolean success
function Window.SetCursorIcon(path, hotX, hotY) end

---Alias for SetCursorIcon.
---@param path string
---@param hotX? integer
---@param hotY? integer
---@return boolean success
function Window.SetCustomCursor(path, hotX, hotY) end

---Resets the cursor to the system default cursor.
function Window.ResetCursor() end

---Sets the cursor to a standard system shape.
---@param shape CursorShape|integer
function Window.SetStandardCursor(shape) end

_G.Window = Window

-------------------------------------------------------------------------------
-- PROJECT SETTINGS
-------------------------------------------------------------------------------

---@class ProjectSettings
ProjectSettings = {}

---Returns the project name.
---@return string
function ProjectSettings.GetName() end

---Sets the project name.
---@param name string
function ProjectSettings.SetName(name) end

---Returns the path of the startup scene.
---@return string
function ProjectSettings.GetStartScene() end

---Sets the path of the startup scene.
---@param scenePath string
function ProjectSettings.SetStartScene(scenePath) end

---Returns the absolute directory path of the active project.
---@return string
function ProjectSettings.GetProjectPath() end

---Returns the absolute directory path of the project's Assets folder.
---@return string
function ProjectSettings.GetAssetDirectory() end

---Saves project settings to the project file (.rproj).
---@return boolean success
function ProjectSettings.Save() end

---Returns the base viewport width.
---@return integer
function ProjectSettings.GetViewportWidth() end

---Returns the base viewport height.
---@return integer
function ProjectSettings.GetViewportHeight() end

---Returns the base viewport resolution as a Vec2.
---@return Vec2
function ProjectSettings.GetViewportSize() end

---Sets the base viewport resolution.
---@overload fun(width: integer, height: integer)
---@overload fun(size: Vec2)
---@param width integer|Vec2
---@param height? integer
function ProjectSettings.SetViewportSize(width, height) end

---Returns the default window width.
---@return integer
function ProjectSettings.GetWindowWidth() end

---Returns the default window height.
---@return integer
function ProjectSettings.GetWindowHeight() end

---Returns the window size as a Vec2.
---@return Vec2
function ProjectSettings.GetWindowSize() end

---Sets the window size and resizes the current window.
---@overload fun(width: integer, height: integer)
---@overload fun(size: Vec2)
---@param width integer|Vec2
---@param height? integer
function ProjectSettings.SetWindowSize(width, height) end

---Returns the current window mode.
---@return WindowMode|integer
function ProjectSettings.GetWindowMode() end

---Sets the window mode.
---@param mode WindowMode|integer
function ProjectSettings.SetWindowMode(mode) end

---Returns whether the window is resizable.
---@return boolean
function ProjectSettings.IsResizable() end

---Sets whether the window is resizable.
---@param resizable boolean
function ProjectSettings.SetResizable(resizable) end

---Returns whether the window is borderless.
---@return boolean
function ProjectSettings.IsBorderless() end

---Sets whether the window is borderless.
---@param borderless boolean
function ProjectSettings.SetBorderless(borderless) end

---Returns whether VSync is enabled.
---@return boolean
function ProjectSettings.GetVSync() end

---Sets VSync on or off.
---@param vsync boolean
function ProjectSettings.SetVSync(vsync) end

---Returns the target maximum FPS limit (0 = uncapped).
---@return integer
function ProjectSettings.GetMaxFPS() end

---Sets the target maximum FPS limit (0 = uncapped).
---@param maxFPS integer
function ProjectSettings.SetMaxFPS(maxFPS) end

---Returns the stretch mode used for viewport scaling.
---@return StretchMode|integer
function ProjectSettings.GetStretchMode() end

---Sets the stretch mode used for viewport scaling.
---@param mode StretchMode|integer
function ProjectSettings.SetStretchMode(mode) end

---Returns the stretch aspect mode.
---@return StretchAspect|integer
function ProjectSettings.GetStretchAspect() end

---Sets the stretch aspect mode.
---@param aspect StretchAspect|integer
function ProjectSettings.SetStretchAspect(aspect) end

---Returns the scaling filter (Linear or Nearest).
---@return ScalingFilter|integer
function ProjectSettings.GetScalingFilter() end

---Sets the scaling filter (Linear or Nearest).
---@param filter ScalingFilter|integer
function ProjectSettings.SetScalingFilter(filter) end

---Returns the directional shadow map resolution (e.g. 1024, 2048, 4096).
---@return integer
function ProjectSettings.GetShadowResolution() end

---Sets the directional shadow map resolution.
---@param resolution integer
function ProjectSettings.SetShadowResolution(resolution) end

---Returns the point light shadow map resolution (e.g. 256, 512, 1024, 2048).
---@return integer
function ProjectSettings.GetPointShadowResolution() end

---Sets the point light shadow map resolution.
---@param resolution integer
function ProjectSettings.SetPointShadowResolution(resolution) end

---Returns the spot light shadow map resolution (e.g. 512, 1024, 2048, 4096).
---@return integer
function ProjectSettings.GetSpotShadowResolution() end

---Sets the spot light shadow map resolution.
---@param resolution integer
function ProjectSettings.SetSpotShadowResolution(resolution) end

---Returns whether FXAA (Fast Approximate Anti-Aliasing) is enabled.
---@return boolean
function ProjectSettings.IsFXAAEnabled() end

---Enables or disables FXAA.
---@param enabled boolean
function ProjectSettings.SetFXAAEnabled(enabled) end

---Returns whether SSAO operates at half resolution.
---@return boolean
function ProjectSettings.IsSSAOHalfResolution() end

---Sets whether SSAO operates at half resolution.
---@param halfRes boolean
function ProjectSettings.SetSSAOHalfResolution(halfRes) end

---Returns the number of directional slices for SSAO.
---@return integer
function ProjectSettings.GetSSAOSliceCount() end

---Sets the number of directional slices for SSAO (1..6).
---@param slices integer
function ProjectSettings.SetSSAOSliceCount(slices) end

---Returns the number of steps per slice for SSAO.
---@return integer
function ProjectSettings.GetSSAOStepCount() end

---Sets the number of steps per slice for SSAO (1..8).
---@param steps integer
function ProjectSettings.SetSSAOStepCount(steps) end

---Returns whether contact shadows operate at half resolution.
---@return boolean
function ProjectSettings.IsContactShadowsHalfResolution() end

---Sets whether contact shadows operate at half resolution.
---@param halfRes boolean
function ProjectSettings.SetContactShadowsHalfResolution(halfRes) end

---Returns the number of ray steps for contact shadows.
---@return integer
function ProjectSettings.GetContactShadowsSteps() end

---Sets the number of ray steps for contact shadows (4..64).
---@param steps integer
function ProjectSettings.SetContactShadowsSteps(steps) end

---Returns whether Screen Space Reflections (SSR) operate at half resolution.
---@return boolean
function ProjectSettings.IsSSRHalfResolution() end

---Sets whether Screen Space Reflections (SSR) operate at half resolution.
---@param halfRes boolean
function ProjectSettings.SetSSRHalfResolution(halfRes) end

---Returns the maximum raymarching steps for Screen Space Reflections.
---@return integer
function ProjectSettings.GetSSRMaxSteps() end

---Sets the maximum raymarching steps for Screen Space Reflections (8..128).
---@param steps integer
function ProjectSettings.SetSSRMaxSteps(steps) end

---Returns whether Screen Space Global Illumination (SSGI) operates at half resolution.
---@return boolean
function ProjectSettings.IsSSGIHalfResolution() end

---Sets whether Screen Space Global Illumination (SSGI) operates at half resolution.
---@param halfRes boolean
function ProjectSettings.SetSSGIHalfResolution(halfRes) end

---Returns the ray steps for SSGI.
---@return integer
function ProjectSettings.GetSSGISteps() end

---Sets the ray steps for SSGI (4..64).
---@param steps integer
function ProjectSettings.SetSSGISteps(steps) end

---Returns whether volumetric fog operates at half resolution.
---@return boolean
function ProjectSettings.IsVolumetricFogHalfResolution() end

---Sets whether volumetric fog operates at half resolution.
---@param halfRes boolean
function ProjectSettings.SetVolumetricFogHalfResolution(halfRes) end

---Returns the raymarch step count for volumetric fog.
---@return integer
function ProjectSettings.GetVolumetricFogSteps() end

---Sets the raymarch step count for volumetric fog (8..128).
---@param steps integer
function ProjectSettings.SetVolumetricFogSteps(steps) end

---Returns the sample count for motion blur.
---@return integer
function ProjectSettings.GetMotionBlurSamples() end

---Sets the sample count for motion blur (4..32).
---@param samples integer
function ProjectSettings.SetMotionBlurSamples(samples) end

---Returns the default texture filter mode.
---@return TextureFilter|integer
function ProjectSettings.GetDefaultTextureFilter() end

---Sets the default texture filter mode.
---@param filter TextureFilter|integer
function ProjectSettings.SetDefaultTextureFilter(filter) end

---Returns the default texture wrap mode.
---@return TextureWrap|integer
function ProjectSettings.GetDefaultTextureWrap() end

---Sets the default texture wrap mode.
---@param wrap TextureWrap|integer
function ProjectSettings.SetDefaultTextureWrap(wrap) end

---Returns the default anisotropic filtering level.
---@return TextureAnisotropy|integer
function ProjectSettings.GetDefaultAnisotropy() end

---Sets the default anisotropic filtering level.
---@param aniso TextureAnisotropy|integer
function ProjectSettings.SetDefaultAnisotropy(aniso) end

---Returns the global texture mipmap LOD bias (-2.0..4.0).
---@return number
function ProjectSettings.GetTextureMipBias() end

---Sets the global texture mipmap LOD bias (-2.0..4.0).
---@param bias number
function ProjectSettings.SetTextureMipBias(bias) end

---Returns the global 3D physics gravity vector.
---@return Vec3
function ProjectSettings.GetGravity() end

---Sets the global 3D physics gravity vector.
---@overload fun(gravity: Vec3)
---@overload fun(x: number, y: number, z: number)
---@param gravity Vec3|number
---@param y? number
---@param z? number
function ProjectSettings.SetGravity(gravity, y, z) end

---Returns the physics simulation tick rate in Hz.
---@return integer
function ProjectSettings.GetPhysicsTickRate() end

---Sets the physics simulation tick rate in Hz (15..240). Also updates fixed delta time.
---@param hz integer
function ProjectSettings.SetPhysicsTickRate(hz) end

---Returns the fixed physics delta time in seconds (1.0 / tickRate).
---@return number
function ProjectSettings.GetFixedTimestep() end

---Returns the number of collision sub-steps per physics tick.
---@return integer
function ProjectSettings.GetPhysicsSubSteps() end

---Sets the number of collision sub-steps per physics tick (1..16).
---@param steps integer
function ProjectSettings.SetPhysicsSubSteps(steps) end

---Returns the maximum number of physics bodies.
---@return integer
function ProjectSettings.GetPhysicsMaxBodies() end

---Sets the maximum number of physics bodies.
---@param maxBodies integer
function ProjectSettings.SetPhysicsMaxBodies(maxBodies) end

---Returns the maximum number of physics body pairs.
---@return integer
function ProjectSettings.GetPhysicsMaxBodyPairs() end

---Sets the maximum number of physics body pairs.
---@param maxPairs integer
function ProjectSettings.SetPhysicsMaxBodyPairs(maxPairs) end

---Returns the maximum number of contact constraints.
---@return integer
function ProjectSettings.GetPhysicsMaxContactConstraints() end

---Sets the maximum number of contact constraints.
---@param maxContacts integer
function ProjectSettings.SetPhysicsMaxContactConstraints(maxContacts) end

---Returns the name of a 3D physics layer (1-based index).
---@param layer integer 1-based layer index (1..32)
---@return string
function ProjectSettings.GetPhysicsLayerName(layer) end

---Sets the name of a 3D physics layer (1-based index).
---@param layer integer 1-based layer index (1..32)
---@param name string
function ProjectSettings.SetPhysicsLayerName(layer, name) end

---Calculates the collision bitmask for the given layer names or indices.
---@param ... string|integer Layer names or layer numbers
---@return integer mask
function ProjectSettings.GetPhysicsLayerMask(...) end

---Gets a project setting value by path (Godot style).
---@param settingPath string
---@return any
function ProjectSettings.Get(settingPath) end

---Sets a project setting value by path (Godot style).
---@param settingPath string
---@param value any
---@return boolean success
function ProjectSettings.Set(settingPath, value) end

---Returns whether the given setting path exists in ProjectSettings.
---@param settingPath string
---@return boolean
function ProjectSettings.Has(settingPath) end

_G.ProjectSettings = ProjectSettings
_G.Project = ProjectSettings


-------------------------------------------------------------------------------
-- STORAGE & SAVE SYSTEM
-------------------------------------------------------------------------------

---@class Storage
Storage = {}

---Returns the absolute filesystem directory path used for game saves.
---@return string
function Storage.GetSaveDirectory() end

---Writes string content to a save file in the game saves directory.
---@param filename string File name or relative path inside Saves directory
---@param content string Text content to save
---@return boolean success
function Storage.SaveText(filename, content) end

---Reads text content from a save file in the game saves directory.
---@param filename string File name or relative path inside Saves directory
---@return string? content File content or nil if the file does not exist
function Storage.LoadText(filename) end

---Checks if a file exists in the game saves directory.
---@param filename string File name or relative path inside Saves directory
---@return boolean exists
function Storage.FileExists(filename) end

---Deletes a save file from the game saves directory.
---@param filename string File name or relative path inside Saves directory
---@return boolean success
function Storage.DeleteFile(filename) end

_G.Storage = Storage
_G.SaveSystem = Storage


-------------------------------------------------------------------------------
-- PHYSICS SYSTEM
-------------------------------------------------------------------------------

---@enum MotionType
MotionType = {
    Static = 0,
    Kinematic = 1,
    Dynamic = 2,
}
_G.MotionType = MotionType

---@enum ConstraintType
ConstraintType = {
    Fixed = 0,
    Point = 1,
    Distance = 2,
    Hinge = 3,
    Slider = 4,
    Cone = 5,
}
_G.ConstraintType = ConstraintType

---@enum ConstraintSpace
ConstraintSpace = {
    WorldSpace = 0,
    LocalSpace = 1,
}
_G.ConstraintSpace = ConstraintSpace

---@class CollisionInfo
---@field point Vec3 Collision contact point
---@field normal Vec3 Surface contact normal
---@field other Entity The other entity collided with
---@field isTrigger boolean Whether this contact came from a sensor/trigger body

---@class RaycastResult
---@field hit boolean Whether the ray hit something
---@field distance number Distance from ray origin to hit point
---@field fraction number Fraction along the ray where the hit occurred [0..1]
---@field point Vec3 Contact point in world space
---@field normal Vec3 Surface normal at contact point
---@field entity Entity The entity that was hit
---@field bodyId integer Jolt physics body ID

---@class ShapeCastResult : RaycastResult
---@field hit boolean Whether the shape sweep hit something
---@field distance number Distance swept along direction to hit point
---@field fraction number Fraction along sweep direction where the hit occurred [0..1]
---@field point Vec3 Contact point in world space
---@field normal Vec3 Surface normal at contact point
---@field entity Entity The entity that was hit
---@field bodyId integer Jolt physics body ID

---@class RaycastOptions
---@field origin? Vec3 Ray start point (or `start`)
---@field start? Vec3 Ray start point (or `origin`)
---@field direction? Vec3 Ray direction vector (or `dir`)
---@field dir? Vec3 Ray direction vector (or `direction`)
---@field maxDistance? number Maximum ray distance (or `maxDist`)
---@field maxDist? number Maximum ray distance (or `maxDistance`)
---@field hitInside? boolean Whether to detect hits if starting inside a collider
---@field layerMask? integer 32-bit collision layer mask (or `mask`)
---@field mask? integer 32-bit collision layer mask (or `layerMask`)
---@field exclude? Entity|Entity[] Entity or array of entities to exclude/ignore (or `ignore`)
---@field ignore? Entity|Entity[] Entity or array of entities to exclude/ignore (or `exclude`)

---@class SphereCastOptions
---@field origin? Vec3 Sphere start center (or `start`)
---@field start? Vec3 Sphere start center (or `origin`)
---@field radius? number Sphere radius (default 0.5)
---@field direction? Vec3 Cast direction (or `dir`)
---@field dir? Vec3 Cast direction (or `direction`)
---@field maxDistance? number Maximum sweep distance (or `maxDist`)
---@field maxDist? number Maximum sweep distance (or `maxDistance`)
---@field hitInside? boolean Whether to detect hits if starting inside a collider
---@field exclude? Entity|Entity[] Entity or array of entities to exclude/ignore (or `ignore`)
---@field ignore? Entity|Entity[] Entity or array of entities to exclude/ignore (or `exclude`)

---@class BoxCastOptions
---@field origin? Vec3 Box start center (or `start`)
---@field start? Vec3 Box start center (or `origin`)
---@field halfExtents? Vec3 Half dimensions of the box (or `size`)
---@field size? Vec3 Full box size (converted to halfExtents)
---@field rotation? Quat Orientation of the box during cast
---@field direction? Vec3 Cast direction (or `dir`)
---@field dir? Vec3 Cast direction (or `direction`)
---@field maxDistance? number Maximum sweep distance (or `maxDist`)
---@field maxDist? number Maximum sweep distance (or `maxDistance`)
---@field hitInside? boolean Whether to detect hits if starting inside a collider
---@field exclude? Entity|Entity[] Entity or array of entities to exclude/ignore (or `ignore`)
---@field ignore? Entity|Entity[] Entity or array of entities to exclude/ignore (or `exclude`)

---@class CapsuleCastOptions
---@field origin? Vec3 Capsule start center (or `start`)
---@field start? Vec3 Capsule start center (or `origin`)
---@field radius? number Radius of capsule hemisphere caps (default 0.5)
---@field halfHeight? number Half height of the capsule cylinder section (default 1.0)
---@field rotation? Quat Orientation of the capsule during cast
---@field direction? Vec3 Cast direction (or `dir`)
---@field dir? Vec3 Cast direction (or `direction`)
---@field maxDistance? number Maximum sweep distance (or `maxDist`)
---@field maxDist? number Maximum sweep distance (or `maxDistance`)
---@field hitInside? boolean Whether to detect hits if starting inside a collider
---@field exclude? Entity|Entity[] Entity or array of entities to exclude/ignore (or `ignore`)
---@field ignore? Entity|Entity[] Entity or array of entities to exclude/ignore (or `exclude`)

---@class ConstraintHandle
---@field id integer Unique constraint runtime ID
---@field enabled boolean Whether constraint is currently active
local ConstraintHandle = {}

---Checks whether constraint is currently valid and active in physics world.
---@return boolean
function ConstraintHandle:IsValid() end

---Destroys this constraint and removes it from the physics world.
function ConstraintHandle:Destroy() end

---Enables or disables this constraint.
---@param enabled boolean
function ConstraintHandle:SetEnabled(enabled) end

---Returns whether this constraint is enabled.
---@return boolean
function ConstraintHandle:IsEnabled() end

---Sets angular limits for a hinge constraint in radians.
---@param minAngle number Minimum angle in radians
---@param maxAngle number Maximum angle in radians
function ConstraintHandle:SetHingeLimits(minAngle, maxAngle) end

---Configures the drive motor on a hinge constraint.
---@param enabled boolean
---@param targetVelocity number Target angular velocity (rad/s)
---@param maxTorque number Maximum motor torque
function ConstraintHandle:SetHingeMotor(enabled, targetVelocity, maxTorque) end

---Gets the current rotation angle of a hinge constraint in radians.
---@return number
function ConstraintHandle:GetHingeAngle() end

---Sets linear translation limits for a slider constraint.
---@param minLimit number Minimum linear offset
---@param maxLimit number Maximum linear offset
function ConstraintHandle:SetSliderLimits(minLimit, maxLimit) end

---Configures the drive motor on a slider constraint.
---@param enabled boolean
---@param targetVelocity number Target linear velocity
---@param maxForce number Maximum motor force
function ConstraintHandle:SetSliderMotor(enabled, targetVelocity, maxForce) end

---Gets the current linear position of a slider constraint.
---@return number
function ConstraintHandle:GetSliderPosition() end

---Sets min and max distance limits for a distance constraint.
---@param minDistance number Minimum distance (-1 for free/unlimited)
---@param maxDistance number Maximum distance (-1 for free/unlimited)
function ConstraintHandle:SetDistanceRange(minDistance, maxDistance) end

---@class Physics
Physics = {}

---Casts a ray into the physics world using a RaycastOptions table and returns the closest hit.
---@param options RaycastOptions Options table specifying origin, dir, maxDistance, hitInside, ignore, layerMask
---@return RaycastResult
function Physics.Raycast(options) end

---Casts a ray and returns all hits along the ray sorted from closest to farthest.
---@param options RaycastOptions Options table specifying origin, dir, maxDistance, hitInside, ignore, layerMask
---@return RaycastResult[]
function Physics.RaycastAll(options) end

---Sweeps a sphere along a direction vector and returns the closest hit.
---@overload fun(options: SphereCastOptions): ShapeCastResult
---@param start Vec3 Center of the sphere at start
---@param radius number Sphere radius
---@param dir Vec3 Sweep direction vector
---@param maxDistance? number Maximum sweep distance (default 1000)
---@param hitInside? boolean Whether to detect hits if starting inside a collider (default false)
---@param exclude? Entity|Entity[] Entity or array of entities to exclude/ignore
---@return ShapeCastResult
function Physics.SphereCast(start, radius, dir, maxDistance, hitInside, exclude) end

---Sweeps a sphere and returns all hits along the sweep sorted closest to farthest.
---@overload fun(options: SphereCastOptions): ShapeCastResult[]
---@param start Vec3 Center of the sphere at start
---@param radius number Sphere radius
---@param dir Vec3 Sweep direction vector
---@param maxDistance? number Maximum sweep distance (default 1000)
---@param hitInside? boolean Whether to detect hits if starting inside a collider (default false)
---@param exclude? Entity|Entity[] Entity or array of entities to exclude/ignore
---@return ShapeCastResult[]
function Physics.SphereCastAll(start, radius, dir, maxDistance, hitInside, exclude) end

---Sweeps an oriented box along a direction vector and returns the closest hit.
---@overload fun(options: BoxCastOptions): ShapeCastResult
---@param start Vec3 Center of the box at start
---@param halfExtents Vec3 Half-size of the box
---@param rotation Quat Orientation of the box
---@param dir Vec3 Sweep direction vector
---@param maxDistance? number Maximum sweep distance (default 1000)
---@param hitInside? boolean Whether to detect hits if starting inside a collider (default false)
---@param exclude? Entity|Entity[] Entity or array of entities to exclude/ignore
---@return ShapeCastResult
function Physics.BoxCast(start, halfExtents, rotation, dir, maxDistance, hitInside, exclude) end

---Sweeps an oriented box and returns all hits along the sweep sorted closest to farthest.
---@overload fun(options: BoxCastOptions): ShapeCastResult[]
---@param start Vec3 Center of the box at start
---@param halfExtents Vec3 Half-size of the box
---@param rotation Quat Orientation of the box
---@param dir Vec3 Sweep direction vector
---@param maxDistance? number Maximum sweep distance (default 1000)
---@param hitInside? boolean Whether to detect hits if starting inside a collider (default false)
---@param exclude? Entity|Entity[] Entity or array of entities to exclude/ignore
---@return ShapeCastResult[]
function Physics.BoxCastAll(start, halfExtents, rotation, dir, maxDistance, hitInside, exclude) end

---Sweeps an oriented capsule along a direction vector and returns the closest hit.
---@overload fun(options: CapsuleCastOptions): ShapeCastResult
---@param start Vec3 Center of the capsule at start
---@param radius number Capsule radius
---@param halfHeight number Capsule cylinder half-height
---@param rotation Quat Orientation of the capsule
---@param dir Vec3 Sweep direction vector
---@param maxDistance? number Maximum sweep distance (default 1000)
---@param hitInside? boolean Whether to detect hits if starting inside a collider (default false)
---@param exclude? Entity|Entity[] Entity or array of entities to exclude/ignore
---@return ShapeCastResult
function Physics.CapsuleCast(start, radius, halfHeight, rotation, dir, maxDistance, hitInside, exclude) end

---Sweeps an oriented capsule and returns all hits along the sweep sorted closest to farthest.
---@overload fun(options: CapsuleCastOptions): ShapeCastResult[]
---@param start Vec3 Center of the capsule at start
---@param radius number Capsule radius
---@param halfHeight number Capsule cylinder half-height
---@param rotation Quat Orientation of the capsule
---@param dir Vec3 Sweep direction vector
---@param maxDistance? number Maximum sweep distance (default 1000)
---@param hitInside? boolean Whether to detect hits if starting inside a collider (default false)
---@param exclude? Entity|Entity[] Entity or array of entities to exclude/ignore
---@return ShapeCastResult[]
function Physics.CapsuleCastAll(start, radius, halfHeight, rotation, dir, maxDistance, hitInside, exclude) end

---Creates a dynamic fixed (weld) constraint between two bodies or body and world.
---@param bodyA Entity|RigidbodyComponent
---@param bodyB? Entity|RigidbodyComponent nil for world anchor
---@param autoDetect? boolean Automatically lock current relative transform (default true)
---@return ConstraintHandle
function Physics.CreateFixedConstraint(bodyA, bodyB, autoDetect) end

---Creates a dynamic point-to-point (ball-socket) constraint.
---@param bodyA Entity|RigidbodyComponent
---@param bodyB? Entity|RigidbodyComponent nil for world anchor
---@param pivot? Vec3 Pivot location (default vec3(0,0,0))
---@param worldSpace? boolean Whether pivot is in world space (default true)
---@return ConstraintHandle
function Physics.CreatePointConstraint(bodyA, bodyB, pivot, worldSpace) end

---Creates a dynamic distance constraint between two bodies.
---@param bodyA Entity|RigidbodyComponent
---@param bodyB? Entity|RigidbodyComponent nil for world anchor
---@param pointA? Vec3 Attachment point on body A
---@param pointB? Vec3 Attachment point on body B
---@param minDistance? number Minimum distance (-1 for free/unlimited)
---@param maxDistance? number Maximum distance (-1 for free/unlimited)
---@param worldSpace? boolean Whether points are in world space (default true)
---@return ConstraintHandle
function Physics.CreateDistanceConstraint(bodyA, bodyB, pointA, pointB, minDistance, maxDistance, worldSpace) end

---Creates a dynamic hinge (revolute) constraint.
---@param bodyA Entity|RigidbodyComponent
---@param bodyB? Entity|RigidbodyComponent nil for world anchor
---@param pivot? Vec3 Hinge pivot position
---@param axis? Vec3 Hinge rotation axis (default vec3(0,1,0))
---@param minAngle? number Minimum rotation limit in radians
---@param maxAngle? number Maximum rotation limit in radians
---@param worldSpace? boolean Whether pivot/axis are in world space (default true)
---@return ConstraintHandle
function Physics.CreateHingeConstraint(bodyA, bodyB, pivot, axis, minAngle, maxAngle, worldSpace) end

---Creates a dynamic slider (prismatic) constraint.
---@param bodyA Entity|RigidbodyComponent
---@param bodyB? Entity|RigidbodyComponent nil for world anchor
---@param sliderAxis? Vec3 Slider direction axis (default vec3(1,0,0))
---@param minLimit? number Minimum slide limit
---@param maxLimit? number Maximum slide limit
---@param worldSpace? boolean Whether axis is in world space (default true)
---@return ConstraintHandle
function Physics.CreateSliderConstraint(bodyA, bodyB, sliderAxis, minLimit, maxLimit, worldSpace) end

---Creates a dynamic cone constraint (spherical limit).
---@param bodyA Entity|RigidbodyComponent
---@param bodyB? Entity|RigidbodyComponent nil for world anchor
---@param pivot? Vec3 Cone apex pivot position
---@param axis? Vec3 Cone centerline axis (default vec3(0,1,0))
---@param halfAngle? number Half angle cone aperture in radians
---@param worldSpace? boolean Whether pivot/axis are in world space (default true)
---@return ConstraintHandle
function Physics.CreateConeConstraint(bodyA, bodyB, pivot, axis, halfAngle, worldSpace) end

---Destroys a constraint in the physics world.
---@param constraint ConstraintHandle|integer
---@return boolean
function Physics.DestroyConstraint(constraint) end

---Gets the configured name of a physics layer from Project Settings (1-based index 1..32).
---@param layer integer Layer number (1..32)
---@return string
function Physics.GetLayerName(layer) end

---Calculates the combined 32-bit layer bitmask from one or more layer names or 1-based layer indices.
---@param ... string|integer Layer names (e.g. "Player", "Enemies") or layer indices (1..32)
---@return integer mask
function Physics.GetLayerMask(...) end

_G.Physics = Physics


-------------------------------------------------------------------------------
-- AUDIO SYSTEM
-------------------------------------------------------------------------------

---@enum AttenuationModel
AttenuationModel = {
    None = 0,
    Inverse = 1,
    Linear = 2,
    Exponential = 3,
}
_G.AttenuationModel = AttenuationModel

---@enum AudioEffectType
AudioEffectType = {
    Reverb = 0,
    Limiter = 1,
    Distortion = 2,
    Delay = 3,
    Filter = 4,
    Equalizer = 5,
}
_G.AudioEffectType = AudioEffectType

---@enum DistortionType
DistortionType = {
    SoftClip = 0,
    HardClip = 1,
    Tanh = 2,
    Foldback = 3,
    Bitcrush = 4,
}
_G.DistortionType = DistortionType

---@enum FilterType
FilterType = {
    LowPass = 0,
    HighPass = 1,
    BandPass = 2,
    Notch = 3,
}
_G.FilterType = FilterType

---@class AudioEffect
---@field enabled boolean
---@field GetType fun(self: AudioEffect): AudioEffectType

---@class AudioFilterEffect : AudioEffect
---@field type FilterType
---@field filterType FilterType
---@field cutoff number Cutoff frequency in Hz (20..20000)
---@field cutoffFrequency number Cutoff frequency in Hz (20..20000)
---@field resonance number Resonance / Q factor (0.1..10.0)
---@field q number Resonance / Q factor (0.1..10.0)

---@class AudioReverbEffect : AudioEffect
---@field roomSize number [0..1]
---@field damping number [0..1]
---@field width number [0..1]
---@field wet number [0..1]
---@field dry number [0..1]
---@field freeze boolean

---@class AudioDelayEffect : AudioEffect
---@field delayTime number Delay in seconds [0.01..2.0]
---@field feedback number Feedback amount [0..0.95]
---@field mix number Dry/Wet mix [0..1]
---@field pingPong boolean

---@class AudioDistortionEffect : AudioEffect
---@field type DistortionType
---@field distortionType DistortionType
---@field drive number Drive multiplier
---@field tone number Tone [0..1]
---@field bits integer Bit depth [2..16]

---@class AudioLimiterEffect : AudioEffect
---@field thresholdDb number Threshold in dB
---@field ceilingDb number Ceiling in dB
---@field releaseMs number Release in ms
---@field makeupGainDb number Makeup gain in dB
---@field currentGainReduction number Read-only current gain reduction

---@class AudioEqualizerEffect : AudioEffect
---@field lowGainDb number Low gain [-24..24] dB
---@field midGainDb number Mid gain [-24..24] dB
---@field highGainDb number High gain [-24..24] dB
---@field lowCutoff number Low cutoff frequency in Hz
---@field highCutoff number High cutoff frequency in Hz

---@class Audio
Audio = {}

---Sets the volume of an audio bus.
---@param busID integer
---@param volume number
function Audio.SetBusVolume(busID, volume) end

---Gets the volume of an audio bus.
---@param busID integer
---@return number
function Audio.GetBusVolume(busID) end

---Gets the numeric ID of an audio bus by name.
---@param name string
---@return integer
function Audio.GetBusID(name) end

---Sets the parent bus for routing.
---@param busID integer
---@param parentID integer
function Audio.SetParentBus(busID, parentID) end

---Adds an effect to an audio bus.
---@param busID integer
---@param type AudioEffectType
---@return AudioEffect?
function Audio.AddBusEffect(busID, type) end

---Gets an effect from an audio bus by 0-based index.
---@param busID integer
---@param index integer
---@return AudioEffect?
function Audio.GetBusEffect(busID, index) end

---Gets the first effect of a specific type from an audio bus.
---@param busID integer
---@param type AudioEffectType
---@return AudioEffect?
function Audio.GetBusEffectByType(busID, type) end

---Gets the filter effect on an audio bus if present.
---@param busID integer
---@return AudioFilterEffect?
function Audio.GetBusFilterEffect(busID) end

---Gets total number of effects on a bus.
---@param busID integer
---@return integer
function Audio.GetBusEffectCount(busID) end

---Gets all effects on a bus as a 1-indexed table.
---@param busID integer
---@return AudioEffect[]
function Audio.GetBusEffects(busID) end

---Removes an effect from an audio bus by 0-based index.
---@param busID integer
---@param index integer
function Audio.RemoveBusEffect(busID, index) end

_G.Audio = Audio


-------------------------------------------------------------------------------
-- ANIMATION SYSTEM
-------------------------------------------------------------------------------

---@enum LoopMode
LoopMode = {
    None = 0,
    Linear = 1,
    PingPong = 2,
}
_G.LoopMode = LoopMode

---@enum EaseType
EaseType = {
    Linear = 0,
    EaseIn = 1,
    EaseOut = 2,
    EaseInOut = 3,
    EaseOutIn = 4,
    Zero = 5,
}
_G.EaseType = EaseType


-------------------------------------------------------------------------------
-- PARTICLE SYSTEM
-------------------------------------------------------------------------------

---@enum ParticleEmitterShape
ParticleEmitterShape = {
    Point = 0,
    Sphere = 1,
    SphereSurface = 2,
    Box = 3,
}
_G.ParticleEmitterShape = ParticleEmitterShape


-------------------------------------------------------------------------------
-- COMPONENTS
-------------------------------------------------------------------------------

---@class ComponentHandle
local ComponentHandle = {}
---@return boolean
function ComponentHandle:IsValid() end

---@class TransformComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field position Vec3 Local position
---@field worldPosition Vec3 World position (read-only)
---@field rotation Quat Local rotation quaternion
---@field worldRotation Quat World rotation quaternion (read-only)
---@field eulerRotation Vec3 Local Euler angles in degrees (pitch, yaw, roll)
---@field scale Vec3 Local scale
---@field worldScale Vec3 World scale (read-only)
---@field forward Vec3 Forward direction vector (read-only)
---@field up Vec3 Up direction vector (read-only)
---@field right Vec3 Right direction vector (read-only)
local TransformComponent = {}
---Rotates transform by an angle around an axis in local space.
---@param angleDeg number Angle in degrees
---@param axis Vec3 Axis of rotation (e.g. Vec3.UP)
function TransformComponent:Rotate(angleDeg, axis) end
---Translates local position by vector.
---@param delta Vec3
function TransformComponent:Translate(delta) end
---Rotates transform to point towards target position.
---@param target Vec3
---@param up Vec3
function TransformComponent:LookAt(target, up) end

---@class CameraComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field fov number Field of view in degrees

---@class DirectionalLightComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field color Vec3 Light color (RGB)
---@field intensity number Light intensity
---@field shadowBias number Shadow depth bias
---@field blurRadius number Shadow PCF blur radius
---@field castShadows boolean Whether light casts shadows
---@field reverseCullFace boolean Shadow reverse culling

---@class PointLightComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field color Vec3 Light color (RGB)
---@field intensity number Light intensity
---@field radius number Light radius in world units
---@field falloff number Attenuation falloff
---@field castShadows boolean Whether point light casts shadows
---@field reverseCullFace boolean Shadow reverse culling
---@field shadowBias number Shadow depth bias
---@field blurRadius number Shadow blur radius

---@class SpotLightComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field color Vec3 Light color (RGB)
---@field intensity number Light intensity
---@field radius number Light reach distance in world units
---@field innerAngle number Inner cone angle in degrees
---@field outerAngle number Outer cone angle in degrees
---@field castShadows boolean Whether spot light casts shadows
---@field reverseCullFace boolean Shadow reverse culling
---@field shadowBias number Shadow depth bias
---@field blurRadius number Shadow blur radius

---@class MeshRendererComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field castShadow boolean Whether mesh casts shadow

---@class MaterialComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field albedoColor Vec4 Base albedo color (RGBA)
---@field emissiveColor Vec3 Emissive color (RGB)
---@field emissiveIntensity number Emissive brightness multiplier
---@field metallic number Metallic factor [0..1]
---@field specular number Specular factor [0..1]
---@field roughness number Roughness factor [0..1]
---@field ao number Ambient occlusion factor [0..1]
---@field normalScale number Normal map intensity scale
---@field heightScale number Parallax displacement height scale
---@field invertHeight boolean Invert parallax height displacement
---@field uvScale Vec2 UV tiling scale
---@field uvOffset Vec2 UV scroll offset
local MaterialComponent = {}
---Checks if the material uses a custom shader.
---@return boolean
function MaterialComponent:HasCustomShader() end
---Sets a custom shader float uniform.
---@param name string
---@param val number
function MaterialComponent:SetShaderFloat(name, val) end
---Gets a custom shader float uniform.
---@param name string
---@return number
function MaterialComponent:GetShaderFloat(name) end
---Sets a custom shader integer uniform.
---@param name string
---@param val integer
function MaterialComponent:SetShaderInt(name, val) end
---Gets a custom shader integer uniform.
---@param name string
---@return integer
function MaterialComponent:GetShaderInt(name) end
---Sets a custom shader boolean uniform.
---@param name string
---@param val boolean
function MaterialComponent:SetShaderBool(name, val) end
---Gets a custom shader boolean uniform.
---@param name string
---@return boolean
function MaterialComponent:GetShaderBool(name) end
---Sets a custom shader Vec2 uniform.
---@param name string
---@param val Vec2
function MaterialComponent:SetShaderVec2(name, val) end
---Gets a custom shader Vec2 uniform.
---@param name string
---@return Vec2
function MaterialComponent:GetShaderVec2(name) end
---Sets a custom shader Vec3 uniform.
---@param name string
---@param val Vec3
function MaterialComponent:SetShaderVec3(name, val) end
---Gets a custom shader Vec3 uniform.
---@param name string
---@return Vec3
function MaterialComponent:GetShaderVec3(name) end
---Sets a custom shader Vec4 uniform.
---@param name string
---@param val Vec4
function MaterialComponent:SetShaderVec4(name, val) end
---Gets a custom shader Vec4 uniform.
---@param name string
---@return Vec4
function MaterialComponent:GetShaderVec4(name) end
---Sets a custom shader color uniform.
---@param name string
---@param val Vec4
function MaterialComponent:SetShaderColor(name, val) end
---Sets any custom shader parameter (float, int, bool, Vec2, Vec3, Vec4).
---@param name string
---@param val number|boolean|Vec2|Vec3|Vec4
function MaterialComponent:SetShaderParameter(name, val) end

---@class RigidbodyComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field motionType MotionType Static, Kinematic, or Dynamic
---@field mass number Body mass in kg
---@field velocity Vec3 Linear velocity vector
---@field maxVelocity number Max linear velocity cap
---@field angularVelocity Vec3 Angular velocity vector
---@field maxAngularVelocity number Max angular velocity cap
---@field friction number Friction coefficient
---@field gravityFactor number Gravity multiplier
---@field restitution number Bounciness [0..1]
---@field isSensor boolean Whether this body acts as a trigger/sensor
---@field collisionLayer integer 32-bit collision layer mask
---@field collisionMask integer 32-bit collision mask
---@field centerOfMass Vec3 Center of mass position (read-only)
---@field position Vec3 Position
---@field rotation Quat Rotation quaternion
---@field eulerRotation Vec3 Local Euler angles in degrees
local RigidbodyComponent = {}
---Moves kinematic body towards position and rotation over delta time.
---@param pos Vec3
---@param rot Quat
---@param dt number
function RigidbodyComponent:MoveKinematic(pos, rot, dt) end
---Applies a continuous force to the center of mass.
---@param force Vec3
function RigidbodyComponent:AddForce(force) end
---Applies an instant impulse to the body.
---@param impulse Vec3
function RigidbodyComponent:AddImpulse(impulse) end
---Applies continuous torque (rotational force).
---@param torque Vec3
function RigidbodyComponent:AddTorque(torque) end
---Applies instant angular impulse.
---@param impulse Vec3
function RigidbodyComponent:AddAngularImpulse(impulse) end
---Adds linear velocity directly.
---@param velocity Vec3
function RigidbodyComponent:AddLinearVelocity(velocity) end

---@class CharacterBodyComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field position Vec3 Character position
---@field rotation Quat Character rotation
---@field velocity Vec3 Linear velocity
---@field up Vec3 Up direction
---@field maxSlopeAngle number Maximum walkable slope in degrees
---@field collisionLayer integer 32-bit collision layer mask
---@field collisionMask integer 32-bit collision mask
---@field isGrounded boolean Whether character is standing on ground
---@field isOnSteepGround boolean Whether character is on too steep ground
---@field isInAir boolean Whether character is airborne
---@field isNotSupported boolean Whether ground cannot support character
---@field centerOfMass Vec3 Center of mass (read-only)
---@field groundNormal Vec3 Normal vector of surface under character (read-only)
---@field groundVelocity Vec3 Velocity of platform under character (read-only)
---@field groundPosition Vec3 Position of ground contact (read-only)

---@class CapsuleColliderComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field radius number Capsule radius
---@field halfHeight number Capsule half height
---@field offset Vec3 Local offset

---@class BoxColliderComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field size Vec3 Box size
---@field offset Vec3 Local offset

---@class SphereColliderComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field radius number Sphere radius
---@field offset Vec3 Local offset

---@class PhysicsConstraintComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field type ConstraintType Constraint type (Fixed, Point, Distance, Hinge, Slider, Cone)
---@field space ConstraintSpace WorldSpace or LocalSpace
---@field enabled boolean Whether constraint is currently active
---@field autoDetectPoints boolean Whether fixed/slider auto-calculates relative attachment
---@field anchorA Vec3 Pivot / anchor point on this entity body
---@field anchorB Vec3 Pivot / anchor point on connected entity body
---@field axisA Vec3 Joint axis on this entity body
---@field axisB Vec3 Joint axis on connected entity body
---@field minLimit number Minimum distance, angle (rad), or translation limit
---@field maxLimit number Maximum distance, angle (rad), or translation limit
---@field springFrequency number Spring oscillation frequency in Hz (0 = rigid)
---@field springDamping number Spring damping ratio (0 = no damping, 1 = critical)
---@field maxFriction number Friction resistance for hinge or slider
---@field motorEnabled boolean Whether hinge or slider motor is enabled
---@field motorTargetVelocity number Target motor velocity (rad/s for hinge, m/s for slider)
---@field motorMaxForce number Maximum force / torque motor can exert
local PhysicsConstraintComponent = {}
---Sets connected entity. Pass nil to connect to world (static anchor).
---@param entity? Entity
function PhysicsConstraintComponent:SetConnectedEntity(entity) end
---Gets connected entity or nil if connected to world.
---@return Entity?
function PhysicsConstraintComponent:GetConnectedEntity() end
---Gets current angle in radians if this is a Hinge constraint.
---@return number
function PhysicsConstraintComponent:GetHingeAngle() end
---Gets current position offset if this is a Slider constraint.
---@return number
function PhysicsConstraintComponent:GetSliderPosition() end

---@class AudioEmitterComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field volume number Playback volume [0..1]
---@field pitch number Playback pitch multiplier
---@field loop boolean Whether sound loops
---@field spatial boolean 3D spatialized audio
---@field attenuationModel AttenuationModel Falloff curve
---@field minDistance number Minimum distance before attenuation begins
---@field maxDistance number Maximum audible distance
---@field rolloff number Distance attenuation rate
---@field dopplerFactor number Doppler effect multiplier
---@field busID integer Audio bus ID
---@field playOnCreate boolean Play automatically on start
local AudioEmitterComponent = {}
function AudioEmitterComponent:Play() end
function AudioEmitterComponent:Stop() end
function AudioEmitterComponent:Pause() end
function AudioEmitterComponent:Resume() end
---@return boolean
function AudioEmitterComponent:IsPlaying() end
---@return boolean
function AudioEmitterComponent:IsPaused() end
---@param seconds number
function AudioEmitterComponent:Seek(seconds) end
---@return number
function AudioEmitterComponent:GetPlaybackPosition() end
---@param handle AssetHandle
function AudioEmitterComponent:SetClip(handle) end
---Adds an effect to this emitter and returns it.
---@param type AudioEffectType
---@return AudioEffect?
function AudioEmitterComponent:AddEffect(type) end
---Gets an effect by 0-based index.
---@param index integer
---@return AudioEffect?
function AudioEmitterComponent:GetEffect(index) end
---Gets the first effect matching the specified type.
---@param type AudioEffectType
---@return AudioEffect?
function AudioEmitterComponent:GetEffectByType(type) end
---Gets the filter effect on this emitter if present.
---@return AudioFilterEffect?
function AudioEmitterComponent:GetFilterEffect() end
---Gets the number of effects on this emitter.
---@return integer
function AudioEmitterComponent:GetEffectCount() end
---Gets all effects on this emitter as a 1-indexed table.
---@return AudioEffect[]
function AudioEmitterComponent:GetEffects() end
---Removes an effect by 0-based index.
---@param index integer
function AudioEmitterComponent:RemoveEffect(index) end
---Removes all effects from this emitter.
function AudioEmitterComponent:ClearEffects() end

---@class AnimatorComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field isPlaying boolean Whether animation is playing
---@field currentTime number Current time in clip in seconds
---@field speed number Playback speed multiplier
---@field currentClipName string Active clip name
---@field duration number Clip duration in seconds (read-only)
---@field loopMode LoopMode Loop mode (read-only)
local AnimatorComponent = {}
---Plays an animation clip.
---@overload fun(self: AnimatorComponent)
---@overload fun(self: AnimatorComponent, clipName: string)
---@overload fun(self: AnimatorComponent, clipName: string, blendTime: number)
---@param clipName? string
---@param blendTime? number Crossfade blend duration in seconds
function AnimatorComponent:Play(clipName, blendTime) end
function AnimatorComponent:Pause() end
function AnimatorComponent:Stop() end
---@param clipName string
function AnimatorComponent:SetClip(clipName) end
---@param clipName string
---@return boolean
function AnimatorComponent:hasClip(clipName) end

---@class ParticleEmitterComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field emitting boolean
---@field amount integer
---@field lifetime number
---@field oneShot boolean
---@field speedScale number
---@field explosiveness number
---@field randomness number
---@field lifetimeRandomness number
---@field localCoords boolean
---@field emitterShape ParticleEmitterShape
---@field shapeDimensions Vec3
---@field direction Vec3
---@field spread number
---@field gravity Vec3
---@field linearVelocityMin number
---@field linearVelocityMax number
---@field angularVelocityMin number
---@field angularVelocityMax number
---@field rotationMin number
---@field rotationMax number
---@field linearAccelMin number
---@field linearAccelMax number
---@field dampingMin number
---@field dampingMax number
---@field scaleMin number
---@field scaleMax number
---@field scaleEnd number
---@field startColor Vec4
---@field endColor Vec4

---@enum TextAlignment
TextAlignment = {
    Left = 0,
    Center = 1,
    Right = 2,
}
_G.TextAlignment = TextAlignment

---@enum TextVerticalAlignment
TextVerticalAlignment = {
    Top = 0,
    Middle = 1,
    Bottom = 2,
}
_G.TextVerticalAlignment = TextVerticalAlignment

---@enum UILayoutType
UILayoutType = {
    Vertical = 0,
    Horizontal = 1,
}
_G.UILayoutType = UILayoutType

---@enum UIChildAlignment
UIChildAlignment = {
    Start = 0,
    Center = 1,
    End = 2,
}
_G.UIChildAlignment = UIChildAlignment

---@enum UIProgressBarDirection
UIProgressBarDirection = {
    LeftToRight = 0,
    RightToLeft = 1,
    BottomToTop = 2,
    TopToBottom = 3,
}
_G.UIProgressBarDirection = UIProgressBarDirection

---@class RectTransformComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field position Vec2 Anchor-relative position
---@field size Vec2 Dimensions in pixels
---@field anchorMin Vec2 Normalized anchor min [0..1]
---@field anchorMax Vec2 Normalized anchor max [0..1]
---@field pivot Vec2 Normalized pivot [0..1]
---@field rotation number Rotation in degrees
---@field scale Vec2 Scale factor
---@field raycastTarget boolean Whether clickable by mouse

---@class UICanvasComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field sortOrder integer Rendering depth order
---@field billboardMode integer Billboard mode (0=Disabled, 1=Spherical, 2=Cylindrical)
---@field isBillboard boolean Whether canvas faces camera
---@field constantScreenSize boolean Fix pixel size regardless of distance
---@field constantScaleFactor number Scale multiplier for constant screen size

---@class UIImageComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field color Vec4 Tint color (RGBA)
---@field textureUUID AssetHandle Texture asset UUID handle
local UIImageComponent = {}
---Sets the image texture by asset handle or UUID string.
---@param texture AssetHandle|string
function UIImageComponent:SetTexture(texture) end
---Clears the image texture.
function UIImageComponent:ClearTexture() end

---@class UITextComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field text string Label text
---@field color Vec4 Text color (RGBA)
---@field fontSize number Font size in points
---@field alignment TextAlignment|integer Horizontal alignment (0=Left, 1=Center, 2=Right)
---@field verticalAlignment TextVerticalAlignment|integer Vertical alignment (0=Top, 1=Middle, 2=Bottom)
---@field isBold boolean
---@field isOutline boolean
---@field outlineSize number
---@field outlineColor Vec4
---@field wordWrap boolean
---@field lineSpacing number
---@field characterSpacing number

---@class UIButtonComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field interactable boolean Whether button accepts clicks
---@field text string Button label
---@field textColor Vec4 Text color (RGBA)
---@field fontSize number Font size in points
---@field isBold boolean
---@field normalColor Vec4 Normal background tint
---@field hoverColor Vec4 Hover background tint
---@field pressedColor Vec4 Pressed background tint
---@field disabledColor Vec4 Disabled background tint
---@field normalTextureUUID AssetHandle Default state background texture
---@field hoverTextureUUID AssetHandle Hover state background texture
---@field pressedTextureUUID AssetHandle Pressed state background texture
---@field disabledTextureUUID AssetHandle Disabled state background texture
---@field cornerRadius number Rounded corner radius
---@field luaCallback string Name of callback method on script instance
local UIButtonComponent = {}
---Registers a click listener callback function.
---@param callback fun()
function UIButtonComponent:OnClick(callback) end

---@class UISliderComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field value number Current slider value
---@field minValue number Minimum value
---@field maxValue number Maximum value
---@field luaCallback string
local UISliderComponent = {}
---Registers a value changed callback.
---@param callback fun(val: number)
function UISliderComponent:OnValueChanged(callback) end

---@class UIProgressBarComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field value number Progress percentage [0..1]
---@field backgroundColor Vec4 Background bar color (RGBA)
---@field fillColor Vec4 Fill bar color (RGBA)
---@field backgroundTextureUUID AssetHandle Background texture UUID handle
---@field fillTextureUUID AssetHandle Fill texture UUID handle
---@field showPercentageText boolean Whether percentage text is shown
---@field direction UIProgressBarDirection|integer Fill progress direction

---@class UICheckboxComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field isChecked boolean
---@field interactable boolean
---@field label string
---@field fontSize number
---@field luaCallback string
local UICheckboxComponent = {}
---Registers a toggle change callback.
---@param callback fun(checked: boolean)
function UICheckboxComponent:OnValueChanged(callback) end

---@class UIPanelComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field backgroundColor Vec4 Background fill color
---@field borderColor Vec4 Outline border color
---@field borderThickness number Border thickness in pixels
---@field cornerRadius number Rounded corner radius
---@field title string Optional panel header title
---@field isDraggable boolean Whether panel can be dragged with mouse
---@field clipChildren boolean Whether child elements are clipped to panel bounds

---@class UILayoutGroupComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field type UILayoutType|integer Layout type (0=Vertical, 1=Horizontal)
---@field spacing number Spacing in pixels between children
---@field fitChildren boolean Auto-size this container to fit all children
---@field controlChildWidth boolean Automatically resize children's width
---@field controlChildHeight boolean Automatically resize children's height

---@class UITextInputComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field text string Current input text
---@field placeholder string Placeholder text shown when empty
---@field isPassword boolean Mask characters with bullet points
---@field interactable boolean Whether input field accepts focus and typing
---@field isFocused boolean Whether input field currently has keyboard focus
---@field luaCallback string Name of callback method on script instance
---@field luaSubmitCallback string Name of enter/submit callback method on script instance
local UITextInputComponent = {}
---Registers a text change callback function.
---@param callback fun(text: string)
function UITextInputComponent:OnValueChanged(callback) end
---Registers an enter/submit key callback function.
---@param callback fun(text: string)
function UITextInputComponent:OnSubmit(callback) end

---@class UIScrollRectComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field horizontal boolean Allow horizontal scrolling
---@field vertical boolean Allow vertical scrolling
---@field scrollPosition Vec2 Current scroll position offset
---@field contentSize Vec2 Total virtual content bounds size
---@field scrollSpeed number Scroll wheel sensitivity / speed
---@field showScrollbar boolean Whether scrollbars are rendered
local UIScrollRectComponent = {}
---Registers a scroll change callback function.
---@param callback fun(pos: Vec2)
function UIScrollRectComponent:OnScroll(callback) end

---@class UITabContainerComponent : ComponentHandle
---@field IsValid fun(self: ComponentHandle): boolean
---@field activeTabIndex integer Index of currently active tab (0-based)
---@field tabHeight number Height in pixels of tab bar buttons
local UITabContainerComponent = {}
---Adds a new tab header with title.
---@param title string Tab header title text
function UITabContainerComponent:AddTab(title) end
---Returns total number of tabs.
---@return integer
function UITabContainerComponent:GetTabCount() end
---Registers a tab change callback function.
---@param callback fun(activeTabIndex: integer)
function UITabContainerComponent:OnTabChanged(callback) end


-------------------------------------------------------------------------------
-- ENTITY & SCENE
-------------------------------------------------------------------------------

---@alias ComponentTypeName
---| '"Transform"'
---| '"Camera"'
---| '"DirectionalLight"'
---| '"PointLight"'
---| '"SpotLight"'
---| '"MeshRenderer"'
---| '"Material"'
---| '"Rigidbody"'
---| '"CharacterBody"'
---| '"CapsuleCollider"'
---| '"BoxCollider"'
---| '"SphereCollider"'
---| '"PhysicsConstraint"'
---| '"AudioEmitter"'
---| '"Animator"'
---| '"ParticleEmitter"'
---| '"RectTransform"'
---| '"UICanvas"'
---| '"UIImage"'
---| '"UIText"'
---| '"UIButton"'
---| '"UISlider"'
---| '"UIProgressBar"'
---| '"UICheckbox"'
---| '"UIPanel"'
---| '"UILayoutGroup"'
---| '"UITextInput"'
---| '"UIScrollRect"'
---| '"UITabContainer"'

---@class Entity
---@field name string Entity tag name
---@field active boolean Active status in hierarchy
local Entity = {}

---Checks if entity handle is valid and exists in scene.
---@return boolean
function Entity:IsValid() end

---Gets the entity's tag name.
---@return string
function Entity:GetName() end

---Queues this entity for destruction at end of frame.
function Entity:Destroy() end

---Sets entity active status.
---@param active boolean
function Entity:SetActive(active) end

---Checks if entity is active in hierarchy.
---@return boolean
function Entity:IsActive() end

---Checks if entity itself is active (ignoring parent chain).
---@return boolean
function Entity:IsSelfActive() end

---Gets unique entity UUID.
---@return AssetHandle
function Entity:GetUUID() end

---Sets parent entity. Pass nil to unparent.
---@param parent? Entity
function Entity:SetParent(parent) end

---Gets parent entity or nil if root.
---@return Entity?
function Entity:GetParent() end

---Finds direct or indirect child by tag name.
---@param childName string
---@return Entity?
function Entity:FindChild(childName) end

---Gets attached script class name.
---@return string
function Entity:GetScriptType() end

---Checks if attached script has a method.
---@param methodName string
---@return boolean
function Entity:HasMethod(methodName) end

---Calls a method on the entity's attached Lua script instance.
---@param methodName string
---@param ... any
---@return any
function Entity:CallMethod(methodName, ...) end

---Connects one of this entity's script signals to a method on another entity.
---@param signalName string
---@param target Entity Entity whose script receives the signal
---@param methodName string
---@return integer connectionId Use with DisconnectSignal; 0 means failure
function Entity:ConnectSignal(signalName, target, methodName) end

---Disconnects a signal connection created by this entity.
---@param connectionId integer
---@return boolean disconnected
function Entity:DisconnectSignal(connectionId) end

---Checks if entity has a specific component.
---@param typeName ComponentTypeName|string
---@return boolean
function Entity:HasComponent(typeName) end

---Gets a component attached to this entity.
---@generic T
---@param typeName `T`
---@return T
---@overload fun(self: Entity, typeName: '"Transform"'): TransformComponent
---@overload fun(self: Entity, typeName: '"Camera"'): CameraComponent
---@overload fun(self: Entity, typeName: '"DirectionalLight"'): DirectionalLightComponent
---@overload fun(self: Entity, typeName: '"PointLight"'): PointLightComponent
---@overload fun(self: Entity, typeName: '"SpotLight"'): SpotLightComponent
---@overload fun(self: Entity, typeName: '"MeshRenderer"'): MeshRendererComponent
---@overload fun(self: Entity, typeName: '"Material"'): MaterialComponent
---@overload fun(self: Entity, typeName: '"Rigidbody"'): RigidbodyComponent
---@overload fun(self: Entity, typeName: '"CharacterBody"'): CharacterBodyComponent
---@overload fun(self: Entity, typeName: '"CapsuleCollider"'): CapsuleColliderComponent
---@overload fun(self: Entity, typeName: '"BoxCollider"'): BoxColliderComponent
---@overload fun(self: Entity, typeName: '"SphereCollider"'): SphereColliderComponent
---@overload fun(self: Entity, typeName: '"PhysicsConstraint"'): PhysicsConstraintComponent
---@overload fun(self: Entity, typeName: '"AudioEmitter"'): AudioEmitterComponent
---@overload fun(self: Entity, typeName: '"Animator"'): AnimatorComponent
---@overload fun(self: Entity, typeName: '"ParticleEmitter"'): ParticleEmitterComponent
---@overload fun(self: Entity, typeName: '"RectTransform"'): RectTransformComponent
---@overload fun(self: Entity, typeName: '"UICanvas"'): UICanvasComponent
---@overload fun(self: Entity, typeName: '"UIImage"'): UIImageComponent
---@overload fun(self: Entity, typeName: '"UIText"'): UITextComponent
---@overload fun(self: Entity, typeName: '"UIButton"'): UIButtonComponent
---@overload fun(self: Entity, typeName: '"UISlider"'): UISliderComponent
---@overload fun(self: Entity, typeName: '"UIProgressBar"'): UIProgressBarComponent
---@overload fun(self: Entity, typeName: '"UICheckbox"'): UICheckboxComponent
---@overload fun(self: Entity, typeName: '"UIPanel"'): UIPanelComponent
---@overload fun(self: Entity, typeName: '"UILayoutGroup"'): UILayoutGroupComponent
---@overload fun(self: Entity, typeName: '"UITextInput"'): UITextInputComponent
---@overload fun(self: Entity, typeName: '"UIScrollRect"'): UIScrollRectComponent
---@overload fun(self: Entity, typeName: '"UITabContainer"'): UITabContainerComponent
---@overload fun(self: Entity, typeName: string): any
function Entity:GetComponent(typeName) end

---Adds a component to this entity.
---@generic T
---@param typeName `T`
---@return T
---@overload fun(self: Entity, typeName: '"PointLight"'): PointLightComponent
---@overload fun(self: Entity, typeName: '"SpotLight"'): SpotLightComponent
---@overload fun(self: Entity, typeName: '"DirectionalLight"'): DirectionalLightComponent
---@overload fun(self: Entity, typeName: '"Camera"'): CameraComponent
---@overload fun(self: Entity, typeName: '"Rigidbody"'): RigidbodyComponent
---@overload fun(self: Entity, typeName: '"PhysicsConstraint"'): PhysicsConstraintComponent
---@overload fun(self: Entity, typeName: '"AudioEmitter"'): AudioEmitterComponent
---@overload fun(self: Entity, typeName: '"Animator"'): AnimatorComponent
---@overload fun(self: Entity, typeName: '"RectTransform"'): RectTransformComponent
---@overload fun(self: Entity, typeName: '"UICanvas"'): UICanvasComponent
---@overload fun(self: Entity, typeName: '"UIImage"'): UIImageComponent
---@overload fun(self: Entity, typeName: '"UIText"'): UITextComponent
---@overload fun(self: Entity, typeName: '"UIButton"'): UIButtonComponent
---@overload fun(self: Entity, typeName: '"UISlider"'): UISliderComponent
---@overload fun(self: Entity, typeName: '"UIProgressBar"'): UIProgressBarComponent
---@overload fun(self: Entity, typeName: '"UICheckbox"'): UICheckboxComponent
---@overload fun(self: Entity, typeName: '"UIPanel"'): UIPanelComponent
---@overload fun(self: Entity, typeName: '"UILayoutGroup"'): UILayoutGroupComponent
---@overload fun(self: Entity, typeName: '"UITextInput"'): UITextInputComponent
---@overload fun(self: Entity, typeName: '"UIScrollRect"'): UIScrollRectComponent
---@overload fun(self: Entity, typeName: '"UITabContainer"'): UITabContainerComponent
---@overload fun(self: Entity, typeName: string): any
function Entity:AddComponent(typeName) end

_G.Entity = Entity


---@class Scene
local Scene = {}

---Creates a new empty entity in the active scene.
---@param name string
---@return Entity
function Scene:CreateEntity(name) end

---Destroys an entity.
---@param entity Entity
function Scene:DestroyEntity(entity) end

---Finds the first entity with the given name in the scene.
---@param name string
---@return Entity?
function Scene:FindEntityByName(name) end

---Instantiates a prefab asset into the scene.
---@param prefab AssetHandle|string AssetHandle or UUID string
---@param position? Vec3 Spawn position
---@param rotation? Quat|Vec3 Spawn rotation
---@param parent? Entity Optional parent entity
---@return Entity
function Scene:Instantiate(prefab, position, rotation, parent) end

---Gets an autoload singleton entity or script instance by registered name.
---@param name string
---@return ScriptInstance|Entity?
function Scene:GetAutoload(name) end

_G.Scene = Scene

---@enum AsyncLoadStatus
AsyncLoadStatus = {
    None = 0,
    Loading = 1,
    Loaded = 2,
    Failed = 3,
    Cancelled = 4,
}
_G.AsyncLoadStatus = AsyncLoadStatus

---@class SceneManager
local SceneManager = {}

---Queues a scene change by .rscene path, scene AssetHandle, or taskId.
---@param target string|AssetHandle|integer
---@return boolean accepted
function SceneManager.ChangeScene(target) end

---Starts loading a scene asynchronously in the background. Returns a task ID.
---@param target string|AssetHandle
---@param autoActivate? boolean If true, activates the scene once loading completes (default false)
---@return integer taskId Task ID used with IsSceneLoaded, GetLoadProgress, etc.
function SceneManager.LoadSceneAsync(target, autoActivate) end

---Starts asynchronous scene load and automatically activates it upon completion.
---@param target string|AssetHandle
---@return integer taskId Task ID
function SceneManager.ChangeSceneAsync(target) end

---Checks if a scene is finished loading.
---@param target string|AssetHandle|integer Scene path, AssetHandle, or async taskId
---@return boolean isLoaded
function SceneManager.IsSceneLoaded(target) end

---Gets the asynchronous loading progress fraction [0.0..1.0].
---@param target string|AssetHandle|integer Scene path, AssetHandle, or async taskId
---@return number progress [0..1]
function SceneManager.GetLoadProgress(target) end

---Gets the current asynchronous load status ("None", "Loading", "Loaded", "Failed", "Cancelled").
---@param target string|AssetHandle|integer Scene path, AssetHandle, or async taskId
---@return string status
function SceneManager.GetLoadStatus(target) end

---Switches to an already loaded scene.
---@param target string|AssetHandle|integer Scene path, AssetHandle, or async taskId
---@return boolean success
function SceneManager.ChangeToLoadedScene(target) end

---Unloads a previously preloaded scene from memory.
---@param target string|AssetHandle|integer Scene path, AssetHandle, or async taskId
---@return boolean success
function SceneManager.UnloadLoadedScene(target) end

---Cancels an in-progress asynchronous scene loading task.
---@param target string|AssetHandle|integer Scene path, AssetHandle, or async taskId
---@return boolean success
function SceneManager.CancelAsyncLoad(target) end

---Returns a list of all currently loaded scene paths.
---@return string[]
function SceneManager.GetLoadedScenes() end

---Gets an autoload singleton entity or script instance by registered name.
---@param name string
---@return ScriptInstance|Entity?
function SceneManager.GetAutoload(name) end

_G.SceneManager = SceneManager


-------------------------------------------------------------------------------
-- SCRIPT BASE / LIFECYCLE
-------------------------------------------------------------------------------

---@class ScriptInstance
---@field entity Entity The entity owning this script instance
---@field scene Scene The active scene
---@field physics any The physics world
---@field properties table<string, any> Exported properties inspected in editor; use { type = "Entity" } for an entity reference
---@field signals string[] Names of signals declared by this script, e.g. { "Opened" }
---@field [string] any Script-specific fields added by each Lua script
local ScriptInstance = {}

---Waits for a number of seconds. Only use inside a coroutine started with StartCoroutine.
---@param seconds number
function await(seconds) end
_G.await = await

---Starts a coroutine. The callback receives this script instance as its argument.
---@param callback fun(self: ScriptInstance)
---@return integer coroutineId
function ScriptInstance:StartCoroutine(callback) end

---Stops a coroutine started by this script.
---@param coroutineId integer
---@return boolean stopped
function ScriptInstance:StopCoroutine(coroutineId) end

---Runs a callback once after the given number of seconds. The callback receives this script instance.
---@param seconds number
---@param callback fun(self: ScriptInstance)
---@return integer timerId
function ScriptInstance:StartTimer(seconds, callback) end

---Runs a callback repeatedly. The callback receives this script instance.
---@param interval number
---@param callback fun(self: ScriptInstance)
---@return integer timerId
function ScriptInstance:StartRepeatingTimer(interval, callback) end

---Cancels a timer started by this script.
---@param timerId integer
---@return boolean cancelled
function ScriptInstance:CancelTimer(timerId) end

---Emits one of the signals declared in the script's `signals` list.
---@param signalName string
---@param ... any
---@return boolean success
function ScriptInstance:EmitSignal(signalName, ...) end

---Called once when the script is initialized or game starts.
function ScriptInstance:OnCreate() end

---Called after startup scripts have run OnCreate and OnEnabled.
function ScriptInstance:OnReady() end

---Called when the running scene enters the paused state.
function ScriptInstance:OnScenePaused() end

---Called when the running scene resumes from the paused state.
function ScriptInstance:OnSceneResumed() end

---Called every frame.
---@param dt number Delta time in seconds
function ScriptInstance:OnUpdate(dt) end

---Called on every fixed physics step.
---@param fixedDt number Fixed physics step delta time in seconds
function ScriptInstance:OnFixedUpdate(fixedDt) end

---Called after all update passes each frame.
---@param dt number Delta time in seconds
function ScriptInstance:OnLateUpdate(dt) end

---Called when the entity is destroyed or scene stops.
function ScriptInstance:OnDestroy() end

---Called when the script's entity becomes active in the hierarchy.
function ScriptInstance:OnEnabled() end

---Called when the script's entity becomes inactive in the hierarchy.
function ScriptInstance:OnDisabled() end

---Called when physics collision starts.
---@param collision CollisionInfo
function ScriptInstance:OnCollisionEnter(collision) end

---Called while physics collision persists.
---@param collision CollisionInfo
function ScriptInstance:OnCollisionStay(collision) end

---Called when physics collision ends.
---@param collision CollisionInfo
function ScriptInstance:OnCollisionExit(collision) end

---Called when a physics body enters a trigger volume.
---@param other CollisionInfo
function ScriptInstance:OnTriggerEnter(other) end

---Called while the script's entity remains inside a trigger volume.
---@param other CollisionInfo
function ScriptInstance:OnTriggerStay(other) end

---Called when a physics body exits a trigger volume.
---@param other CollisionInfo
function ScriptInstance:OnTriggerExit(other) end

---Called when an animation event marker is triggered.
---@param source Entity
---@param eventName string
---@param parameter string
function ScriptInstance:OnAnimationEvent(source, eventName, parameter) end

---Called when an animation clip starts playing.
---@param clipName string
function ScriptInstance:OnAnimationStarted(clipName) end

---Called when an animation clip finishes playback.
---@param clipName string
function ScriptInstance:OnAnimationFinished(clipName) end

---Called when a looped animation finishes an iteration and restarts.
---@param clipName string
function ScriptInstance:OnAnimationLooped(clipName) end

---Called when audio playback completes on this entity's AudioEmitterComponent.
function ScriptInstance:OnAudioFinished() end


-------------------------------------------------------------------------------
-- TWEEN & EASING
-------------------------------------------------------------------------------

---@enum EaseType
local Ease = {
    Linear = 0,
    InQuad = 1,
    OutQuad = 2,
    InOutQuad = 3,
    InCubic = 4,
    OutCubic = 5,
    InOutCubic = 6,
    InQuart = 7,
    OutQuart = 8,
    InOutQuart = 9,
    InQuint = 10,
    OutQuint = 11,
    InOutQuint = 12,
    InSine = 13,
    OutSine = 14,
    InOutSine = 15,
    InExpo = 16,
    OutExpo = 17,
    InOutExpo = 18,
    InCirc = 19,
    OutCirc = 20,
    InOutCirc = 21,
    InElastic = 22,
    OutElastic = 23,
    InOutElastic = 24,
    InBack = 25,
    OutBack = 26,
    InOutBack = 27,
    InBounce = 28,
    OutBounce = 29,
    InOutBounce = 30,
}

_G.Ease = Ease

---@class TweenInstance
local TweenInstance = {}

---Sets the easing curve for this tween.
---@param ease EaseType|string Can be Ease.OutQuad or string like "OutQuad", "out_bounce", "InOutCubic"
---@return TweenInstance self
function TweenInstance:SetEase(ease) end

---Sets an initial delay in seconds before the tween starts.
---@param delay number Seconds to delay
---@return TweenInstance self
function TweenInstance:SetDelay(delay) end

---Sets loop count and optional yoyo (ping-pong) mode.
---@param loops integer Number of iterations (-1 for infinite)
---@param yoyo? boolean If true, reverses direction on each iteration
---@return TweenInstance self
function TweenInstance:SetLoops(loops, yoyo) end

---Sets playback speed multiplier.
---@param speed number Multiplier (default 1.0)
---@return TweenInstance self
function TweenInstance:SetSpeed(speed) end

---Registers a callback invoked every frame the tween updates.
---@param callback fun(currentValue: any)
---@return TweenInstance self
function TweenInstance:OnUpdate(callback) end

---Registers a callback invoked when the tween completes all loops.
---@param callback fun()
---@return TweenInstance self
function TweenInstance:OnComplete(callback) end

---Registers a callback invoked when a loop iteration finishes.
---@param callback fun(loopIndex: integer)
---@return TweenInstance self
function TweenInstance:OnLoop(callback) end

---Pauses this tween.
function TweenInstance:Pause() end

---Resumes this tween.
function TweenInstance:Resume() end

---Cancels and destroys this tween immediately.
function TweenInstance:Cancel() end

---Alias for Cancel.
function TweenInstance:Kill() end

---Instantly completes the tween, applying the final value and triggering OnComplete.
function TweenInstance:Complete() end

---Returns true if the tween is actively playing.
---@return boolean
function TweenInstance:IsPlaying() end

---Returns true if the tween is paused.
---@return boolean
function TweenInstance:IsPaused() end

---Returns normalized progress between 0.0 and 1.0.
---@return number
function TweenInstance:GetProgress() end

---Returns the unique ID of this tween.
---@return integer
function TweenInstance:GetId() end

_G.TweenInstance = TweenInstance

---@class Tween
local Tween = {}

---Interpolates a value (number, Vec2, Vec3, Vec4, Quat) over duration.
---@param from number|Vec2|Vec3|Vec4|Quat
---@param to number|Vec2|Vec3|Vec4|Quat
---@param duration number Duration in seconds
---@param onUpdate? fun(currentVal: any)
---@return TweenInstance
function Tween.Value(from, to, duration, onUpdate) end

---Tweens an entity's transform position to target.
---@param entity Entity|table|TransformComponent Entity or ScriptInstance self
---@param target Vec3 Target world/local position
---@param duration number Duration in seconds
---@return TweenInstance
function Tween.Position(entity, target, duration) end

---Tweens an entity's transform rotation to target euler or quaternion.
---@param entity Entity|table|TransformComponent Entity or ScriptInstance self
---@param target Vec3|Quat Target euler angles or quaternion
---@param duration number Duration in seconds
---@return TweenInstance
function Tween.Rotation(entity, target, duration) end

---Tweens an entity's transform scale to target.
---@param entity Entity|table|TransformComponent Entity or ScriptInstance self
---@param target Vec3 Target scale
---@param duration number Duration in seconds
---@return TweenInstance
function Tween.Scale(entity, target, duration) end

---Tweens fields of a target table or object towards target values.
---@param target table Target table to animate
---@param properties table Table of destination property values
---@param duration number Duration in seconds
---@return TweenInstance
function Tween.To(target, properties, duration) end

---Cancels a tween by instance or ID.
---@param tweenOrId TweenInstance|integer
function Tween.Cancel(tweenOrId) end

---Alias for Cancel.
---@param tweenOrId TweenInstance|integer
function Tween.Kill(tweenOrId) end

---Cancels all active tweens across the scene.
function Tween.CancelAll() end

---Alias for CancelAll.
function Tween.KillAll() end

---Pauses all active tweens.
function Tween.PauseAll() end

---Resumes all paused tweens.
function Tween.ResumeAll() end

---Returns whether the given tween or ID is actively playing.
---@param tweenOrId TweenInstance|integer
---@return boolean
function Tween.IsPlaying(tweenOrId) end

_G.Tween = Tween

---Tweens this entity's transform position.
---@param target Vec3 Target position
---@param duration number Duration in seconds
---@return TweenInstance
function ScriptInstance:TweenPosition(target, duration) end

---Tweens this entity's transform rotation.
---@param target Vec3|Quat Target euler angles or quaternion
---@param duration number Duration in seconds
---@return TweenInstance
function ScriptInstance:TweenRotation(target, duration) end

---Tweens this entity's transform scale.
---@param target Vec3 Target scale
---@param duration number Duration in seconds
---@return TweenInstance
function ScriptInstance:TweenScale(target, duration) end

---Interpolates a value tied to this script instance.
---@param from number|Vec2|Vec3|Vec4|Quat
---@param to number|Vec2|Vec3|Vec4|Quat
---@param duration number Duration in seconds
---@param onUpdate? fun(currentVal: any)
---@return TweenInstance
function ScriptInstance:TweenValue(from, to, duration, onUpdate) end

---Tweens fields of this script instance.
---@param properties table Target properties
---@param duration number Duration in seconds
---@return TweenInstance
function ScriptInstance:Tween(properties, duration) end

---Cancels all active tweens created for this entity.
function ScriptInstance:CancelTweens() end

_G.ScriptInstance = ScriptInstance

-------------------------------------------------------------------------------
-- TERRAIN COMPONENT
-------------------------------------------------------------------------------

---@class TerrainComponent
---@field castShadows boolean
---@field receiveShadows boolean
---@field drawGrass boolean
---@field drawTrees boolean
---@field windDirectionDeg number
---@field globalWindMultiplier number
TerrainComponent = {}

---@return boolean
function TerrainComponent:IsValid() end

---Samples the world-space terrain surface height at (worldX, worldZ).
---@param worldX number
---@param worldZ number
---@return number
function TerrainComponent:GetHeightAt(worldX, worldZ) end

---Samples the world-space terrain surface normal at (worldX, worldZ).
---@param worldX number
---@param worldZ number
---@return Vec3
function TerrainComponent:GetNormalAt(worldX, worldZ) end

---Returns the dominant splat layer index (0..7) at (worldX, worldZ).
---@param worldX number
---@param worldZ number
---@return integer
function TerrainComponent:GetDominantLayerAt(worldX, worldZ) end

---Returns the user-defined name of a terrain layer (0..7).
---@param layerIndex integer
---@return string
function TerrainComponent:GetLayerName(layerIndex) end

