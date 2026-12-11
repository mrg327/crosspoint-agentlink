#include <AgentUi/Text.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>

#include "RecordCanvas.h"

using namespace agentui;

namespace {

bool validUtf8(const std::string& s) {
  for (size_t i = 0; i < s.size();) {
    const auto c = static_cast<unsigned char>(s[i]);
    size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (n == 0 || i + n > s.size()) return false;
    for (size_t k = 1; k < n; ++k) {
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
    }
    i += n;
  }
  return true;
}

std::string fit(const RecordCanvas& c, const char* text, int width, Cut cut, size_t cap = 64, Font font = Font::Label) {
  char buf[128];
  const size_t n = fitText(c, font, text, strlen(text), width, cut, buf, cap);
  EXPECT_EQ(n, strlen(buf));
  return std::string(buf, n);
}

}  // namespace

TEST(FitText, KeepsTextThatFits) {
  RecordCanvas c;
  EXPECT_EQ(fit(c, "webapp", 400, Cut::End), "webapp");
  EXPECT_EQ(fit(c, "", 400, Cut::End), "");
}

TEST(FitText, CutsAtEachEnd) {
  RecordCanvas c;
  const char* name = "crosspoint-agentlink";
  const int w = c.textWidth(Font::Label, name, strlen(name)) * 2 / 3;
  const std::string end = fit(c, name, w, Cut::End);
  const std::string mid = fit(c, name, w, Cut::Middle);
  const std::string start = fit(c, "src/link/very/deep/Model.cpp", w, Cut::Start);
  EXPECT_EQ(end.rfind("cross", 0), 0u);
  EXPECT_EQ(end.substr(end.size() - 3), ELLIPSIS);
  EXPECT_EQ(mid.rfind("cross", 0), 0u);
  EXPECT_NE(mid.find(ELLIPSIS), std::string::npos);
  EXPECT_EQ(mid.substr(mid.size() - 4), "link");
  EXPECT_EQ(start.rfind(ELLIPSIS, 0), 0u);
  EXPECT_EQ(start.substr(start.size() - 9), "Model.cpp");
}

TEST(FitText, NeverWiderThanAskedNorSplitsACharacter) {
  RecordCanvas c;
  const char* samples[] = {"naïve café über straße", "日本語のテキストです", "a…b…c…d…e…f…g",
                           "crosspoint-agentlink-reader-firmware", "x"};
  for (const char* s : samples) {
    for (const Cut cut : {Cut::End, Cut::Middle, Cut::Start}) {
      for (int w = 0; w <= 300; w += 7) {
        for (const size_t cap : {size_t{4}, size_t{9}, size_t{64}}) {
          const std::string out = fit(c, s, w, cut, cap);
          EXPECT_LE(c.textWidth(Font::Label, out.data(), out.size()), w) << s << " w=" << w;
          EXPECT_LT(out.size(), cap);
          EXPECT_TRUE(validUtf8(out)) << s << " w=" << w;
        }
      }
    }
  }
}

TEST(FitText, EmptyWhenNotEvenTheEllipsisFits) {
  RecordCanvas c;
  EXPECT_EQ(fit(c, "crosspoint", 5, Cut::End), "");
  char one[1];
  EXPECT_EQ(fitText(c, Font::Label, "abc", 3, 100, Cut::End, one, 1), 0u);
  EXPECT_EQ(one[0], '\0');
}

TEST(FitText, CutsToTheBuffer) {
  RecordCanvas c;
  // Fits by width, not by bytes: cut so the ellipsis and the NUL fit in 8 bytes.
  const std::string out = fit(c, "abcdefghijkl", 1000, Cut::End, 8);
  EXPECT_EQ(out, std::string("abcd") + ELLIPSIS);
}

namespace {

std::string span(const char* text, const LineSpan& s) { return std::string(text + s.off, s.len); }

}  // namespace

TEST(WrapText, ProseKeepsBlankLinesAndBreaksAtWords) {
  RecordCanvas c;
  const char* text = "The quick brown fox jumps over the lazy dog\n\nSecond paragraph.\n";
  LineSpan spans[16];
  const int width = c.textWidth(Font::Read, "The quick brown fox", 19);
  const WrapResult r = wrapText(c, Font::Read, text, strlen(text), width, Wrap::Prose, spans, 16);
  ASSERT_FALSE(r.truncated);
  ASSERT_EQ(r.count, 5u);
  EXPECT_EQ(span(text, spans[0]), "The quick brown fox");
  EXPECT_EQ(span(text, spans[1]), "jumps over the lazy");
  EXPECT_EQ(spans[1].kind, LINE_CONT);
  EXPECT_EQ(span(text, spans[2]), "dog");
  EXPECT_EQ(spans[3].len, 0u);
  EXPECT_EQ(spans[3].kind, LINE_FIRST);
  EXPECT_EQ(span(text, spans[4]), "Second paragraph.");
  for (size_t i = 0; i < r.count; ++i) {
    EXPECT_LE(c.textWidth(Font::Read, text + spans[i].off, spans[i].len), width);
    EXPECT_EQ(spans[i].indent, 0);
  }
}

