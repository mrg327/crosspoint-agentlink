#pragma once

#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Colophon.h"
#include "Deck.h"
#include "Kit.h"
#include "Tokens.h"

// Home (docs/agentlink/overhaul/HOME.md): the reader's first screen, shared by the agents and the
// book. From the top: a rail (the link, the battery), the agents' card (Blot, a count of the agents
// by state, plan usage, and the Deck's hero for the agent that matters most), the books' card (the
// book being read with its cover and progress) and a dock of marks (library, files, transfer,
// settings). With no agent to show the agents' card folds to its head and the books' card takes the
// room with the books read before. Built from the model in loop() (no renderer), laid out from
// Tokens only, drawn through a Canvas; the cover's bitmap is the activity's to draw.
namespace agentui {

constexpr int HOME_GAP = 12;
constexpr int HOME_HEAD_H = 108;       // Blot, the counts, usage
constexpr int HOME_HERO_BODY_H = 176;  // the Deck's short hero body (172) and a little air
constexpr int HOME_AGENTS_H = 2 * W_RULE + HOME_HEAD_H + HERO_HEAD_H + HOME_HERO_BODY_H;
constexpr int HOME_AGENTS_FOLDED_H = 2 * W_RULE + HOME_HEAD_H;
constexpr int HOME_BOOK_H = 268;  // the book being read: cover, title, progress
constexpr int HOME_COVER_W = 150;
constexpr int HOME_COVER_H = 226;  // the Lyra theme's thumbnail height, so its cached covers serve
constexpr int HOME_RECENTS = 3;    // books read before, shown while the agents' card is folded
constexpr int HOME_RECENT_H = SPINE_H;
constexpr int HOME_DOCK_H = BAR_H;
constexpr int HOME_DOCK_MAX = 5;
constexpr int HOME_TALLIES = 4;  // needs you, working, done, failed
// On the X4 Pro: 56 + 12 + 348 + 12 + 268 + 12 + 80 = 788.

enum class HomeLink : uint8_t {
  Off,    // Bluetooth is switched off and no USB host is on the cable
  Never,  // no PC yet
  Live,
  Lost,  // the last agents stay; nothing of theirs opens but the Deck
};

// What a dock mark opens.
enum class HomeDock : uint8_t { Library, Files, Plugins, Catalog, Transfer, Settings };

struct HomeBook {
  int8_t progress = -1;  // percent read; -1 = not known
  char title[81] = {};
  char author[41] = {};
};

// The books Home shows, from the activity: the one being read first.
struct HomeShelf {
  uint8_t count = 0;
  bool cover = false;  // the first book has a cover bitmap (the activity draws it into HomeLayout::cover)
  HomeBook books[1 + HOME_RECENTS];
};

struct HomeView {
  HomeLink link = HomeLink::Never;
  LinkMark linkMark = LinkMark::None;
  Mood mood = Mood::Asleep;
  bool blot = false;  // Blot shows the mood (FUN.md); off: the state's own mark
  int8_t battery = -1;
  bool hasHero = false;
  bool heroWaits = false;  // the hero has a request waiting: the card's frame says so
  uint8_t tallies[HOME_TALLIES] = {};
  uint8_t waitCount = 0;
  uint8_t ridCount = 0;
  int8_t dockSel = -1;  // the dock mark the front keys chose; -1 none
  uint8_t dockCount = 0;
  HomeDock dock[HOME_DOCK_MAX] = {};
  uint32_t rids[agentlink::MAX_ATTENTIONS] = {};
  char host[17] = {};
  HeroView hero;
  UsageRow usage[2];
  char usageFigure[2][6] = {};
  HomeShelf shelf;
  // Words from the activity.
  const char* searching = nullptr;  // "Waiting for the PC"
  const char* noBook = nullptr;     // "No open book"
  const char* windowLabel[2] = {};
  // Last, and read by no hash: Blot's stage and touches, set by the activity before each paint.
  PetTouch pet;
};

struct HomeInputs {
  DeckInputs deck;        // the link, the clocks, the battery, usage, Blot, the words
  bool radioOff = false;  // Bluetooth is switched off and no USB host is there
  const HomeShelf* shelf = nullptr;
  HomeDock dock[HOME_DOCK_MAX] = {};
  uint8_t dockCount = 0;
  int8_t dockSel = -1;
  const char* noBook = nullptr;
};

// What to show, from the model (null while not linked: the agents shown last stay, marked Lost; with
// none, or with the radio off, the card folds). Pure: no renderer, no metrics.
void buildHomeView(const agentlink::Model* model, const HomeInputs& in, HomeView& out);

struct HomeLayout {
  RailLayout rail;
  Box agents;    // the agents' card; opens the Deck
  Box head;      // Blot, the counts, usage
  Box blot;      // BLOT x BLOT
  Box status;    // the counts, or what the link waits for
  Box open;      // the mark that says the card opens
  Box usage[2];  // the 5 h window and the week
  Box hero;      // the agent that matters most; opens it. Empty while folded
  Box heroHead;
  Box heroBody;
  Box book;                   // the books' card
  Box current;                // the book being read, or the empty shelf; opens the book, or the library
  Box cover;                  // HOME_COVER_W x HOME_COVER_H
  Box title;                  // the title and the author
  Box progress;               // the bar and its figure
  Box recents[HOME_RECENTS];  // books read before; each opens its book
  uint8_t recentCount = 0;
  Box dock;
  Box dockCells[HOME_DOCK_MAX];
  uint8_t dockCount = 0;
  bool folded = false;     // no agent to show: the card is its head only
  bool heroOpens = false;  // the hero opens its agent (Live); otherwise its zone opens the Deck too
};

void layoutHome(const Box& area, const HomeView& view, HomeLayout& out);
void drawHome(Canvas& canvas, const HomeLayout& layout, const HomeView& view);
// A book without a cover bitmap: a frame and the book mark (drawHome draws it when shelf.cover is
// false; the activity when a cover's file does not open).
void drawHomeCoverBlank(Canvas& canvas, const Box& cover);

// What a tap at (x, y) opens. `index`: the recent book or the dock mark.
enum class HomeHit : uint8_t { None, Deck, Hero, Book, Recent, Dock, Legend };
HomeHit hitHome(const HomeLayout& layout, int x, int y, int* index = nullptr);

// What the repaint gate compares. Urgent, stricter than the Deck's: which requests wait, the hero
// when it waits, whether there is an agent to show at all (the card folds), and the link lost under
// agents that are shown. The link coming or going with nothing to show, the other agents, states,
// ages, counts, usage and Blot's mood ride along. Neither reads `pet`.
uint32_t urgentHash(const HomeView& view);
uint32_t allHash(const HomeView& view);

// Two views and a layout within 4 KB.
static_assert(2 * sizeof(HomeView) + sizeof(HomeLayout) <= 4096, "Home's views and layout fit 4 KB");

}  // namespace agentui
