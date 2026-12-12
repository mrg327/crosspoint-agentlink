#if defined(CROSSPOINT_AGENTLINK)
#include "AgentHomeActivity.h"

#include <Arduino.h>
#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <cstring>
#include <utility>

#include "AgentCanvas.h"
#include "AgentDetailActivity.h"
#include "AgentLegendActivity.h"
#include "AgentsActivity.h"
#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "RecentBooksStore.h"
#include "agentlink/AgentDay.h"
#include "agentlink/AgentLinkService.h"
#include "components/UITheme.h"
#include "util/BookProgress.h"

namespace {

agentui::Box toUi(const agentscreens::Box& b) { return agentui::Box{b.x, b.y, b.w, b.h}; }

// The link as the screens show it: lost only after it has been down a while (audit P1-4).
bool linkLive(const agentlink::Link* link) { return link && !agentscreens::linkLost(); }

void put(char* dst, const size_t cap, const std::string& src) {
  agentlink::copyText(dst, cap, src.c_str(), src.size());
}

// A book without a title in its record: its file name.
std::string fileName(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

}  // namespace

AgentHomeActivity::AgentHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     const bool cleanInitialRefresh)
    : Activity("Home", renderer, mappedInput), cleanInitialRefresh(cleanInitialRefresh) {}

void AgentHomeActivity::onEnter() {
  Activity::onEnter();
  loadShelf();
  // A wake from sleep (or a caller that asks): the first paint clears what the panel held.
  if (cleanInitialRefresh) agentscreens::cleanNext();
  show();
}

void AgentHomeActivity::onExit() {
  agentscreens::leaving(renderer);  // a Home left up for long: the next screen opens clean
  Activity::onExit();
}

void AgentHomeActivity::loadShelf() {
  shelf = agentui::HomeShelf{};
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (shelf.count >= 1 + agentui::HOME_RECENTS) break;
    if (RecentBooksStore::isMissing(book)) continue;
    agentui::HomeBook& b = shelf.books[shelf.count];
    put(b.title, sizeof(b.title), book.title.empty() ? fileName(book.path) : book.title);
    put(b.author, sizeof(b.author), book.author);
    b.progress = static_cast<int8_t>(std::clamp(loadBookProgress(book.path), -1, 100));
    paths[shelf.count] = book.path;
    if (shelf.count == 0) coverTemplate = book.coverBmpPath;
    ++shelf.count;
  }
  shelf.cover = shelf.count > 0 && !coverTemplate.empty();

  // The dock, in the classic Home's order; its middle mark as there: the plugins while their system
  // is on, else the catalog when a server is set up.
  dockCount = 0;
  dock[dockCount++] = agentui::HomeDock::Library;
  dock[dockCount++] = agentui::HomeDock::Files;
  if (SETTINGS.pluginsEnabled != 0) {
    dock[dockCount++] = agentui::HomeDock::Plugins;
  } else if (OPDS_STORE.hasServers()) {
    dock[dockCount++] = agentui::HomeDock::Catalog;
  }
  dock[dockCount++] = agentui::HomeDock::Transfer;
  dock[dockCount++] = agentui::HomeDock::Settings;
}

void AgentHomeActivity::build() {
  const agentlink::Link* link = agentlinksvc::link();
  const bool live = linkLive(link);
  agentui::HomeInputs in;
  agentscreens::deckInputs(in.deck);
  in.deck.linked = live;
  in.radioOff = agentlinksvc::radioOff();
  in.paired = agentlinksvc::knowsPc();
  in.pair = tr(STR_AGENTS_PAIR_PC);
  in.radioOffWord = tr(STR_AGENTS_BT_OFF);
  in.shelf = &shelf;
  in.dockCount = dockCount;
  for (int i = 0; i < dockCount; ++i) in.dock[i] = dock[i];
  in.dockSel = dockSel;
  in.noBook = tr(STR_NO_OPEN_BOOK);
  agentui::buildHomeView(live ? &link->model() : nullptr, in, next);
  // Hashed once per build, not on every loop pass.
  nextUrgent = agentui::urgentHash(next);
  nextAll = agentui::allHash(next);
  built = true;
  builtLive = live;
  builtOff = in.radioOff;
  builtVersion = link ? link->version() : 0;
}

