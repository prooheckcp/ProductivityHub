#include "markdown.hpp"

#include <imgui_internal.h>
#include <md4c.h>

#include <algorithm>
#include <cmath>
#include <list>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#include "files.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::rich {
namespace {

// ---- AST -------------------------------------------------------------------------

enum RunFlag : uint8_t { kBold = 1, kItalic = 2, kCode = 4, kStrike = 8 };

struct Run {
  std::string text;
  uint8_t flags = 0;
  int link = -1;
  bool br = false;
  bool isImage = false;
  std::string src;  // image source
};

enum class Kind { Doc, Para, TightPara, Heading, CodeBlock, Quote, UL, OL, LI, HR, Table };

struct Node {
  Kind kind = Kind::Doc;
  int level = 0;     // heading level, list depth
  int start = 1;     // ordered list start
  char task = 0;     // ' ' or 'x' for task items
  std::vector<Run> runs;
  std::list<Node> children;
  std::string code;
  // table
  std::vector<std::vector<std::vector<Run>>> rows;
  int headerRows = 0;
  std::vector<int> align;  // 0 default, 1 left, 2 center, 3 right
};

struct Doc {
  Node root;
  std::vector<std::string> links;
};

struct Parser {
  Doc* doc;
  std::vector<Node*> stack;
  std::vector<uint8_t> flagStack;
  std::vector<int> linkStack;
  int imageDepth = 0;
  std::vector<Run>* target = nullptr;
  bool inTable = false, inHead = false;
  int listDepth = 0;

  uint8_t flags() const { return flagStack.empty() ? 0 : flagStack.back(); }
  int link() const { return linkStack.empty() ? -1 : linkStack.back(); }

  std::vector<Run>* runsForText() {
    if (target) return target;
    Node* top = stack.back();
    if (top->kind == Kind::LI || top->kind == Kind::Quote || top->kind == Kind::Doc) {
      // Tight list items carry their text directly; give it an implicit paragraph.
      if (top->children.empty() || top->children.back().kind != Kind::TightPara) {
        top->children.emplace_back();
        top->children.back().kind = Kind::TightPara;
      }
      return &top->children.back().runs;
    }
    return &top->runs;
  }

  void addText(const std::string& s, bool br = false) {
    if (imageDepth > 0) {
      // alt text of the current image run
      std::vector<Run>* r = runsForText();
      if (!r->empty() && r->back().isImage) r->back().text += s;
      return;
    }
    std::vector<Run>* r = runsForText();
    if (br) {
      Run run;
      run.br = true;
      r->push_back(run);
      return;
    }
    if (!r->empty() && !r->back().br && !r->back().isImage && r->back().flags == flags() && r->back().link == link()) {
      r->back().text += s;
      return;
    }
    Run run;
    run.text = s;
    run.flags = flags();
    run.link = link();
    r->push_back(std::move(run));
  }
};

std::string attr(const MD_ATTRIBUTE& a) { return std::string(a.text, a.size); }

std::string decodeEntity(const std::string& e) {
  if (e == "&amp;") return "&";
  if (e == "&lt;") return "<";
  if (e == "&gt;") return ">";
  if (e == "&quot;") return "\"";
  if (e == "&apos;") return "'";
  if (e == "&nbsp;") return "\xC2\xA0";
  if (e == "&copy;") return "\xC2\xA9";
  if (e == "&mdash;") return "\xE2\x80\x94";
  if (e == "&ndash;") return "\xE2\x80\x93";
  if (e == "&hellip;") return "\xE2\x80\xA6";
  if (e.size() > 3 && e[1] == '#') {
    unsigned cp = 0;
    try {
      cp = (e[2] == 'x' || e[2] == 'X') ? std::stoul(e.substr(3, e.size() - 4), nullptr, 16)
                                       : std::stoul(e.substr(2, e.size() - 3));
    } catch (...) {
      return e;
    }
    std::string out;
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) {
      out += static_cast<char>(0xC0 | (cp >> 6));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      out += static_cast<char>(0xE0 | (cp >> 12));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (cp >> 18));
      out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    }
    return out;
  }
  return e;
}

