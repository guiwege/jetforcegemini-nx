#pragma once

// Horizon include path for the two allowlist TUs that still write
// #include "imgui/imgui.h" (jfg_weapons.cpp, jfg_cpu_layer.cpp).
// Real Dear ImGui is lib/imgui. draw_weapons / cpu_layer_build stay
// uncalled (PC overlay denylist).

#include <imgui.h>
