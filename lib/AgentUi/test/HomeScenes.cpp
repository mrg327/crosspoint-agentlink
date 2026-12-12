#include "HomeScenes.h"

#include <cstring>

#include "Scenes.h"

namespace scenes {

namespace {

void book(agentui::HomeShelf& shelf, const char* title, const char* author, const int progress) {
  agentui::HomeBook& b = shelf.books[shelf.count++];
  agentlink::copyText(b.title, sizeof(b.title), title, strlen(title));
  agentlink::copyText(b.author, sizeof(b.author), author, strlen(author));
  b.progress = static_cast<int8_t>(progress);
}

void fourBooks(agentui::HomeShelf& shelf) {
  book(shelf, "Moby-Dick; or, The Whale", "Herman Melville", 42);
  book(shelf, "Middlemarch", "George Eliot", 8);
  book(shelf, "Walden", "Henry David Thoreau", 100);
  book(shelf, "The Odyssey", "Homer", -1);
  shelf.cover = true;
}

// Where the reader paints the book's cover bitmap: a drawn cover, so the picture shows the weight.
void standInCover(RecordCanvas& c, const agentui::Box& b) {
  using agentui::Box;
  c.frame(b, 2, true);
  c.roundFill(Box{b.x + b.w - 58, b.y + 22, 36, 36}, 18, true);
  for (int i = 0; i < 5; ++i) {
    const int y = b.y + 118 + i * 14;
    c.line(b.x + 12, y, b.x + b.w - 12, y - 6 + (i % 2) * 12, 2, true);
  }
  c.fill(Box{b.x + 12, b.y + b.h - 34, b.w - 24, 4}, true);
  const char* t = "MOBY-DICK";
  c.text(agentui::Font::FineBold, b.x + 12, b.y + 74, t, strlen(t), true);
}

}  // namespace

std::vector<std::string> homeSceneNames() {
  return {"home-request", "home-question", "home-working", "home-done",  "home-failed",
          "home-quiet",   "home-unpaired", "home-nopc",    "home-btoff", "home-lost",
          "home-nobook",  "home-first",    "home-plain",   "home-keys",  "home-many"};
}

std::unique_ptr<HomeScene> makeHomeScene(const std::string& name) {
  struct From {
    const char* home;
    const char* deck;
  };
  static const From from[] = {
      {"home-request", "deck-request"}, {"home-question", "deck-question"}, {"home-working", "deck-working"},
      {"home-done", "deck-done-tall"},  {"home-failed", "deck-error"},      {"home-quiet", "deck-blot"},
      {"home-unpaired", "deck-never"},  {"home-nopc", "deck-never"},        {"home-btoff", "deck-never"},
      {"home-lost", "deck-request"},    {"home-nobook", "deck-working"},    {"home-first", "deck-never"},
      {"home-plain", "deck-request"},   {"home-keys", "deck-working"},      {"home-many", "deck-12"},
  };
  const char* deck = nullptr;
  for (const From& f : from) {
    if (name == f.home) deck = f.deck;
  }
  if (!deck) return nullptr;
  auto sc = std::make_unique<HomeScene>();
  sc->name = name;
  sc->deck = makeDeckScene(deck);
  if (!sc->deck) return nullptr;
  sc->in.deck = sc->deck->in;
  sc->in.deck.blot = name != "home-plain";  // the fun ships on
  sc->in.paired = name == "home-nopc";      // a PC known and not there; the others never paired
  sc->in.pair = "Pair with a PC";
  sc->in.radioOffWord = "Bluetooth is off";
  sc->in.noBook = "No open book";
  sc->in.dock[0] = agentui::HomeDock::Library;
  sc->in.dock[1] = agentui::HomeDock::Files;
  sc->in.dock[2] = agentui::HomeDock::Transfer;
  sc->in.dock[3] = agentui::HomeDock::Settings;
  sc->in.dockCount = 4;
  if (name == "home-keys") {
    // A board with front keys, the plugins switched on: five glyphs, the second chosen.
    sc->in.dock[2] = agentui::HomeDock::Plugins;
    sc->in.dock[3] = agentui::HomeDock::Transfer;
    sc->in.dock[4] = agentui::HomeDock::Settings;
    sc->in.dockCount = 5;
    sc->in.dockSel = 1;
  }
  if (name != "home-nobook" && name != "home-first") fourBooks(sc->shelf);
  if (name == "home-question") sc->shelf.cover = false;  // a book without a cover
  sc->in.radioOff = name == "home-btoff";
  sc->lost = name == "home-lost";
  return sc;
}

void drawHomeScene(const HomeScene& sc, RecordCanvas& canvas, agentui::HomeView* viewOut,
                   agentui::HomeLayout* layoutOut) {
  agentui::HomeInputs in = sc.in;
  in.shelf = &sc.shelf;
  agentui::HomeView view;
  agentui::buildHomeView(in.deck.linked ? &sc.deck->model : nullptr, in, view);
  if (sc.lost) {
    in.deck.linked = false;
    agentui::buildHomeView(nullptr, in, view);
  }
  agentui::HomeLayout layout;
  agentui::layoutHome(X4PRO_AREA, view, layout);
  agentui::drawHome(canvas, layout, view);
  if (view.shelf.count > 0 && view.shelf.cover) standInCover(canvas, layout.cover);
  if (viewOut) *viewOut = view;
  if (layoutOut) *layoutOut = layout;
}

}  // namespace scenes