int enterBlock(MD_BLOCKTYPE type, void* detail, void* ud) {
  auto* p = static_cast<Parser*>(ud);
  Node* top = p->stack.back();
  auto push = [&](Kind k) -> Node* {
    top->children.emplace_back();
    Node* n = &top->children.back();
    n->kind = k;
    p->stack.push_back(n);
    return n;
  };
  switch (type) {
    case MD_BLOCK_DOC:
      break;
    case MD_BLOCK_QUOTE:
      push(Kind::Quote);
      break;
    case MD_BLOCK_UL: {
      Node* n = push(Kind::UL);
      n->level = p->listDepth++;
      break;
    }
    case MD_BLOCK_OL: {
      Node* n = push(Kind::OL);
      n->level = p->listDepth++;
      n->start = static_cast<int>(static_cast<MD_BLOCK_OL_DETAIL*>(detail)->start);
      break;
    }
    case MD_BLOCK_LI: {
      Node* n = push(Kind::LI);
      auto* d = static_cast<MD_BLOCK_LI_DETAIL*>(detail);
      if (d->is_task) n->task = (d->task_mark == 'x' || d->task_mark == 'X') ? 'x' : ' ';
      break;
    }
    case MD_BLOCK_HR:
      push(Kind::HR);
      break;
    case MD_BLOCK_H: {
      Node* n = push(Kind::Heading);
      n->level = static_cast<int>(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level);
      p->target = &n->runs;
      break;
    }
    case MD_BLOCK_CODE:
      push(Kind::CodeBlock);
      break;
    case MD_BLOCK_HTML:
      p->target = nullptr;
      push(Kind::Para);
      p->target = &p->stack.back()->runs;
      break;
    case MD_BLOCK_P: {
      if (p->inTable) break;
      Node* n = push(Kind::Para);
      p->target = &n->runs;
      break;
    }
    case MD_BLOCK_TABLE:
      push(Kind::Table);
      p->inTable = true;
      break;
    case MD_BLOCK_THEAD:
      p->inHead = true;
      break;
    case MD_BLOCK_TBODY:
      p->inHead = false;
      break;
    case MD_BLOCK_TR: {
      Node* t = p->stack.back();
      t->rows.emplace_back();
      if (p->inHead) t->headerRows++;
      break;
    }
    case MD_BLOCK_TH:
    case MD_BLOCK_TD: {
      Node* t = p->stack.back();
      if (t->rows.empty()) t->rows.emplace_back();
      t->rows.back().emplace_back();
      const int a = static_cast<int>(static_cast<MD_BLOCK_TD_DETAIL*>(detail)->align);
      const size_t col = t->rows.back().size() - 1;
      if (t->align.size() <= col) t->align.resize(col + 1, 0);
      if (t->headerRows == static_cast<int>(t->rows.size())) t->align[col] = a;
      p->target = &t->rows.back().back();
      break;
    }
  }
  return 0;
}

int leaveBlock(MD_BLOCKTYPE type, void*, void* ud) {
  auto* p = static_cast<Parser*>(ud);
  switch (type) {
    case MD_BLOCK_DOC:
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
    case MD_BLOCK_TR:
      break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
      p->target = nullptr;
      break;
    case MD_BLOCK_P:
      if (p->inTable) break;
      p->target = nullptr;
      p->stack.pop_back();
      break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
      p->listDepth--;
      p->stack.pop_back();
      break;
    case MD_BLOCK_TABLE:
      p->inTable = false;
      p->stack.pop_back();
      break;
    case MD_BLOCK_H:
    case MD_BLOCK_HTML:
      p->target = nullptr;
      p->stack.pop_back();
      break;
    default:
      p->stack.pop_back();
      break;
  }
  return 0;
}

int enterSpan(MD_SPANTYPE type, void* detail, void* ud) {
  auto* p = static_cast<Parser*>(ud);
  uint8_t f = p->flags();
  switch (type) {
    case MD_SPAN_EM:
      f |= kItalic;
      break;
    case MD_SPAN_STRONG:
      f |= kBold;
      break;
    case MD_SPAN_CODE:
      f |= kCode;
      break;
    case MD_SPAN_DEL:
      f |= kStrike;
      break;
    case MD_SPAN_A: {
      p->doc->links.push_back(attr(static_cast<MD_SPAN_A_DETAIL*>(detail)->href));
      p->linkStack.push_back(static_cast<int>(p->doc->links.size()) - 1);
      break;
    }
    case MD_SPAN_IMG: {
      if (p->imageDepth == 0) {
        Run run;
        run.isImage = true;
        run.src = attr(static_cast<MD_SPAN_IMG_DETAIL*>(detail)->src);
        run.link = p->link();
        p->runsForText()->push_back(std::move(run));
      }
      p->imageDepth++;
      break;
    }
    default:
      break;
  }
  p->flagStack.push_back(f);
  return 0;
}