TEST(WrapText, BreaksAWordWiderThanTheLine) {
  RecordCanvas c;
  const char* text = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  LineSpan spans[16];
  const int width = c.textWidth(Font::Read, "aaaaaaa", 7);
  const WrapResult r = wrapText(c, Font::Read, text, strlen(text), width, Wrap::Prose, spans, 16);
  ASSERT_EQ(r.count, 5u);
  size_t total = 0;
  for (size_t i = 0; i < r.count; ++i) {
    EXPECT_LE(c.textWidth(Font::Read, text + spans[i].off, spans[i].len), width);
    total += spans[i].len;
  }
  EXPECT_EQ(total, strlen(text));
}

TEST(WrapText, CodeHangsContinuationsAndKeepsEveryByte) {
  RecordCanvas c;
  const char* text = "    cargo test --workspace --all-features -- --nocapture --test-threads=1\nok";
  LineSpan spans[16];
  const int width = 240;
  const WrapResult r = wrapText(c, Font::Fine, text, strlen(text), width, Wrap::Code, spans, 16, 16);
  ASSERT_GE(r.count, 3u);
  const int lead = c.textWidth(Font::Fine, "    ", 4);
  size_t bytes = 0;
  for (size_t i = 0; i + 1 < r.count; ++i) {
    bytes += spans[i].len;
    EXPECT_EQ(spans[i].kind, i == 0 ? LINE_FIRST : LINE_CONT);
    EXPECT_EQ(spans[i].indent, i == 0 ? 0 : lead + 16);
    EXPECT_LE(spans[i].indent + c.textWidth(Font::Fine, text + spans[i].off, spans[i].len), width);
  }
  EXPECT_EQ(bytes, strlen(text) - 3);  // all of the first line, without "\nok"
  EXPECT_EQ(span(text, spans[r.count - 1]), "ok");
  EXPECT_EQ(spans[r.count - 1].kind, LINE_FIRST);
}

TEST(WrapText, StopsAtTheSpanCap) {
  RecordCanvas c;
  const char* text = "one\ntwo\nthree\nfour\nfive";
  LineSpan spans[3];
  const WrapResult r = wrapText(c, Font::Read, text, strlen(text), 400, Wrap::Prose, spans, 3);
  EXPECT_EQ(r.count, 3u);
  EXPECT_TRUE(r.truncated);
  EXPECT_EQ(span(text, spans[2]), "three");
  LineSpan exact[5];
  const WrapResult full = wrapText(c, Font::Read, text, strlen(text), 400, Wrap::Prose, exact, 5);
  EXPECT_EQ(full.count, 5u);
  EXPECT_FALSE(full.truncated);
}

TEST(WrapText, NeverSplitsACharacter) {
  RecordCanvas c;
  const char* text = "日本語のテキストですとても長い行が続きます";
  LineSpan spans[32];
  const WrapResult r = wrapText(c, Font::Read, text, strlen(text), 60, Wrap::Prose, spans, 32);
  for (size_t i = 0; i < r.count; ++i) {
    EXPECT_TRUE(validUtf8(span(text, spans[i])));
  }
}

TEST(CutAtWord, KeepsATextThatFits) {
  char out[16];
  EXPECT_EQ(cutAtWord("Fast build", out, sizeof(out)), 10u);
  EXPECT_STREQ(out, "Fast build");
}

TEST(CutAtWord, CutsAfterTheLastWholeWord) {
  char out[16];
  cutAtWord("Component library, shared", out, sizeof(out));
  EXPECT_STREQ(out, "Component\xE2\x80\xA6");
  cutAtWord("Use the beta channel", out, sizeof(out));
  EXPECT_STREQ(out, "Use the beta\xE2\x80\xA6");
}

TEST(CutAtWord, CutsMidWordOnlyWhenTheFirstWordIsTooLong) {
  char out[8];
  cutAtWord("Supercalifragilistic", out, sizeof(out));
  EXPECT_STREQ(out, "Supe\xE2\x80\xA6");
  cutAtWord("日本語のテキスト", out, sizeof(out));
  EXPECT_STREQ(out, "日\xE2\x80\xA6");
}

TEST(CutAtWord, KeepsNothingWithoutRoomForTheEllipsis) {
  char out[1];
  EXPECT_EQ(cutAtWord("Anything", out, sizeof(out)), 0u);
  EXPECT_STREQ(out, "");
}
