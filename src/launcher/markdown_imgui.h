// Session 81 (Jarrod): the update dialog shows the release notes as GitHub writes them (markdown), drawn with Dear
// ImGui. A small subset, enough for our changelog style: "# " headings, "- " / "* " bullets, "> " quotes, ``` code
// blocks, "---" rules, and inside a line **bold**, `code` and [text](https://link). Anything else shows as plain text.
// Shared by the PC and the Android launcher (both draw with ImGui); links go through the caller's opener, which only
// ever opens https:// addresses.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "imgui.h"

namespace launcher {

struct MdSpan {
  std::string text, url;
  int style = 0;  // 0 plain, 1 bold, 2 code, 3 link
};

inline std::vector<MdSpan> MdInline(const std::string& s) {
  std::vector<MdSpan> out;
  std::string cur;
  auto flush = [&] {
    if (!cur.empty()) out.push_back({cur, {}, 0}), cur.clear();
  };
  for (size_t i = 0; i < s.size();) {
    if (s.compare(i, 2, "**") == 0) {
      const size_t e = s.find("**", i + 2);
      if (e != std::string::npos && e > i + 2) {
        flush();
        out.push_back({s.substr(i + 2, e - i - 2), {}, 1});
        i = e + 2;
        continue;
      }
    }
    if (s[i] == '`') {
      const size_t e = s.find('`', i + 1);
      if (e != std::string::npos && e > i + 1) {
        flush();
        out.push_back({s.substr(i + 1, e - i - 1), {}, 2});
        i = e + 1;
        continue;
      }
    }
    if (s[i] == '[') {
      const size_t mid = s.find("](", i + 1);
      const size_t end = mid == std::string::npos ? mid : s.find(')', mid + 2);
      if (end != std::string::npos) {
        flush();
        out.push_back({s.substr(i + 1, mid - i - 1), s.substr(mid + 2, end - mid - 2), 3});
        i = end + 1;
        continue;
      }
    }
    cur += s[i++];
  }
  flush();
  return out;
}

// The release notes GitHub serves are HTML plus GitHub-flavoured Markdown (ci/release-notes.md: a centred
// header, a [!IMPORTANT] callout, a download table), and this renderer only knows Markdown: an HTML tag would
// show up as literal text on the phone. ReleaseNotesPlainText turns such a body into plain prose first —
// <br> and <p> become line breaks, every other tag is dropped, entities are decoded, and the Markdown marks
// (headings, quotes, bullets, bold, code, links, rules, tables) are flattened to the words they carry — so
// the LOG DAN UPDATE page reads the note instead of its markup. Any other place that shows a release body
// can reuse it; RenderMarkdown still draws the result (plain lines, and "- " lines as bullets).
inline std::string ReleaseNotesPlainText(const std::string& md) {
  auto trim = [](const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return std::string();
    const size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
  };
  // Pass 1: tags out (<br> and <p> become a break, anything else is dropped).
  std::string no_tags;
  no_tags.reserve(md.size());
  for (size_t i = 0; i < md.size();) {
    if (md[i] != '<') {
      no_tags += md[i++];
      continue;
    }
    const size_t close = md.find('>', i + 1);
    if (close == std::string::npos) {  // a "<" that opens nothing: keep it, it is prose
      no_tags += md[i++];
      continue;
    }
    size_t name = i + 1;
    if (name < close && md[name] == '/') ++name;
    size_t end = name;
    while (end < close &&
           ((md[end] >= 'a' && md[end] <= 'z') || (md[end] >= 'A' && md[end] <= 'Z')))
      ++end;
    std::string tag = md.substr(name, end - name);
    for (char& c : tag)
      if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    if (tag == "br" || tag == "p") no_tags += '\n';
    i = close + 1;
  }
  // Pass 2: entities (after the tags, so a decoded "<" stays literal text).
  static const std::pair<const char*, const char*> kEntities[] = {
      {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&apos;", "'"}, {"&nbsp;", " "},
  };
  std::string text;
  text.reserve(no_tags.size());
  for (size_t i = 0; i < no_tags.size();) {
    if (no_tags[i] != '&') {
      text += no_tags[i++];
      continue;
    }
    const size_t semi = no_tags.find(';', i + 1);
    bool done = false;
    if (semi != std::string::npos && semi - i <= 8) {
      const std::string ent = no_tags.substr(i, semi - i + 1);
      for (const auto& e : kEntities) {
        if (ent == e.first) {
          text += e.second;
          i = semi + 1;
          done = true;
          break;
        }
      }
    }
    if (!done) text += no_tags[i++];
  }
  // Inline marks: [text](url) -> text, **bold** -> bold, `code` -> code, *italic* -> italic.
  // An unmatched ** or ` is dropped (it is markup, not prose); an unmatched * is kept (it may be prose).
  // The link text goes through the same pass (a [`file`](url) keeps its backticks otherwise).
  std::function<std::string(const std::string&)> plain_inline = [&](const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
      if (s[i] == '[') {
        const size_t mid = s.find("](", i + 1);
        const size_t end = mid == std::string::npos ? mid : s.find(')', mid + 2);
        if (end != std::string::npos) {
          out += plain_inline(s.substr(i + 1, mid - i - 1));
          i = end + 1;
          continue;
        }
      }
      if (s.compare(i, 2, "**") == 0) {
        const size_t e = s.find("**", i + 2);
        if (e != std::string::npos) {
          out += s.substr(i + 2, e - i - 2);
          i = e + 2;
          continue;
        }
        i += 2;
        continue;
      }
      if (s[i] == '`') {
        const size_t e = s.find('`', i + 1);
        if (e != std::string::npos) {
          out += s.substr(i + 1, e - i - 1);
          i = e + 1;
          continue;
        }
        ++i;
        continue;
      }
      if (s[i] == '*') {
        const size_t e = s.find('*', i + 1);
        if (e != std::string::npos && e > i + 1 && s[i + 1] != ' ' && s[e - 1] != ' ') {
          out += s.substr(i + 1, e - i - 1);
          i = e + 1;
          continue;
        }
      }
      out += s[i++];
    }
    return out;
  };
  // Pass 3: one line at a time — quotes, callouts, rules, headings and tables become plain lines.
  std::string out;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    if (nl == std::string::npos) nl = text.size();
    std::string line = trim(text.substr(pos, nl - pos));
    pos = nl + 1;
    if (line.empty()) {
      out += '\n';
      continue;
    }
    if (line[0] == '>') {  // "> text" — the quote bar is gone, the words stay
      line = trim(line.substr(1));
      if (line.empty()) {
        out += '\n';
        continue;
      }
    }
    // A GitHub callout marker on its own line ("[!IMPORTANT]", "[!NOTE]"...): the line after it
    // carries the meaning, so the marker itself is dropped.
    if (line.size() >= 3 && line[0] == '[' && line[1] == '!' && line.back() == ']') continue;
    // A rule ("---", "***", "___") is a blank line, not a row of dashes.
    if (line.size() >= 3 && line.find_first_not_of("-*_") == std::string::npos) {
      out += '\n';
      continue;
    }
    if (line[0] == '#') {  // "# " / "## " ... — the words stay, the #'s go
      const size_t h = line.find_first_not_of('#');
      if (h != std::string::npos && line[h] == ' ') line = trim(line.substr(h + 1));
    }
    if (!line.empty() && line[0] == '|') {  // a table row: cells joined, separator rows dropped
      std::vector<std::string> cells;
      size_t c = 0;
      while (c < line.size()) {
        const size_t bar = line.find('|', c);
        const size_t end = bar == std::string::npos ? line.size() : bar;
        const std::string cell = trim(line.substr(c, end - c));
        if (!cell.empty()) cells.push_back(cell);
        if (bar == std::string::npos) break;
        c = bar + 1;
      }
      bool sep = !cells.empty();
      for (const auto& cell : cells) {
        if (cell.find_first_not_of(":-") != std::string::npos) {
          sep = false;
          break;
        }
      }
      if (sep || cells.empty()) continue;
      line.clear();
      for (size_t k = 0; k < cells.size(); ++k) {
        if (k) line += "  ";
        line += cells[k];
      }
    }
    out += plain_inline(line);
    out += '\n';
  }
  // At most one blank line between paragraphs, and none at either end.
  std::string clean;
  clean.reserve(out.size());
  int breaks = 0;
  for (char c : out) {
    if (c == '\n') {
      if (++breaks <= 2) clean += c;
    } else {
      breaks = 0;
      clean += c;
    }
  }
  const size_t first = clean.find_first_not_of('\n');
  if (first == std::string::npos) return std::string();
  const size_t last = clean.find_last_not_of('\n');
  return clean.substr(first, last - first + 1);
}

