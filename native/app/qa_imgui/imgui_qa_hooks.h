// QA harness (dev builds only): Dear ImGui's test-engine item hooks forwarded
// to the harness in app/src/qa/. This file and imgui_qa_hooks.cpp are compiled
// into the imgui target only when SHIBA_RELEASE_IDENTITY is OFF (see
// app/CMakeLists.txt), together with IMGUI_ENABLE_TEST_ENGINE. The hooks run
// only while ImGuiContext::TestEngineHookItems is true, which only the QA mode
// (SHIBA_QA_SCRIPT) sets; every other run pays one predictable branch per item.
#pragma once

#include <imgui.h>
#include <imgui_internal.h>

struct ShibaQaImGuiHooks {
  void (*itemAdd)(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* data) = nullptr;
  void (*itemInfo)(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) = nullptr;
};

ShibaQaImGuiHooks& shibaQaImGuiHooks();
