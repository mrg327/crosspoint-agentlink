#pragma once

#include <AgentLink/Model.h>

#include <cstddef>
#include <cstdint>

#include "Box.h"
#include "Canvas.h"
#include "Colophon.h"
#include "Deck.h"
#include "Kinds.h"
#include "Parts.h"
#include "Tokens.h"

// Home (docs/agentlink/overhaul/HOME.md, REFINE.md 6.1): the reader's first screen, a glance. Does
// anything need me, and my book. Zones of fixed size, y from the top of the screen area:
//
//   head      0 to  56  the link glyph; the Legend glyph and the battery
//   agents   64 to 248  Blot with his state mark, the lead agent's name, its kind glyph and title on
//                       at most two lines, the other agents as pips
//   rule    256
//   book    272 to 498  the cover, the title, the author, how far as one gauge
//   rule    506
//   recent  514 to 682  three books read before, one line each
//   dock    716 to 788  unframed glyphs in 72 px cells
//
// Nothing folds: a zone keeps its box whatever is in it. Built from the model in loop() (no
// renderer), laid out from the v2 tokens and parts only, drawn through a Canvas; the cover's bitmap
// is the activity's to draw. Nothing on Home answers a request.
namespace agentui {

// The zones' tops and heights, from the area's top (REFINE.md 6.1).
constexpr int HOME_AGENTS_Y = 64;
constexpr int HOME_AGENTS_H = 184;
constexpr int HOME_RULE1_Y = 256;
constexpr int HOME_BOOK_Y = 272;
constexpr int HOME_BOOK_H = 226;
constexpr int HOME_RULE2_Y = 506;
constexpr int HOME_RECENT_Y = 514;
constexpr int HOME_RECENT_H = v2::ROW1_H;  // one line a book
constexpr int HOME_RECENTS = 3;            // books read before
// Inside the agents zone, from the area's top.
constexpr int HOME_PET_Y = 72;
constexpr int HOME_NAME_Y = 72;
constexpr int HOME_TITLE_Y = 112;
constexpr int HOME_TITLE_LINES = 2;
constexpr int HOME_PIPS_Y = 192;
constexpr int HOME_LEAD_H = 120;  // the name and the title: 64 to 184, the lead's tap box
constexpr int HOME_COVER_W = 150;
constexpr int HOME_COVER_H = 226;  // the Lyra theme's thumbnail height, so its cached covers serve
constexpr int HOME_DOCK_MAX = v2::DOCK_MAX;
constexpr int HOME_PIPS_MAX = static_cast<int>(agentlink::MAX_SESSIONS);
constexpr uint8_t HOME_NO_KIND = 0xFF;  // the lead's line has no kind glyph

enum class HomeLink : uint8_t {
  Off,     // Bluetooth is switched off and no USB host is on the cable
  Never,   // never paired: no PC known
  Absent,  // a PC is known and not there
  Live,
  Lost,  // the last content stays, under the lost band; the agents open only the Deck
};

// What a dock glyph opens.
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

// The agent the Deck leads with: what Home says of it.
struct HomeLead {
  uint32_t sid = 0;
  uint32_t rid = 0;  // its waiting request; 0 none
  State state = State::Idle;
  uint8_t kind = HOME_NO_KIND;  // the request's kind (a question: KIND_ASK), a job's run
  char name[33] = {};
  char title[121] = {};  // the request's title or question, the turn's summary, the last message
};

struct HomeView {
  HomeLink link = HomeLink::Never;
  LinkMark linkMark = LinkMark::None;
  Mood mood = Mood::Asleep;
  bool blot = false;  // Blot shows the mood (FUN.md); off: the lead's 48 px state glyph
  int8_t battery = -1;
  bool hasLead = false;
  uint8_t pipCount = 0;  // the other live agents, in the Deck's order
  int8_t dockSel = -1;   // the dock glyph the front keys chose; -1 none
  uint8_t dockCount = 0;
  HomeDock dock[HOME_DOCK_MAX] = {};
  State pips[HOME_PIPS_MAX] = {};
  HomeLead lead;
  HomeShelf shelf;
  // Words from the activity.
  const char* searching = nullptr;  // "Waiting for the PC"
  const char* pair = nullptr;       // "Pair with a PC"
  const char* radioOff = nullptr;   // "Bluetooth is off"
  const char* noBook = nullptr;     // "No open book"
  // Last, and read by no hash: Blot's stage and touches, set by the activity before each paint.
  PetTouch pet;
};

struct HomeInputs {
  DeckInputs deck;        // the link, the clocks, the battery, Blot, privacy, the words
  bool radioOff = false;  // Bluetooth is switched off and no USB host is there
  bool paired = false;    // a PC is known (a bond, or a link since boot)
  const HomeShelf* shelf = nullptr;
  HomeDock dock[HOME_DOCK_MAX] = {};
  uint8_t dockCount = 0;
  int8_t dockSel = -1;
  const char* pair = nullptr;
  const char* radioOffWord = nullptr;
  const char* noBook = nullptr;
};

// What to show, from the model (null while not linked: the content shown last stays, marked Lost;
// with no agent shown, the empty state of the link). Pure: no renderer, no metrics.
void buildHomeView(const agentlink::Model* model, const HomeInputs& in, HomeView& out);

struct HomeLayout {
  v2::HeadLayout head;  // the link glyph; one mark, the Legend; the battery
  Box band;             // the lost band under the head
  Box agents;           // the agents zone
  Box pet;              // v2::PET square at the zone's left
  Box petHit;           // the pet's column, the zone's height: opens the Deck
  Box lead;             // the name and the title: opens the lead (or the Deck)
  Box name;
  Box title[HOME_TITLE_LINES];
  Box pipsHit;  // the pips' line, to the zone's foot: opens the Deck
  Box pips;
  Box rules[2];
  Box book;  // the book zone: opens the book, or the library
  Box cover;
  Box bookTitle;  // two Read lines
  Box author;
  Box gauge;   // the zone's last line
  Box recent;  // the recent zone
  Box recents[HOME_RECENTS];
  uint8_t recentCount = 0;  // rows that hold a book
  v2::DockLayout dock;
  bool leadOpens = false;  // the lead waits or works on a live link: its box opens Focus
};

// Every zone has the same box in every state; the view only says which rows hold a book and whether
// the lead opens.
void layoutHome(const Box& area, const HomeView& view, HomeLayout& out);
void drawHome(Canvas& canvas, const HomeLayout& layout, const HomeView& view);
// A book without a cover bitmap: a frame and the open book (drawHome draws it when shelf.cover is
// false; the activity when a cover's file does not open).
void drawHomeCoverBlank(Canvas& canvas, const Box& cover);

// What a tap at (x, y) opens. `index`: the recent book or the dock glyph.
enum class HomeHit : uint8_t { None, Deck, Lead, Book, Recent, Dock, Legend };
HomeHit hitHome(const HomeLayout& layout, int x, int y, int* index = nullptr);

// What the repaint gate compares. Urgent: the link's state, the lead's identity, state, request and
// title, and the pips. Cosmetic (allHash): the rest, the book's progress among it. Neither reads `pet`.
uint32_t urgentHash(const HomeView& view);
uint32_t allHash(const HomeView& view);

// Two views and a layout within 4 KB.
static_assert(2 * sizeof(HomeView) + sizeof(HomeLayout) <= 4096, "Home's views and layout fit 4 KB");

}  // namespace agentui