int leaveSpan(MD_SPANTYPE type, void*, void* ud) {
  auto* p = static_cast<Parser*>(ud);
  if (!p->flagStack.empty()) p->flagStack.pop_back();
  if (type == MD_SPAN_A && !p->linkStack.empty()) p->linkStack.pop_back();
  if (type == MD_SPAN_IMG) p->imageDepth--;
  return 0;
}

int onText(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* ud) {
  auto* p = static_cast<Parser*>(ud);
  const std::string s(text, size);
  Node* top = p->stack.back();
  if (top->kind == Kind::CodeBlock && !p->target) {
    top->code += s;
    return 0;
  }
  switch (type) {
    case MD_TEXT_SOFTBR:
      p->addText(" ");
      break;
    case MD_TEXT_BR:
      p->addText("", true);
      break;
    case MD_TEXT_ENTITY:
      p->addText(decodeEntity(s));
      break;
    case MD_TEXT_NULLCHAR:
      p->addText("\xEF\xBF\xBD");
      break;
    default:
      p->addText(s);
      break;
  }
  return 0;
}

std::shared_ptr<Doc> parse(const std::string& src) {
  auto doc = std::make_shared<Doc>();
  Parser p;
  p.doc = doc.get();
  p.stack.push_back(&doc->root);
  MD_PARSER parser{};
  parser.abi_version = 0;
  parser.flags = MD_DIALECT_GITHUB;
  parser.enter_block = enterBlock;
  parser.leave_block = leaveBlock;
  parser.enter_span = enterSpan;
  parser.leave_span = leaveSpan;
  parser.text = onText;
  md_parse(src.data(), static_cast<MD_SIZE>(src.size()), &parser, &p);
  return doc;
}

// ---- Layout ----------------------------------------------------------------------

enum class Role : uint8_t { Primary, Secondary, Tertiary, Accent, Border, Sunken };

struct Cmd {
  enum Type : uint8_t { Text, Fill, Line, Image, Check, Bullet } type = Text;
  ImVec2 a, b;
  Role role = Role::Primary;
  float size = 13.0f;
  float lineHeight = 1.5f;
  int weight = 400;
  bool italic = false;
  float rounding = 0.0f;
  int link = -1;
  std::string text;  // text, image path; Check: "x" when checked; Bullet: style
};

struct Layout {
  std::vector<Cmd> cmds;
  std::vector<std::pair<ImRect, int>> linkRects;
  float height = 0.0f;
};

struct InlineStyle {
  float size;
  int weight;
  float lineHeight;
  Role role;
  float align = 0.0f;  // 0 left, .5 centre, 1 right
};

bool isCjk(unsigned cp) { return cp >= 0x2E80 && cp <= 0x9FFF; }
bool isCjk2(unsigned cp) { return (cp >= 0xAC00 && cp <= 0xD7AF) || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFF00 && cp <= 0xFFEF); }

unsigned decodeUtf8(const char* s, size_t n, size_t* len) {
  const auto c = static_cast<unsigned char>(s[0]);
  if (c < 0x80 || n < 2) {
    *len = 1;
    return c;
  }
  if ((c >> 5) == 6) {
    *len = 2;
    return ((c & 0x1F) << 6) | (s[1] & 0x3F);
  }
  if ((c >> 4) == 14 && n >= 3) {
    *len = 3;
    return ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
  }
  if (n >= 4) {
    *len = 4;
    return ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
  }
  *len = 1;
  return c;
}

struct Token {
  std::string text;  // includes trailing spaces
  float width = 0;   // with trailing spaces
  float inkWidth = 0;  // without trailing spaces
  const Run* run = nullptr;
  float size = 13, weight = 400;
  float imgW = 0, imgH = 0;
  bool br = false;
  float padL = 0, padR = 0;
};

struct Ctx {
  MarkdownStyle style;
  Layout* out;
};

float runSize(const Run& r, const InlineStyle& s) { return (r.flags & kCode) ? 12.0f : s.size; }
int runWeight(const Run& r, const InlineStyle& s) { return (r.flags & kBold) ? std::max(s.weight, 700) : s.weight; }

