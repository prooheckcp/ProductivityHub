// See imgui_qa_hooks.h. Definitions of the four functions imgui.cpp calls when
// built with IMGUI_ENABLE_TEST_ENGINE; they forward to the QA harness.
#include "imgui_qa_hooks.h"

ShibaQaImGuiHooks& shibaQaImGuiHooks() {
  static ShibaQaImGuiHooks hooks;
  return hooks;
}

void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* data) {
  if (auto fn = shibaQaImGuiHooks().itemAdd) fn(ctx, id, bb, data);
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
  if (auto fn = shibaQaImGuiHooks().itemInfo) fn(ctx, id, label, flags);
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }
