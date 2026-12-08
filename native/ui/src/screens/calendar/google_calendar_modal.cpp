#include "google_calendar_modal.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "calendar_format.hpp"
#include "calendar_widgets.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/button.hpp"
#include "shiba/ui/widgets/form.hpp"
#include "shiba/ui/widgets/modal.hpp"

namespace shiba::ui::calendar {
namespace {

// One link per setup step. Deep links rather than "go to the console and find
// it": every one of these pages is several clicks deep, and the API-enable page
// in particular is easy to miss entirely.
struct Step {
  std::vector<Run> text;
  const char* linkLabel;
  const char* url;
};

const std::vector<Step>& setupSteps() {
  static const std::vector<Step> steps = {
      {{{"Create a project (or pick an existing one).", 400}}, "Open console", "https://console.cloud.google.com/projectcreate"},
      {{{"Enable the ", 400}, {"Google Calendar API", 700}, {" for that project.", 400}},
       "Enable API",
       "https://console.cloud.google.com/marketplace/product/google/calendar-json.googleapis.com"},
      {{{"Create an ", 400}, {"OAuth client ID", 700}, {" of type ", 400}, {"Desktop app", 700}, {".", 400}},
       "Open credentials",
       "https://console.cloud.google.com/apis/credentials"},
      {{{"Under ", 400},
        {"Audience", 700},
        {", press ", 400},
        {"Publish app", 700},
        {". Left in Testing, Google blocks anyone who isn’t on its test-user list.", 400}},
       "Open audience",
       "https://console.cloud.google.com/auth/audience"},
      {{{"Paste the client ID and secret below.", 400}}, nullptr, nullptr},
  };
  return steps;
}

void note(const std::string& s, ImU32 color = 0) {
  text(s, TextStyle{12.0f, 400, color ? color : tokens().textTertiary, 1.5f, true});
}

std::string trim(const std::string& s) {
  const size_t b = s.find_first_not_of(" \t\n\r");
  if (b == std::string::npos) return "";
  return s.substr(b, s.find_last_not_of(" \t\n\r") - b + 1);
}

}  // namespace

void GoogleCalendarModal::open(const std::optional<GoogleCalendarState>& google) {
  open_ = true;
  // Opens expanded when there's no client to connect with, since setting one up
  // is then the only thing the user can actually do here.
  showCredentials_ = google && !google->configured;
  lastStatus_ = google ? std::optional<GoogleCalendarStatus>(google->status) : std::nullopt;
  clientId_.clear();
  clientSecret_.clear();
}

void GoogleCalendarModal::draw(const std::optional<GoogleCalendarState>& google, bool available, const Callbacks& cb) {
  const Tokens& t = tokens();
  bool openFlag = open_;
  ModalOptions mo;
  mo.width = 480.0f;
  mo.id = "calendar-google";
  if (!beginModal("Google Calendar", &openFlag, mo)) {
    open_ = openFlag;
    return;
  }
  const std::optional<GoogleCalendarStatus> status = google ? std::optional(google->status) : std::nullopt;
  if (status != lastStatus_) {
    if (status == GoogleCalendarStatus::Error) showCredentials_ = true;
    lastStatus_ = status;
  }
  const bool connected = status == GoogleCalendarStatus::Connected;
  const bool connecting = status == GoogleCalendarStatus::Connecting;
  const bool syncing = google && google->syncingSince.has_value();
  const bool configured = google && google->configured;
  ImGuiWindow* w = ImGui::GetCurrentWindow();
  ImDrawList* dl = w->DrawList;
  const float W = ImGui::GetContentRegionAvail().x;

  if (connected) {
    const ImVec2 p = w->DC.CursorPos;
    const std::string account = google->account ? *google->account : "Connected";
    const std::string sub = syncing ? "Syncing…" : formatLastSynced(google->lastSyncedAt, core::nowMs());
    const float textX = p.x + 13.0f + 9.0f + 10.0f;
    const float textW = W - (textX - p.x) - 13.0f;
    const ImVec2 accSz = textSize(account, 13.0f, 650, textW);
    const float accH = std::max(13.0f * 1.5f, std::round(accSz.y / glyphBoxHeight(13.0f, 650)) * 13.0f * 1.5f);
    const float h = 24.0f + accH + 18.0f;
    const ImRect box(p, ImVec2(p.x + W, p.y + h));
    dl->AddRectFilled(box.Min, box.Max, t.surfaceSunken, t.radiusSm);
    dl->AddRect(box.Min, box.Max, t.border, t.radiusSm, 1.0f);
    const ImVec2 dot(p.x + 13.0f + 4.5f, box.GetCenter().y);
    dl->AddCircleFilled(dot, 4.5f + 3.0f, setAlpha(t.success, 0.22f), 24);
    dl->AddCircleFilled(dot, 4.5f, t.success, 24);
    ImGui::SetCursorScreenPos(ImVec2(textX, p.y + 12.0f));
    ImGui::BeginGroup();
    text(account, TextStyle{13.0f, 650, t.textPrimary, 1.5f, true, textW});
    text(sub, TextStyle{12.0f, 400, t.textTertiary, 1.5f});
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(W, h));
    gap(12);
    note("Your Google events show on the calendar, and events you create on a Google calendar are pushed back up. "
         "Pick which of them are visible in the sidebar.");
    gap(12);
    note("Syncing also runs automatically in the background every few minutes.");
  } else {
    text("Connect an account to see your Google events here and push the ones you create back up. The calendar works "
         "fully without it — this only adds syncing.",
         TextStyle{13.0f, 400, t.textSecondary, 1.5f, true});
    gap(12);
    if (configured) {
      ButtonOptions o{ButtonVariant::Primary, IconId::Google};
      o.disabled = connecting || !available;
      if (button(connecting ? "Waiting for Google…##connect" : "Connect Google Calendar##connect", o) && cb.onConnect)
        cb.onConnect();
    } else {
      note("This build ships without a Google OAuth client, so you’ll need to add your own below. It takes a couple of "
           "minutes and stays on this machine.",
           t.textSecondary);
    }
    if (connecting) {
      gap(12);
      note("A browser window has opened. Approve access there, then come back — this updates on its own.");
    }
    if (status == GoogleCalendarStatus::Error && google->message) {
      gap(12);
      const ImVec2 p = w->DC.CursorPos;
      ImDrawListSplitter split;
      split.Split(dl, 2);
      split.SetCurrentChannel(dl, 1);
      ImGui::SetCursorScreenPos(ImVec2(p.x + 11.0f, p.y + 9.0f));
      text(*google->message, TextStyle{12.0f, 550, t.danger, 1.45f, true, W - 22.0f});
      const float bottom = ImGui::GetItemRectMax().y + 9.0f;
      split.SetCurrentChannel(dl, 0);
      dl->AddRectFilled(p, ImVec2(p.x + W, bottom), setAlpha(t.danger, 0.10f), t.radiusSm);
      dl->AddRect(p, ImVec2(p.x + W, bottom), setAlpha(t.danger, 0.40f), t.radiusSm, 1.0f);
      split.Merge(dl);
      ImGui::SetCursorScreenPos(p);
      ImGui::Dummy(ImVec2(W, bottom - p.y));
    }
  }