// Splits runs into breakable tokens.
std::vector<Token> tokenize(const std::vector<Run>& runs, const InlineStyle& s, float maxW) {
  std::vector<Token> toks;
  for (const Run& r : runs) {
    if (r.br) {
      Token t;
      t.br = true;
      t.run = &r;
      toks.push_back(t);
      continue;
    }
    if (r.isImage) {
      Token t;
      t.run = &r;
      const bool remote = r.src.rfind("http", 0) == 0 || r.src.rfind("data:", 0) == 0;
      std::shared_ptr<Texture> tex = remote ? nullptr : imageTexture(r.src);
      if (tex) {
        const ImVec2 sz = tex->size();
        // HiDPI: decoded pixels are CSS pixels (like <img> at its natural size).
        t.imgW = std::min(sz.x, maxW);
        t.imgH = sz.y * (t.imgW / std::max(1.0f, sz.x));
        t.width = t.inkWidth = t.imgW;
      } else {
        t.text = r.text;  // alt text
        t.size = s.size;
        t.weight = s.weight;
        t.width = t.inkWidth = textSize(t.text, t.size, static_cast<int>(t.weight)).x;
      }
      toks.push_back(t);
      continue;
    }
    const float size = runSize(r, s);
    const int weight = runWeight(r, s);
    const std::string& txt = r.text;
    size_t i = 0;
    const size_t firstTok = toks.size();
    while (i < txt.size()) {
      size_t j = i;
      // word: until space or a CJK char boundary
      size_t len = 0;
      unsigned cp = decodeUtf8(txt.data() + j, txt.size() - j, &len);
      if (isCjk(cp) || isCjk2(cp)) {
        j += len;
      } else {
        while (j < txt.size()) {
          cp = decodeUtf8(txt.data() + j, txt.size() - j, &len);
          if (txt[j] == ' ' || isCjk(cp) || isCjk2(cp)) break;
          j += len;
        }
      }
      const size_t inkEnd = j;
      while (j < txt.size() && txt[j] == ' ') ++j;
      if (j == i) j = i + 1;
      Token t;
      t.run = &r;
      t.size = size;
      t.weight = static_cast<float>(weight);
      t.text = txt.substr(i, j - i);
      t.width = textSize(t.text, size, weight).x;
      t.inkWidth = inkEnd > i ? textSize(std::string_view(txt).substr(i, inkEnd - i), size, weight).x : 0.0f;
      toks.push_back(std::move(t));
      i = j;
    }
    if ((r.flags & kCode) && toks.size() > firstTok) {
      // padding: 1px 5px
      toks[firstTok].padL = 5;
      toks.back().padR = 5;
    }
  }
  return toks;
}

ImU32 roleColor(Role r) {
  const Tokens& t = tokens();
  switch (r) {
    case Role::Primary: return t.textPrimary;
    case Role::Secondary: return t.textSecondary;
    case Role::Tertiary: return t.textTertiary;
    case Role::Accent: return t.accentText;
    case Role::Border: return t.border;
    case Role::Sunken: return t.fillSubtle;
  }
  return t.textPrimary;
}