void AgentHomeActivity::show() {
  build();
  {
    RenderLock lock(*this);
    shown = next;
    agentui::layoutHome(toUi(agentscreens::screenArea(renderer)), shown, layout);
  }
  shownAll = nextAll;
  LOG_INF("ALINK", "home repaint: urgent %08x link %u lead %u state %u request %u pips %u",
          static_cast<unsigned>(nextUrgent), static_cast<unsigned>(next.link),
          static_cast<unsigned>(next.hasLead ? next.lead.sid : 0), static_cast<unsigned>(next.lead.state),
          static_cast<unsigned>(next.lead.rid), static_cast<unsigned>(next.pipCount));
  gate.show(nextUrgent, nextAll, millis());
  requestUpdate();
}

void AgentHomeActivity::returned() {
  build();
  {
    RenderLock lock(*this);
    shown = next;
    agentui::layoutHome(toUi(agentscreens::screenArea(renderer)), shown, layout);
  }
  shownAll = nextAll;
  gate.show(nextUrgent, nextAll, millis());
}

void AgentHomeActivity::loop() {
  // The setting moved to the classic Home (the Legend's row, CMD:ALINK HOME 0).
  if (!agentlinksvc::homeOn()) {
    activityManager.goHome();
    return;
  }
  const agentlink::Link* link = agentlinksvc::link();
  const bool live = linkLive(link);
  if (!built || live != builtLive || agentlinksvc::radioOff() != builtOff ||
      (link && link->version() != builtVersion)) {
    build();
  }
  if (gate.due(nextUrgent, nextAll, millis())) show();

  // A swipe up from the bottom edge opens the Deck, as on the classic Home and in a book.
  if (mappedInput.hasTouch() && mappedInput.wasReaderMenuSwipeUp()) {
    openDeck();
    return;
  }
  // The side keys: the upper one for the agents, the lower one for the book.
  if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    openDeck();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    openBook(0);
    return;
  }
  // Front keys, where a board has them.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (shelf.count > 0) openBook(0);
    return;
  }
  int step = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) step = 1;
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) step = -1;
  if (step != 0 && dockCount > 0) {
    dockSel =
        static_cast<int8_t>(dockSel < 0 ? (step > 0 ? 0 : dockCount - 1) : (dockSel + dockCount + step) % dockCount);
    show();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (dockSel >= 0) {
      openDock(dockSel);
    } else if (layout.leadOpens && shown.lead.state == agentui::State::Wait) {
      openLead();
    } else {
      openBook(0);
    }
    return;
  }

  int x = 0, y = 0;
  if (!mappedInput.hasTouch() || !mappedInput.wasScreenTapped(x, y)) return;
  int index = -1;
  switch (agentui::hitHome(layout, x, y, &index)) {
    case agentui::HomeHit::Deck:
      openDeck();
      return;
    case agentui::HomeHit::Lead:
      openLead();
      return;
    case agentui::HomeHit::Book:
      openBook(0);
      return;
    case agentui::HomeHit::Recent:
      openBook(1 + index);
      return;
    case agentui::HomeHit::Dock:
      openDock(index);
      return;
    case agentui::HomeHit::Legend: {
      auto legend = makeUniqueNoThrow<AgentLegendActivity>(renderer, mappedInput);
      if (!legend) {
        LOG_ERR("ALINK", "OOM: legend screen (%u bytes)", static_cast<unsigned>(sizeof(AgentLegendActivity)));
        return;
      }
      startActivityForResult(std::move(legend), [this](const ActivityResult&) { returned(); });
      return;
    }
    case agentui::HomeHit::None:
      // A touch elsewhere brings the agents up to date, when something moved.
      build();
      if (nextAll != shownAll) show();
      return;
  }
}

void AgentHomeActivity::openDeck() {
  auto agents = makeUniqueNoThrow<AgentsActivity>(renderer, mappedInput);
  if (!agents) {
    LOG_ERR("ALINK", "OOM: agents screen (%u bytes)", static_cast<unsigned>(sizeof(AgentsActivity)));
    return;
  }
  startActivityForResult(std::move(agents), [this](const ActivityResult&) { returned(); });
}

void AgentHomeActivity::openLead() {
  if (!shown.hasLead || shown.lead.sid == 0) return;
  auto detail = makeUniqueNoThrow<AgentDetailActivity>(renderer, mappedInput, shown.lead.sid);
  if (!detail) {
    LOG_ERR("ALINK", "OOM: detail screen (%u bytes)", static_cast<unsigned>(sizeof(AgentDetailActivity)));
    return;
  }
  // Leaving the lead's Focus lands on the Deck, where the other agents are. Home is rebuilt first,
  // so it is current if the Deck cannot be made.
  startActivityForResult(std::move(detail), [this](const ActivityResult&) {
    returned();
    openDeck();
  });
}