  // ---- Advanced: OAuth client setup ----
  gap(12);
  {
    const ImVec2 p = w->DC.CursorPos;
    dl->AddLine(ImVec2(p.x, p.y + 0.5f), ImVec2(p.x + W, p.y + 0.5f), t.border);
    gap(13);
    const char* linkLabel = showCredentials_ ? "Hide OAuth client setup"
                                             : (configured ? "Use my own OAuth client" : "Set up an OAuth client");
    const ImVec2 lp = w->DC.CursorPos;
    const float lw = textWidth(linkLabel, 12.0f, 600);
    const ImRect lr(lp, ImVec2(lp.x + lw, lp.y + 18.0f));
    ImGui::ItemSize(lr);
    const Hit lh = hitRect("##creds-link", lr);
    drawText(dl, lp, linkLabel, TextStyle{12.0f, 600, t.accent, 1.5f});
    if (lh.hovered) {
      dl->AddLine(ImVec2(lp.x, lp.y + 15.5f), ImVec2(lp.x + lw, lp.y + 15.5f), t.accent, 1.0f);
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    if (lh.pressed) showCredentials_ = !showCredentials_;

    if (showCredentials_) {
      gap(9);
      const ImVec2 bp = w->DC.CursorPos;
      ImDrawListSplitter split;
      split.Split(dl, 2);
      split.SetCurrentChannel(dl, 1);
      const float innerX = bp.x + 13.0f;
      const float innerW = W - 26.0f;
      ImGui::SetCursorScreenPos(ImVec2(innerX, bp.y + 13.0f));
      ImGui::BeginGroup();
      // Ordered steps, padding-left 18px with the numbers in the margin.
      const auto& steps = setupSteps();
      for (size_t i = 0; i < steps.size(); ++i) {
        if (i > 0) gap(7);
        const Step& step = steps[i];
        const ImVec2 sp = w->DC.CursorPos;
        const float textX = sp.x + 18.0f;
        const std::string marker = std::to_string(i + 1) + ".";
        drawText(dl, ImVec2(textX - textWidth(marker + " ", 12.0f, 400), sp.y), marker,
                 TextStyle{12.0f, 400, t.textSecondary, 1.5f});
        float linkW = 0.0f;
        if (step.linkLabel) linkW = textWidth(step.linkLabel, 11.0f, 650) + 16.0f + 2.0f;
        const float textW = innerW - 18.0f - (linkW > 0 ? linkW + 10.0f : 0.0f);
        ImGui::SetCursorScreenPos(ImVec2(textX, sp.y));
        const float th = richText(step.text, 12.0f, t.textSecondary, 1.5f, textW);
        if (step.linkLabel) {
          // Baseline-aligned with the first line of the step text.
          const float lh2 = 11.0f * 1.5f + 4.0f + 2.0f;
          const float base = baselineOffset(12.0f, 400, 1.5f);
          const float lbase = 1.0f + 2.0f + baselineOffset(11.0f, 650, 1.5f);
          const ImRect r(ImVec2(sp.x + innerW - linkW, sp.y + base - lbase), ImVec2(sp.x + innerW, sp.y + base - lbase + lh2));
          ImGui::PushID(static_cast<int>(i));
          const Hit h = hitRect("##step-link", r);
          ImGui::PopID();
          dl->AddRectFilled(r.Min, r.Max, h.hovered ? mix(t.accent, t.surface, 0.12f) : t.surface, 999.0f);
          dl->AddRect(r.Min, r.Max, mix(t.accent, t.border, 0.35f), 999.0f, 1.0f);
          drawText(dl, ImVec2(r.Min.x + 9.0f, r.Min.y + 3.0f), step.linkLabel, TextStyle{11.0f, 650, t.accent, 1.5f});
          if (h.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
          if (h.pressed) openExternal(step.url);
        }
        ImGui::SetCursorScreenPos(ImVec2(sp.x, sp.y + th));
      }
      gap(9);
      text("Credentials are stored encrypted on this machine only, using your OS keychain. No redirect URI needs "
           "registering.",
           TextStyle{12.0f, 400, t.textTertiary, 1.5f, true, innerW});
      gap(9);
      richText({{"Publishing leaves the app ", 400},
                {"unverified", 700},
                {", so the first sign-in shows a “Google hasn’t verified this app” screen — choose ", 400},
                {"Advanced → Go to Shiba Track", 700},
                {". That’s expected for a client you made for yourself, and it only appears once. Verification is "
                 "Google’s review process for apps handing out access to strangers, which this isn’t.",
                 400}},
               12.0f, t.textTertiary, 1.5f, innerW);
      gap(9);
      TextInputOptions io;
      io.placeholder = "Client ID";
      io.width = innerW;
      io.fontWeight = 400;
      if (!available) ImGui::BeginDisabled();
      textInput("##client-id", &clientId_, io);
      gap(9);
      io.placeholder = "Client secret";
      io.password = true;
      textInput("##client-secret", &clientSecret_, io);
      if (!available) ImGui::EndDisabled();
      gap(9);
      const bool custom = google && google->customCredentials;
      const float saveW = buttonSize("Save").x;
      const float removeW = custom ? buttonSize("Remove", ButtonOptions{ButtonVariant::Ghost}).x + 8.0f : 0.0f;
      ImGui::SetCursorScreenPos(ImVec2(innerX + innerW - saveW - removeW, ImGui::GetCursorScreenPos().y));
      if (custom) {
        ButtonOptions ro{ButtonVariant::Ghost};
        ro.disabled = !available;
        if (button("Remove##creds", ro) && cb.onClearCredentials) cb.onClearCredentials();
        ImGui::SameLine(0, 8);
      }
      ButtonOptions so{ButtonVariant::Secondary};
      so.disabled = trim(clientId_).empty() || !available;
      if (button("Save##creds", so)) {
        if (cb.onSetCredentials) cb.onSetCredentials(clientId_, clientSecret_);
        clientId_.clear();
        clientSecret_.clear();
      }
      ImGui::EndGroup();
      const float bottom = ImGui::GetItemRectMax().y + 13.0f;
      split.SetCurrentChannel(dl, 0);
      dl->AddRectFilled(bp, ImVec2(bp.x + W, bottom), t.surfaceSunken, t.radiusSm);
      dl->AddRect(bp, ImVec2(bp.x + W, bottom), t.border, t.radiusSm, 1.0f);
      split.Merge(dl);
      ImGui::SetCursorScreenPos(bp);
      ImGui::Dummy(ImVec2(W, bottom - bp.y));
    }
  }

  // ---- Footer ----
  if (modalFooter()) {
    const float left = ImGui::GetItemRectMin().x + 18.0f;
    const float right = ImGui::GetItemRectMax().x - 18.0f;
    const float y = ImGui::GetCursorScreenPos().y;
    if (connected) {
      ImGui::SetCursorScreenPos(ImVec2(left, y));
      ButtonOptions o{ButtonVariant::Danger};
      o.disabled = !available;
      if (button("Disconnect##google", o) && cb.onDisconnect) cb.onDisconnect();
    }
    ButtonOptions syncOpts{ButtonVariant::Primary, IconId::Restart};
    syncOpts.iconSize = 13.0f;
    syncOpts.disabled = syncing || !available;
    const char* syncLabel = syncing ? "Syncing…##google-sync" : "Sync now##google-sync";
    float rightW = buttonSize("Close", ButtonOptions{ButtonVariant::Ghost}).x;
    if (connected) rightW += 8.0f + buttonSize(syncLabel, syncOpts).x;
    ImGui::SetCursorScreenPos(ImVec2(right - rightW, y));
    if (button("Close##google", ButtonOptions{ButtonVariant::Ghost})) openFlag = false;
    if (connected) {
      ImGui::SameLine(0, 8);
      if (button(syncLabel, syncOpts) && cb.onSync) cb.onSync();
    }
  }
  endModal();
  open_ = openFlag;
}

}  // namespace shiba::ui::calendar