// Lays out inline runs; returns the height.
float layoutInline(const std::vector<Run>& runs, float x, float y, float width, const InlineStyle& s, Layout& out) {
  std::vector<Token> toks = tokenize(runs, s, width);
  // Split overlong tokens by characters.
  std::vector<Token> fitted;
  for (Token& t : toks) {
    if (t.br || t.imgW > 0 || t.inkWidth + t.padL + t.padR <= width || t.text.size() <= 1) {
      fitted.push_back(std::move(t));
      continue;
    }
    std::string cur;
    size_t i = 0;
    while (i < t.text.size()) {
      size_t len = 0;
      decodeUtf8(t.text.data() + i, t.text.size() - i, &len);
      const std::string next = cur + t.text.substr(i, len);
      if (!cur.empty() && textSize(next, t.size, static_cast<int>(t.weight)).x > width) {
        Token piece = t;
        piece.text = cur;
        piece.width = piece.inkWidth = textSize(cur, t.size, static_cast<int>(t.weight)).x;
        fitted.push_back(piece);
        cur.clear();
      }
      cur += t.text.substr(i, len);
      i += len;
    }
    Token piece = t;
    piece.text = cur;
    piece.width = textSize(cur, t.size, static_cast<int>(t.weight)).x;
    piece.inkWidth = piece.width;
    fitted.push_back(piece);
  }

  struct Line {
    size_t begin, end;
    float width;
  };
  std::vector<Line> lines;
  size_t lineStart = 0;
  float lineW = 0;
  for (size_t i = 0; i < fitted.size(); ++i) {
    const Token& t = fitted[i];
    if (t.br) {
      lines.push_back({lineStart, i, lineW});
      lineStart = i + 1;
      lineW = 0;
      continue;
    }
    const float w = t.padL + t.inkWidth + t.padR;
    if (i > lineStart && lineW + w > width + 0.5f) {
      lines.push_back({lineStart, i, lineW});
      lineStart = i;
      lineW = 0;
    }
    lineW += t.padL + t.width + t.padR;
  }
  if (lineStart < fitted.size() || lines.empty()) lines.push_back({lineStart, fitted.size(), lineW});

  float cy = y;
  for (const Line& ln : lines) {
    float lh = s.size * s.lineHeight;
    for (size_t i = ln.begin; i < ln.end; ++i) {
      const Token& t = fitted[i];
      if (t.imgH > 0) lh = std::max(lh, t.imgH);
      else lh = std::max(lh, t.size * s.lineHeight);
    }
    float cx = x;
    if (s.align > 0) cx = x + (width - ln.width) * s.align;
    for (size_t i = ln.begin; i < ln.end; ++i) {
      const Token& t = fitted[i];
      if (t.br) continue;
      const Run& r = *t.run;
      if (t.imgH > 0) {
        Cmd c;
        c.type = Cmd::Image;
        c.a = ImVec2(cx, cy + lh - t.imgH);
        c.b = ImVec2(cx + t.imgW, cy + lh);
        c.text = r.src;
        c.rounding = 0;
        out.cmds.push_back(c);
        if (r.link >= 0) out.linkRects.push_back({ImRect(c.a, c.b), r.link});
        cx += t.imgW;
        continue;
      }
      const float box = t.size * s.lineHeight;
      const float ty = cy + (lh - box) * 0.5f;
      Role role = s.role;
      if (r.link >= 0) role = Role::Accent;
      if (r.isImage) role = Role::Tertiary;
      const bool last = (i + 1 == ln.end);
      const float drawW = last ? t.inkWidth : t.width;
      if (r.flags & kCode) {
        Cmd bg;
        bg.type = Cmd::Fill;
        const float glyph = t.size * 1.25f;
        bg.a = ImVec2(cx, ty + (box - glyph) * 0.5f - 1);
        bg.b = ImVec2(cx + t.padL + drawW + t.padR, ty + (box + glyph) * 0.5f + 1);
        bg.role = Role::Sunken;
        bg.rounding = 4.0f;
        out.cmds.push_back(bg);
      }
      cx += t.padL;
      Cmd c;
      c.type = Cmd::Text;
      c.a = ImVec2(cx, ty);
      c.text = t.text;
      c.size = t.size;
      c.lineHeight = s.lineHeight;
      c.weight = static_cast<int>(t.weight);
      c.italic = (r.flags & kItalic) != 0;
      c.role = role;
      out.cmds.push_back(c);
      if (r.link >= 0 || (r.flags & kStrike)) {
        Cmd l;
        l.type = Cmd::Line;
        const float yy = (r.flags & kStrike) ? std::round(ty + box * 0.5f + t.size * 0.06f) + 0.5f
                                              : std::round(ty + box * 0.5f + t.size * 0.45f) + 0.5f;
        l.a = ImVec2(cx, yy);
        l.b = ImVec2(cx + drawW, yy);
        l.role = role;
        out.cmds.push_back(l);
      }
      if (r.link >= 0) out.linkRects.push_back({ImRect(ImVec2(cx, ty), ImVec2(cx + t.width, ty + box)), r.link});
      cx += t.width + t.padR;
    }
    cy += lh;
  }
  return cy - y;
}

struct Margins {
  float top, bottom;
};

Margins marginsFor(const Node& n, float base) {
  switch (n.kind) {
    case Kind::Para:
    case Kind::UL:
    case Kind::OL:
    case Kind::Quote:
    case Kind::Table:
      return {8, 8};
    case Kind::Heading:
      return {12, 6};
    case Kind::LI:
      return {2, 2};
    case Kind::CodeBlock:
      return {base, base};  // pre { margin: 1em 0 }
    case Kind::HR:
      return {base * 0.5f, base * 0.5f};
    default:
      return {0, 0};
  }
}

// Lays out the children of `parent` from y; returns the content height and the
// trailing margin that is still pending (it collapses with what follows).
float layoutBlocks(const Node& parent, float x, float y, float width, const Ctx& ctx, Role role, float* trailing);