// Draws `md` at the cursor, wrapped at `wrap_w`, and leaves the cursor below it.
inline void RenderMarkdown(const std::string& md, float wrap_w, float dpi,
                           const std::function<void(const std::string&)>& open_link) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float lh = ImGui::GetTextLineHeight(), space = ImGui::CalcTextSize(" ").x;
  const ImU32 c_plain = ImGui::GetColorU32(ImGuiCol_Text), c_bold = IM_COL32(255, 255, 255, 255),
              c_code = IM_COL32(240, 178, 130, 255), c_link = IM_COL32(110, 178, 255, 255),
              c_quote = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  float y = 0;
  bool fence = false;
  size_t pos = 0;
  while (pos <= md.size()) {
    size_t nl = md.find('\n', pos);
    if (nl == std::string::npos) nl = md.size();
    std::string line = md.substr(pos, nl - pos);
    pos = nl + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();

    if (line.rfind("```", 0) == 0) {
      fence = !fence;
      continue;
    }
    if (fence) {
      dl->AddText(ImVec2(origin.x + 12 * dpi, origin.y + y), c_code, line.c_str());
      y += lh;
      continue;
    }
    if (line.find_first_not_of(" \t") == std::string::npos) {
      y += lh * 0.5f;
      continue;
    }
    if (line.rfind("---", 0) == 0 || line.rfind("***", 0) == 0) {
      dl->AddLine(ImVec2(origin.x, origin.y + y + lh * 0.5f), ImVec2(origin.x + wrap_w, origin.y + y + lh * 0.5f),
                  IM_COL32(120, 120, 120, 160));
      y += lh;
      continue;
    }

    float indent = 0;
    bool heading = false, quote = false;
    size_t first = line.find_first_not_of(' ');
    std::string body = line.substr(first);
    if (body.rfind("#", 0) == 0) {
      const size_t h = body.find_first_not_of('#');
      if (h != std::string::npos && body[h] == ' ') body = body.substr(h + 1), heading = true;
      if (heading) y += lh * 0.3f;
    } else if (body.rfind("- ", 0) == 0 || body.rfind("* ", 0) == 0) {
      indent = 16 * dpi + float(first) * 6 * dpi;
      dl->AddText(ImVec2(origin.x + indent - 12 * dpi, origin.y + y), c_plain, "-");
      body = body.substr(2);
    } else if (body.rfind("> ", 0) == 0) {
      indent = 14 * dpi, quote = true, body = body.substr(2);
      dl->AddLine(ImVec2(origin.x + 4 * dpi, origin.y + y), ImVec2(origin.x + 4 * dpi, origin.y + y + lh),
                  IM_COL32(150, 150, 150, 200), 2 * dpi);
    }

    float x = indent;
    std::vector<MdSpan> spans = MdInline(body);
    if (heading) {
      for (auto& sp : spans) sp.style = sp.style == 3 ? 3 : 1;
    }
    for (const MdSpan& sp : spans) {
      const ImU32 col = sp.style == 1 ? c_bold : sp.style == 2 ? c_code : sp.style == 3 ? c_link : quote ? c_quote : c_plain;
      size_t i = 0;
      const std::string& t = sp.text;
      while (i < t.size()) {
        const size_t sp_at = t.find(' ', i);
        const size_t end = sp_at == std::string::npos ? t.size() : sp_at;
        const std::string word = t.substr(i, end - i);
        i = end < t.size() ? end + 1 : end;
        const float w = ImGui::CalcTextSize(word.c_str()).x;
        if (x > indent && x + w > wrap_w) x = indent, y += lh;
        if (!word.empty()) {
          const ImVec2 at(origin.x + x, origin.y + y);
          dl->AddText(at, col, word.c_str());
          if (sp.style == 1) dl->AddText(ImVec2(at.x + 0.8f * dpi, at.y), col, word.c_str());
          if (sp.style == 3) {
            const ImVec2 a = at, b(at.x + w, at.y + lh);
            const bool over = ImGui::IsMouseHoveringRect(a, b) && ImGui::IsWindowHovered();
            if (over) dl->AddLine(ImVec2(a.x, b.y - 1), ImVec2(b.x, b.y - 1), col);
            if (over && ImGui::IsMouseClicked(0) && open_link) open_link(sp.url);
          }
          x += w;
        }
        if (sp_at != std::string::npos) x += space;  // a space only where the text had one (**bold**, stays tight)
      }
    }
    y += lh + (heading ? lh * 0.2f : 2 * dpi);
  }
  ImGui::Dummy(ImVec2(wrap_w, y));
}

}  // namespace launcher
