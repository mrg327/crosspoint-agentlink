#include "ReviewScenes.h"

#include <AgentUi/Kinds.h>

#include <cstdio>
#include <cstring>

#include "Scenes.h"

using agentui::ReviewActions;
using agentui::ReviewButton;
using agentui::ReviewKind;
using agentui::ReviewState;

namespace scenes {

const char* const REVIEW_DIFF =
    "src/net/retry.rs\n"
    "@ 41\n"
    " impl Retry {\n"
    "     fn next_delay(&self) -> Duration {\n"
    "-        Duration::from_secs(1)\n"
    "+        let step = self.tries.min(5);\n"
    "+        Duration::from_secs(1 << step)\n"
    "     }\n"
    "~ 9\n"
    "@ 58\n"
    "     pub fn give_up(&self) -> bool {\n"
    "-        self.tries > 3\n"
    "+        self.tries >= MAX_TRIES\n"
    "     }\n"
    " \n"
    "+    /// Clears the count after a call that went through, so the next failure starts again at one second.\n"
    "+    pub fn reset(&mut self) {\n"
    "+        self.tries = 0;\n"
    "+    }\n"
    " }\n"
    "@ 112\n"
    " #[cfg(test)]\n"
    " mod tests {\n"
    "     use super::*;\n"
    " \n"
    "+    #[test]\n"
    "+    fn backs_off() {\n"
    "+        let mut r = Retry::new();\n"
    "+        assert_eq!(r.next_delay().as_secs(), 1);\n"
    "+        r.tries = 3;\n"
    "+        assert_eq!(r.next_delay().as_secs(), 8);\n"
    "+    }\n"
    "+\n"
    "+    #[test]\n"
    "+    fn gives_up_at_the_limit() {\n"
    "+        let mut r = Retry::new();\n"
    "+        r.tries = MAX_TRIES;\n"
    "+        assert!(r.give_up());\n"
    "+    }\n"
    " }\n";

const char* const REVIEW_PLAN =
    "Move the session store to SQLite\n"
    "\n"
    "1. Add a migrations folder and the first schema: sessions, tokens.\n"
    "2. Replace the JSON file store behind the same trait.\n"
    "3. Run the old tests against both stores.\n"
    "4. Remove the JSON store once they pass.\n"
    "\n"
    "Not in this change: the cache, the admin page.\n";

const char* const REVIEW_COMMAND =
    "cargo build --release --locked --target x86_64-unknown-linux-gnu && "
    "RUST_LOG=agentlink=debug ./target/x86_64-unknown-linux-gnu/release/agentlinkd --trace /tmp/trace.jsonl "
    "--answer-window 120 --config ~/.agentlink/config.toml 2>&1 | tee build/run.log | grep -E 'welcome|review|error'";

const char* const REVIEW_MESSAGE =
    "I moved the retry logic into its own module and gave it a cap of five doublings, so the longest wait is "
    "32 seconds. The old constant RETRY_SECS is still there because the worker in src/jobs/sync.rs reads it "
    "directly; changing that is a separate edit.\n"
    "\n"
    "The tests pass: 41 in the crate, two of them new (backs_off and gives_up_at_the_limit). I did not touch "
    "the integration suite, which needs the staging database.\n"
    "\n"
    "Shall I remove the old constant too, and point the worker at Retry instead?";

namespace {

void put(char* dst, const size_t cap, const char* src) { snprintf(dst, cap, "%s", src); }

void request(ReviewScene& s, const char* name, const uint32_t leftS) {
  s.view.request = true;
  s.view.actions = ReviewActions::Answer;
  s.view.leftS = leftS;
  put(s.view.name, sizeof(s.view.name), name);
}

}  // namespace

std::vector<std::string> reviewSceneNames() {
  return {"review-diff-1",  "review-diff-last", "review-plan",    "review-text", "review-message-last",
          "review-cleared", "review-loading",   "review-refused", "review-lost", "review-hint"};
}

std::unique_ptr<ReviewScene> makeReviewScene(const std::string& name) {
  auto s = std::make_unique<ReviewScene>();
  s->name = name;
  s->view.battery = 3;
  s->view.state = ReviewState::Ready;
  s->view.clearedText = "Answered on the PC";
  s->view.keysWord = "Type";
  s->view.pcWord = "On PC";
  const auto diff = [&](const uint32_t leftS) {
    request(*s, "webapp", leftS);
    s->view.kind = ReviewKind::Diff;
    s->view.hasCounts = true;
    s->view.addN = 19;
    s->view.delN = 2;
    agentui::setReviewText(*s->body, ReviewKind::Diff, REVIEW_DIFF, strlen(REVIEW_DIFF));
  };
  if (name == "review-diff-1") {
    diff(31);
  } else if (name == "review-diff-last") {
    diff(12);
    s->page = -1;
  } else if (name == "review-refused") {
    diff(12);
    s->page = -1;
    s->view.refused = ReviewButton::Allow;
    put(s->view.reason, sizeof(s->view.reason), "hold too short");
  } else if (name == "review-lost") {
    diff(12);
    s->page = -1;
    s->view.lost = true;
  } else if (name == "review-hint") {
    diff(12);
    s->page = -1;
    s->view.holdHint = true;
    s->view.holdText = "Hold to confirm";
  } else if (name == "review-cleared") {
    diff(0);
    s->page = -1;
    s->view.cleared = true;
  } else if (name == "review-loading") {
    diff(44);
    s->view.state = ReviewState::Loading;
  } else if (name == "review-plan") {
    request(*s, "api", 44);
    s->view.kind = ReviewKind::Plan;
    agentui::setReviewText(*s->body, ReviewKind::Plan, REVIEW_PLAN, strlen(REVIEW_PLAN));
  } else if (name == "review-text") {
    request(*s, "infra", 52);
    s->view.kind = ReviewKind::Command;
    s->view.tool = agentui::KIND_SHELL;
    s->page = -1;
    agentui::setReviewText(*s->body, ReviewKind::Command, REVIEW_COMMAND, strlen(REVIEW_COMMAND));
  } else if (name == "review-message-last") {
    put(s->view.name, sizeof(s->view.name), "infra");
    s->view.kind = ReviewKind::Message;
    s->view.actions = ReviewActions::Message;
    s->view.keys = true;
    s->page = -1;
    agentui::setReviewText(*s->body, ReviewKind::Message, REVIEW_MESSAGE, strlen(REVIEW_MESSAGE));
  } else {
    return nullptr;
  }
  return s;
}

void drawReviewScene(ReviewScene& scene, RecordCanvas& canvas, agentui::ReviewLayout* layoutOut) {
  agentui::ReviewLayout layout;
  agentui::layoutReview(X4PRO_AREA, scene.view, layout);
  if (scene.view.state == ReviewState::Ready) {
    agentui::indexReview(canvas, layout.text.w, *scene.body);
    scene.view.body = scene.body.get();
    scene.view.pages =
        static_cast<uint16_t>(agentui::reviewPages(agentui::reviewLines(*scene.body), layout.perPage, layout.perLast));
  }
  scene.view.page = static_cast<uint16_t>(scene.page < 0 ? scene.view.pages - 1 : scene.page);
  agentui::drawReview(canvas, layout, scene.view);
  if (layoutOut) *layoutOut = layout;
}

}  // namespace scenes