float layoutBlock(const Node& n, float x, float y, float width, const Ctx& ctx, Role role, float* trailing, int index) {
  const float base = ctx.style.fontSize;
  Layout& out = *ctx.out;
  *trailing = 0;
  switch (n.kind) {
    case Kind::Para:
      return layoutInline(n.runs, x, y, width, {base, 400, ctx.style.paragraphLineHeight, role}, out);
    case Kind::TightPara:
      return layoutInline(n.runs, x, y, width, {base, 400, ctx.style.bodyLineHeight, role}, out);
    case Kind::Heading: {
      float size = base;
      if (n.level == 1) size = 18;
      else if (n.level == 2) size = 16;
      else if (n.level == 3) size = 14;
      return layoutInline(n.runs, x, y, width, {size, 650, ctx.style.bodyLineHeight, role}, out);
    }
    case Kind::HR: {
      Cmd l;
      l.type = Cmd::Line;
      l.a = ImVec2(x, y + 0.5f);
      l.b = ImVec2(x + width, y + 0.5f);
      l.role = Role::Border;
      out.cmds.push_back(l);
      return 2.0f;
    }
    case Kind::CodeBlock: {
      std::string code = n.code;
      while (!code.empty() && code.back() == '\n') code.pop_back();
      const float lh = 12.0f * ctx.style.bodyLineHeight;
      int lines = 1;
      for (char c : code) lines += c == '\n';
      const float h = 20.0f + lh * lines;
      Cmd bg;
      bg.type = Cmd::Fill;
      bg.a = ImVec2(x, y);
      bg.b = ImVec2(x + width, y + h);
      bg.role = Role::Sunken;
      bg.rounding = tokens().radiusSm;
      out.cmds.push_back(bg);
      size_t start = 0;
      float cy = y + 10;
      while (start <= code.size()) {
        size_t end = code.find('\n', start);
        if (end == std::string::npos) end = code.size();
        Cmd c;
        c.type = Cmd::Text;
        c.a = ImVec2(x + 10, cy);
        c.text = code.substr(start, end - start);
        c.size = 12.0f;
        c.lineHeight = ctx.style.bodyLineHeight;
        c.role = role;
        c.rounding = width - 20;  // clip width (reused field)
        out.cmds.push_back(c);
        cy += lh;
        start = end + 1;
      }
      return h;
    }
    case Kind::Quote: {
      const float h = layoutBlocks(n, x + 12, y, width - 12, ctx, Role::Secondary, trailing);
      Cmd bar;
      bar.type = Cmd::Fill;
      bar.a = ImVec2(x, y);
      bar.b = ImVec2(x + 3, y + h);
      bar.role = Role::Border;
      bar.rounding = 1.5f;
      out.cmds.push_back(bar);
      return h;
    }
    case Kind::UL:
    case Kind::OL: {
      float cy = y;
      float pending = 0;
      int i = 0;
      for (const Node& li : n.children) {
        const Margins m = marginsFor(li, base);
        if (i > 0) cy += std::max(pending, m.top);
        const float itemX = x + 22;
        // Marker on the first line box.
        const float markerBox = base * ctx.style.bodyLineHeight;
        if (n.kind == Kind::UL) {
          Cmd b;
          b.type = Cmd::Bullet;
          b.a = ImVec2(itemX - 13, cy + markerBox * 0.5f);
          b.size = base;
          b.text = std::to_string(std::min(n.level, 2));
          b.role = role;
          out.cmds.push_back(b);
        } else {
          Cmd c;
          c.type = Cmd::Text;
          const std::string num = std::to_string(n.start + i) + ".";
          c.text = num;
          c.size = base;
          c.lineHeight = ctx.style.bodyLineHeight;
          c.role = role;
          c.a = ImVec2(itemX - 6 - textSize(num, base, 400).x, cy);
          out.cmds.push_back(c);
        }
        float contentX = itemX;
        if (li.task) {
          Cmd chk;
          chk.type = Cmd::Check;
          chk.a = ImVec2(itemX + 4, cy + (markerBox - 13) * 0.5f);
          chk.b = ImVec2(chk.a.x + 13, chk.a.y + 13);
          chk.text = li.task == 'x' ? "x" : "";
          out.cmds.push_back(chk);
          contentX += 4 + 13 + 3;
        }
        float t = 0;
        const float h = layoutBlocks(li, contentX, cy, x + width - contentX, ctx, role, &t);
        cy += std::max(h, markerBox);
        pending = std::max(m.bottom, t);
        ++i;
      }
      *trailing = pending;
      return cy - y;
    }
    case Kind::LI:
      return layoutBlocks(n, x, y, width, ctx, role, trailing);
    case Kind::Table: {
      // border-collapse table; cells padding 4px 8px, 12.5px; th bold + centred.
      size_t cols = 0;
      for (const auto& row : n.rows) cols = std::max(cols, row.size());
      if (cols == 0) return 0;
      const float fs = 12.5f;
      std::vector<float> natural(cols, 0.0f);
      for (size_t r = 0; r < n.rows.size(); ++r)
        for (size_t c = 0; c < n.rows[r].size(); ++c) {
          float w = 0;
          for (const Run& run : n.rows[r][c]) w += textSize(run.text, fs, static_cast<int>(r) < n.headerRows ? 700 : 400).x;
          natural[c] = std::max(natural[c], w + 16 + 1);
        }
      float total = 1;
      for (float w : natural) total += w;
      if (total > width) {
        const float scale = (width - 1) / (total - 1);
        for (float& w : natural) w = std::max(30.0f, w * scale);
      }
      float cy = y;
      std::vector<float> colX(cols + 1, x);
      for (size_t c = 0; c < cols; ++c) colX[c + 1] = colX[c] + natural[c];
      for (size_t r = 0; r < n.rows.size(); ++r) {
        const bool head = static_cast<int>(r) < n.headerRows;
        float rowH = fs * ctx.style.bodyLineHeight + 8;
        const size_t cmdStart = out.cmds.size();
        std::vector<float> heights;
        for (size_t c = 0; c < cols; ++c) {
          const int a = c < n.align.size() ? n.align[c] : 0;
          const float al = a == 2 ? 0.5f : a == 3 ? 1.0f : (a == 0 && head ? 0.5f : 0.0f);
          static const std::vector<Run> empty;
          const std::vector<Run>& cell = c < n.rows[r].size() ? n.rows[r][c] : empty;
          const float h = layoutInline(cell, colX[c] + 9, cy + 5, natural[c] - 17,
                                       {fs, head ? 700 : 400, ctx.style.bodyLineHeight, role, al}, out);
          rowH = std::max(rowH, h + 9);
        }
        (void)cmdStart;
        for (size_t c = 0; c <= cols; ++c) {
          Cmd v;
          v.type = Cmd::Line;
          v.a = ImVec2(colX[c] + 0.5f, cy);
          v.b = ImVec2(colX[c] + 0.5f, cy + rowH + 1);
          v.role = Role::Border;
          out.cmds.push_back(v);
        }
        Cmd hl;
        hl.type = Cmd::Line;
        hl.a = ImVec2(x, cy + 0.5f);
        hl.b = ImVec2(colX[cols] + 1, cy + 0.5f);
        hl.role = Role::Border;
        out.cmds.push_back(hl);
        cy += rowH;
      }
      Cmd hl;
      hl.type = Cmd::Line;
      hl.a = ImVec2(x, cy + 0.5f);
      hl.b = ImVec2(colX[cols] + 1, cy + 0.5f);
      hl.role = Role::Border;
      out.cmds.push_back(hl);
      return cy + 1 - y;
    }
    default:
      return layoutBlocks(n, x, y, width, ctx, role, trailing);
  }
  (void)index;
}

