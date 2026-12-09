// Dev-only widget gallery (/dev/widgets, /dev/modal): every widget of the kit
// on one page, for screenshot checks. Not part of the Electron app.
#include <string>

#include "shiba/ui/widgets.hpp"

namespace shiba::ui {
namespace {

void drawGallery(const Route& route) {
  const Tokens& t = tokens();
  pageHeader("Widget gallery", "Dev only: every widget of the kit", [] {
    button("Secondary##hdr");
    ImGui::SameLine(0, 8);
    button("New timer##hdr", ButtonOptions{ButtonVariant::Primary, IconId::Plus});
  });

  // Reskin: the type scale and the DESIGN.md recipes.
  {
    const float colW = (ImGui::GetContentRegionAvail().x - 16.0f) * 0.5f;
    ImGui::BeginGroup();
    CardOptions co;
    co.width = colW;
    co.lift = false;
    beginCard("type", co);
    sectionLabel("Type scale");
    text("01:24:07", t.type.display);
    text("Page title", t.type.title);
    text("Section heading", t.type.heading);
    text("Subheading for list rows", t.type.subheading);
    text("Body text reads at 13.5px with a 1.5 line height.", t.type.body);
    text("Secondary text for descriptions and meta.", t.type.secondary);
    text("Caption · 12px tertiary", t.type.caption);
    endCard();
    ImGui::EndGroup();
    ImGui::SameLine(0, 16);
    ImGui::BeginGroup();
    co.width = colW;
    beginCard("recipes", co);
    sectionHeader("Today", "3 sessions", [] { button("View all##rec", ButtonOptions{ButtonVariant::Ghost}); });
    ListRowOptions row;
    row.icon = IconId::Timer;
    row.title = "Deep work";
    row.subtitle = "Started 9:30";
    row.trailing = "1:12:40";
    listRow("##row1", row);
    row.icon = IconId::Code;
    row.title = "Code review";
    row.subtitle = "Started 11:05";
    row.trailing = "0:41:08";
    row.selected = true;
    listRow("##row2", row);
    divider(10);
    static int chipSel = 0;
    if (chip("##c1", "All", chipSel == 0)) chipSel = 0;
    ImGui::SameLine(0, 6);
    if (chip("##c2", "Work", chipSel == 1, IconId::Tag)) chipSel = 1;
    ImGui::SameLine(0, 6);
    if (chip("##c3", "Personal", chipSel == 2)) chipSel = 2;
    ImGui::SameLine(0, 14);
    badge("Done", Tone::Success);
    ImGui::SameLine(0, 6);
    badge("Due today", Tone::Warning);
    ImGui::SameLine(0, 6);
    badge("3 new", Tone::Accent);
    endCard();
    ImGui::EndGroup();
    gap(16);
    const float tileW = (ImGui::GetContentRegionAvail().x - 32.0f) / 3.0f;
    statTile("##s1", "4h 12m", "Tracked today", IconId::Timer, tileW);
    ImGui::SameLine(0, 16);
    statTile("##s2", "18", "Tasks completed", IconId::Check, tileW);
    ImGui::SameLine(0, 16);
    statTile("##s3", "7 days", "Current streak", IconId::Trophy, tileW);
    gap(16);
  }

  beginCard("buttons");
  text("Buttons", TextStyle{15.0f, 650});
  gap(12);
  button("Primary", ButtonOptions{ButtonVariant::Primary});
  ImGui::SameLine(0, 8);
  button("Secondary");
  ImGui::SameLine(0, 8);
  button("Ghost", ButtonOptions{ButtonVariant::Ghost});
  ImGui::SameLine(0, 8);
  button("Danger", ButtonOptions{ButtonVariant::Danger});
  ImGui::SameLine(0, 8);
  ButtonOptions dis;
  dis.disabled = true;
  button("Disabled", dis);
  ImGui::SameLine(0, 8);
  button("Start", ButtonOptions{ButtonVariant::Primary, IconId::Play});
  ImGui::SameLine(0, 8);
  iconButton("##trash", IconId::Trash);
  gap(16);
  text("Progress", TextStyle{13.0f, 600, t.textSecondary});
  gap(6);
  progressBar(64.0f);
  gap(6);
  static const std::string lbl = "3 / 8";
  progressBar(37.5f, &lbl, "##p2");
  endCard();
  gap(16);

  beginCard("forms");
  text("Form controls", TextStyle{15.0f, 650});
  gap(12);
  static std::string name = "Deep work";
  static std::string empty;
  formLabel("Name");
  textInput("##name", &name);
  gap(14);
  formLabel("Notes");
  textInput("##notes", &empty, TextInputOptions{"Optional description…"});
  gap(14);
  static int sel = 1;
  formLabel("Repeat");
  select("##repeat", &sel, {"Never", "Daily", "Weekly", "Monthly"});
  gap(14);
  static bool on = true, off = false;
  toggle("##t1", &on);
  ImGui::SameLine(0, 12);
  toggle("##t2", &off);
  ImGui::SameLine(0, 24);
  static int seg = 0;
  segmented("##seg", &seg, {tr("nav.calendarMonth"), tr("nav.calendarWeek"), tr("nav.calendarDay"), tr("nav.calendarSchedule")});
  gap(14);
  static int tab = 0;
  tabs("##tabs", &tab, {tr("auth.signIn"), tr("auth.signUp")}, 320.0f);
  gap(14);
  static std::string lang = "TypeScript";
  std::vector<IconOption> opts;
  for (const char* l : {"TypeScript", "Python", "C++", "Rust", "Go"}) opts.push_back(IconOption{l, l, languageIcon(l), {}});
  formLabel("Language");
  iconSelect("##lang", &lang, opts);
  endCard();
  gap(16);

  beginCard("icons");
  text("Icons", TextStyle{15.0f, 650});
  gap(12);
  for (int i = 0; i < static_cast<int>(IconId::Count); ++i) {
    if (i % 19 != 0) ImGui::SameLine(0, 14);
    icon(static_cast<IconId>(i), 20.0f, t.textPrimary);
  }
  gap(12);
  text("日本語のテキスト・中文文本 — Japanese and Chinese from system fonts", TextStyle{14.0f, 400});
  endCard();
  gap(16);

  emptyState("No timers yet", "Create a timer to start tracking where your time goes.",
             [] { button("Create timer", ButtonOptions{ButtonVariant::Primary, IconId::Plus}); });

  static bool modalOpen = route.params.count("what") && route.params.at("what") == "modal";
  static bool confirmOpen = false;
  if (beginModal("Edit timer", &modalOpen)) {
    formLabel("Name");
    textInput("##modal-name", &name);
    gap(14);
    text("Changes apply to future sessions only.", TextStyle{13.5f, 400, t.textSecondary, 1.6f, true});
    if (modalFooter()) {
      if (button("Cancel##m", ButtonOptions{ButtonVariant::Ghost})) modalOpen = false;
      ImGui::SameLine(0, 8);
      if (button("Delete##m", ButtonOptions{ButtonVariant::Danger})) confirmOpen = true;
      ImGui::SameLine(0, 8);
      if (button("Save##m", ButtonOptions{ButtonVariant::Primary})) modalOpen = false;
    }
    endModal();
  }
  confirmDialog("Delete timer?", "This removes the timer and all of its sessions. This can't be undone.", &confirmOpen,
                "Delete");
}

}  // namespace

SHIBA_SCREEN("dev", drawGallery);

}  // namespace shiba::ui