void AgentHomeActivity::openBook(const int index) {
  if (index < 0 || index >= shelf.count) {
    // No book yet: the library is where one is found.
    if (shelf.count == 0) activityManager.goToLibrary();
    return;
  }
  activityManager.goToReader(paths[index]);
}

void AgentHomeActivity::openDock(const int index) {
  if (index < 0 || index >= dockCount) return;
  switch (dock[index]) {
    case agentui::HomeDock::Library:
      activityManager.goToLibrary();
      break;
    case agentui::HomeDock::Files:
      activityManager.goToFileBrowser();
      break;
    case agentui::HomeDock::Plugins:
      activityManager.goToPlugins();
      break;
    case agentui::HomeDock::Catalog:
      activityManager.goToBrowser();
      break;
    case agentui::HomeDock::Transfer:
      activityManager.goToFileTransfer();
      break;
    case agentui::HomeDock::Settings:
      activityManager.goToSettings();
      break;
  }
}

void AgentHomeActivity::prepareCover() {
  if (shelf.count == 0 || coverTemplate.empty()) return;
  const std::string thumb = UITheme::getCoverThumbPath(coverTemplate, agentui::HOME_COVER_H);
  if (Storage.exists(thumb.c_str())) return;
  // Made once per book, as the classic Home makes it: the popup is the one extra paint.
  const std::string& path = paths[0];
  bool ok = false;
  if (FsHelpers::hasReflowableBookExtension(path)) {
    auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
    if (epub) {
      // Without a book cache there is no cached metadata: read the cover straight from the EPUB.
      const bool cacheLoaded = epub->load(false, true);
      GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
      ok = cacheLoaded ? epub->generateThumbBmp(agentui::HOME_COVER_H)
                       : epub->generateThumbBmpFromSource(agentui::HOME_COVER_H);
    }
  } else if (FsHelpers::hasXtcExtension(path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(path, "/.crosspoint");
    if (xtc && xtc->load()) {
      GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
      ok = xtc->generateThumbBmp(agentui::HOME_COVER_H);
    }
  }
  if (!ok) {
    LOG_INF("ALINK", "home: no cover for the book in front");
    coverFailed = true;
  }
}

void AgentHomeActivity::drawCover(GfxCanvas& canvas) {
  const agentui::Box& box = layout.cover;
  if (!coverFailed) {
    HalFile file;
    if (Storage.openFileForRead("HOME", UITheme::getCoverThumbPath(coverTemplate, agentui::HOME_COVER_H), file)) {
      Bitmap bitmap(file);
      const bool drawn = bitmap.parseHeaders() == BmpReaderError::Ok &&
                         BaseTheme::drawCoverThumbFill(renderer, bitmap, Rect{box.x, box.y, box.w, box.h});
      file.close();
      if (drawn) {
        // A hairline round what was drawn: a narrow cover sits centred in the box.
        const int w = std::min<int>(bitmap.getWidth(), box.w);
        const int h = std::min<int>(bitmap.getHeight(), box.h);
        renderer.drawRect(box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h, true);
        return;
      }
    }
  }
  agentui::drawHomeCoverBlank(canvas, box);
}

void AgentHomeActivity::render(RenderLock&&) {
  if (!coverChecked) {
    coverChecked = true;
    prepareCover();
  }
  const uint32_t started = millis();
  renderer.clearScreen();
  GfxCanvas canvas(renderer);
  // Blot's stage and touches ride this paint, which came for another reason: no hash reads them.
  shown.pet = agentday::petTouch();
  agentui::drawHome(canvas, layout, shown);
  // The first paint after a wake used the waking flag, shown or not (an alert or a sad face wins);
  // thanks is used once he showed it.
  if (shown.blot) {
    agentday::petShown(shown.pet.waking,
                       shown.pet.thanks && agentui::petMood(shown.mood, shown.pet) == agentui::Mood::Happy);
  }
  if (shown.shelf.count > 0 && shown.shelf.cover) drawCover(canvas);
  agentscreens::present(renderer, "home", started, !opened);
  opened = true;
}
#endif