float layoutBlocks(const Node& parent, float x, float y, float width, const Ctx& ctx, Role role, float* trailing) {
  float cy = y;
  float pending = 0;
  int i = 0;
  for (const Node& n : parent.children) {
    const Margins m = marginsFor(n, ctx.style.fontSize);
    // .markdown-body :first-child { margin-top: 0 }
    if (i > 0) cy += std::max(pending, m.top);
    float t = 0;
    cy += layoutBlock(n, x, cy, width, ctx, role, &t, i);
    pending = std::max(m.bottom, t);
    ++i;
  }
  *trailing = pending;
  return cy - y;
}

// ---- Cache -----------------------------------------------------------------------

std::unordered_map<size_t, std::shared_ptr<Doc>> g_docs;
std::unordered_map<std::string, std::shared_ptr<Layout>> g_layouts;

std::shared_ptr<Layout> layoutFor(const std::string& src, float width, const MarkdownStyle& style) {
  const size_t h = std::hash<std::string>{}(src);
  char key[160];
  std::snprintf(key, sizeof key, "%zx|%d|%.2f|%.2f|%.2f|%d|%p", h, static_cast<int>(width), style.fontSize,
                style.bodyLineHeight, style.paragraphLineHeight, imageGeneration(), static_cast<void*>(font(400)));
  auto it = g_layouts.find(key);
  if (it != g_layouts.end()) return it->second;
  if (g_layouts.size() > 300) g_layouts.clear();
  if (g_docs.size() > 300) g_docs.clear();
  std::shared_ptr<Doc>& doc = g_docs[h];
  if (!doc) doc = parse(src);
  auto layout = std::make_shared<Layout>();
  Ctx ctx{style, layout.get()};
  float trailing = 0;
  const float content = layoutBlocks(doc->root, 0, 0, std::max(10.0f, width), ctx, Role::Primary, &trailing);
  // The containers have padding, so the last child's bottom margin stays inside.
  layout->height = content + trailing;
  g_layouts[key] = layout;
  // Keep the doc's links alive in the layout (index -> url) via text of a pseudo cmd.
  for (size_t i = 0; i < doc->links.size(); ++i) {
    Cmd c;
    c.type = Cmd::Text;
    c.size = 0;  // marker: link table entry, not drawn
    c.link = static_cast<int>(i);
    c.text = doc->links[i];
    layout->cmds.push_back(c);
  }
  return layout;
}

