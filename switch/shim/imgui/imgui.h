#pragma once

// Horizon stub of Dear ImGui. The NRO does not ship F9/F10 debug windows
// (those TUs are denylist). Two allowlist files still include this header:
// jfg_weapons.cpp (draw_weapons) and jfg_cpu_layer.cpp (ImDrawList types).

#include <cstdint>

struct ImVec2 {
    float x = 0.0f;
    float y = 0.0f;
    constexpr ImVec2() = default;
    constexpr ImVec2(float x_, float y_) : x(x_), y(y_) {}
};

struct ImVec4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
    constexpr ImVec4() = default;
    constexpr ImVec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
};

using ImU32 = std::uint32_t;
using ImGuiSliderFlags = int;
using ImGuiInputTextFlags = int;
using ImFont = void;

enum ImGuiSliderFlags_ { ImGuiSliderFlags_None = 0, ImGuiSliderFlags_AlwaysClamp = 1 << 4 };

#define IM_COL32(R, G, B, A) \
    ((ImU32)(((ImU32)(A) << 24) | ((ImU32)(B) << 16) | ((ImU32)(G) << 8) | (ImU32)(R)))

struct ImDrawList {
    void AddRectFilled(const ImVec2&, const ImVec2&, ImU32, float = 0.0f) {}
    void AddRect(const ImVec2&, const ImVec2&, ImU32, float = 0.0f, int = 0, float = 1.0f) {}
    void AddText(ImFont*, float, const ImVec2&, ImU32, const char*, const char* = nullptr) {}
};

namespace ImGui {
inline void SetNextItemWidth(float) {}
inline ImVec2 GetContentRegionAvail() { return ImVec2(320.0f, 240.0f); }
inline float GetFontSize() { return 16.0f; }
inline bool SliderInt(const char*, int*, int, int, const char* = "%d", int = 0) { return false; }
inline bool SliderFloat(const char*, float*, float, float, const char* = "%.3f", int = 0) { return false; }
inline void TextDisabled(const char*, ...) {}
inline void TextWrapped(const char*, ...) {}
inline void Text(const char*, ...) {}
inline void PushID(int) {}
inline void PushID(const char*) {}
inline void PopID() {}
inline void Separator() {}
inline bool Checkbox(const char*, bool*) { return false; }
inline void SameLine(float = 0.0f, float = -1.0f) {}
inline bool CollapsingHeader(const char*, int = 0) { return false; }
inline void Indent(float = 0.0f) {}
inline void Unindent(float = 0.0f) {}
inline void BeginDisabled(bool = true) {}
inline void EndDisabled() {}
inline bool Button(const char*, const ImVec2& = ImVec2()) { return false; }
inline ImFont* GetFont() { return nullptr; }
inline ImDrawList* GetForegroundDrawList() {
    static ImDrawList list;
    return &list;
}
} // namespace ImGui