void shearVertices(ImDrawList* dl, int start, float centerY) {
  for (int i = start; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    v.pos.x += (centerY - v.pos.y) * 0.2f;
  }
}

}  // namespace

float markdownHeight(const std::string& source, float width, const MarkdownStyle& style) {
  return layoutFor(source, std::floor(width), style)->height;
}

float markdown(const char* idStr, const std::string& source, const MarkdownStyle& style) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return 0;
  const float width = std::floor(style.width > 0 ? style.width : ImGui::GetContentRegionAvail().x);
  std::shared_ptr<Layout> layout = layoutFor(source, width, style);
  const ImVec2 o = window->DC.CursorPos;
  const ImRect bb(o, ImVec2(o.x + width, o.y + layout->height));
  ImGui::ItemSize(bb);
  const ImGuiID id = window->GetID(idStr);
  if (!ImGui::ItemAdd(bb, id)) return layout->height;
  ImDrawList* dl = window->DrawList;
  const ImVec4 clip = dl->_ClipRectStack.back();
  std::vector<std::string> links;
  for (const Cmd& c : layout->cmds) {
    if (c.type == Cmd::Text && c.size == 0 && c.link >= 0) {
      if (links.size() <= static_cast<size_t>(c.link)) links.resize(c.link + 1);
      links[c.link] = c.text;
      continue;
    }
    const ImVec2 a(o.x + c.a.x, o.y + c.a.y), b(o.x + c.b.x, o.y + c.b.y);
    const float bottom = c.type == Cmd::Text ? a.y + c.size * c.lineHeight : std::max(a.y, b.y);
    if (bottom < clip.y || a.y > clip.w) continue;
    switch (c.type) {
      case Cmd::Text: {
        TextStyle ts{c.size, c.weight, roleColor(c.role), c.lineHeight};
        const int start = dl->VtxBuffer.Size;
        if (c.rounding > 0) {
          dl->PushClipRect(a, ImVec2(a.x + c.rounding, a.y + c.size * c.lineHeight), true);
          drawText(dl, a, c.text, ts);
          dl->PopClipRect();
        } else {
          drawText(dl, a, c.text, ts);
        }
        if (c.italic) shearVertices(dl, start, a.y + c.size * c.lineHeight * 0.5f);
        break;
      }
      case Cmd::Fill:
        dl->AddRectFilled(a, b, roleColor(c.role), c.rounding);
        break;
      case Cmd::Line:
        dl->AddLine(a, b, roleColor(c.role), 1.0f);
        break;
      case Cmd::Image:
        if (auto tex = imageTexture(c.text)) drawImage(dl, *tex, a, b, ImageFit::Fill, c.rounding);
        break;
      case Cmd::Check: {
        const Tokens& t = tokens();
        const bool on = !c.text.empty();
        // A disabled checkbox (remark-gfm renders <input type=checkbox disabled>).
        if (on) {
          fillAccentSheen(dl, a, b, 4.0f, 0.75f);
          drawIcon(dl, IconId::Check, ImVec2(a.x + 1, a.y + 1), 11.0f, t.accentContrast);
        } else {
          dl->AddRectFilled(a, b, t.inputBg, 4.0f);
          dl->AddRect(a, b, t.inputBorderHover, 4.0f);
        }
        break;
      }
      case Cmd::Bullet: {
        const ImU32 col = roleColor(c.role);
        const float r = c.size * 0.17f;
        if (c.text == "0") dl->AddCircleFilled(a, r, col);
        else if (c.text == "1") dl->AddCircle(a, r, col, 0, 1.0f);
        else dl->AddRectFilled(ImVec2(a.x - r, a.y - r), ImVec2(a.x + r, a.y + r), col);
        break;
      }
    }
  }
  // Links: pointer cursor and open in the browser.
  if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
    const ImVec2 m = ImGui::GetIO().MousePos;
    for (const auto& [r, link] : layout->linkRects) {
      const ImRect rr(ImVec2(o.x + r.Min.x, o.y + r.Min.y), ImVec2(o.x + r.Max.x, o.y + r.Max.y));
      if (!rr.Contains(m)) continue;
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && link < static_cast<int>(links.size())) openUrl(links[link]);
      break;
    }
  }
  return layout->height;
}

}  // namespace shiba::ui::rich
