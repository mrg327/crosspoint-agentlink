// The e-ink panel for the sim: the real FreeInkDisplay header, with its methods reimplemented over
// a plain framebuffer. Every displayed frame goes to sim::publishFrame (the runner turns it into a
// PNG). The real lib/hal/HalDisplay.cpp sits on top unchanged.
#include <FreeInkDisplay.h>

#include <cstdlib>
#include <cstring>

#include "SimHost.h"

namespace freeink {

namespace {
uint8_t gShown[FreeInkDisplay::BUFFER_SIZE];  // what the panel shows; frames point here

void publish(const uint8_t* fb, uint16_t w, uint16_t h, int mode) {
  std::memcpy(gShown, fb, (w / 8) * h);
  static uint32_t seq = 0;
  sim::Frame f;
  f.bits = gShown;
  f.panelW = w;
  f.panelH = h;
  f.stride = w / 8;
  f.seq = ++seq;
  f.refreshMode = mode;
  sim::publishFrame(f);
}
}  // namespace

FreeInkDisplay::FreeInkDisplay(int8_t, int8_t, int8_t, int8_t, int8_t, int8_t) {}

void FreeInkDisplay::begin() {
  if (frameBuffer) return;
  frameBuffer0 = static_cast<uint8_t*>(std::malloc(BUFFER_SIZE));
  std::memset(frameBuffer0, 0xFF, BUFFER_SIZE);
  frameBuffer = frameBuffer0;
}

void FreeInkDisplay::setDisplayX3() {}
void FreeInkDisplay::setDisplayM5PaperColor() {}
void FreeInkDisplay::requestCompleteWaveformNextRefresh() {}
void FreeInkDisplay::setFullRefreshCompletesWaveform(bool) {}
void FreeInkDisplay::setAccentPlaneSlot(uint8_t, const uint8_t*, uint8_t) {}
void FreeInkDisplay::setFastRefreshCutoffMs(uint16_t) {}
void FreeInkDisplay::setHoldPeriodicFullRefresh(bool) {}
const char* FreeInkDisplay::getControllerName() const { return "sim"; }
const char* FreeInkDisplay::getPanelName() const { return "sim-800x480"; }

void FreeInkDisplay::clearScreen(uint8_t color) const {
  if (frameBuffer) std::memset(frameBuffer, color, bufferSize);
}

void FreeInkDisplay::blitImage(const uint8_t* img, uint16_t x, uint16_t y, uint16_t w, uint16_t h, bool,
                               bool transparent) const {
  if (!frameBuffer) return;
  const uint16_t srcStride = (w + 7) / 8;
  for (uint16_t r = 0; r < h && y + r < displayHeight; r++) {
    for (uint16_t c = 0; c < w && x + c < displayWidth; c++) {
      const bool white = img[r * srcStride + c / 8] & (0x80 >> (c % 8));
      uint8_t& dst = frameBuffer[(y + r) * displayWidthBytes + (x + c) / 8];
      const uint8_t bit = 0x80 >> ((x + c) % 8);
      if (!white) dst &= ~bit;
      else if (!transparent) dst |= bit;
    }
  }
}
void FreeInkDisplay::drawImage(const uint8_t* d, uint16_t x, uint16_t y, uint16_t w, uint16_t h, bool p) const {
  blitImage(d, x, y, w, h, p, false);
}
void FreeInkDisplay::drawImageTransparent(const uint8_t* d, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                                          bool p) const {
  blitImage(d, x, y, w, h, p, true);
}

void FreeInkDisplay::setInverted(bool inverted) { _inverted = inverted; }
bool FreeInkDisplay::toggleInverted() { return _inverted = !_inverted; }
#ifndef EINK_DISPLAY_SINGLE_BUFFER_MODE
void FreeInkDisplay::swapBuffers() {}
#endif
void FreeInkDisplay::setFramebuffer(const uint8_t* bw) const {
  if (frameBuffer && bw) std::memcpy(frameBuffer, bw, bufferSize);
}

void FreeInkDisplay::displayBuffer(RefreshMode mode, bool) { publish(frameBuffer, displayWidth, displayHeight, mode); }
void FreeInkDisplay::displayBufferAsync(RefreshMode mode) { displayBuffer(mode); }
void FreeInkDisplay::displayBufferAsyncNoShadow(RefreshMode mode) { displayBuffer(mode); }
bool FreeInkDisplay::refreshBusy() { return false; }
bool FreeInkDisplay::supportsAsyncRefresh() const { return false; }
void FreeInkDisplay::powerOffBetweenFrames() {}
void FreeInkDisplay::triggerDisplay(RefreshMode mode, bool off) { displayBuffer(mode, off); }
void FreeInkDisplay::completeDisplay() {}
void FreeInkDisplay::triggerDisplayAsync(RefreshMode mode, bool off) { displayBuffer(mode, off); }
void FreeInkDisplay::finishDisplayAsync() {}
void FreeInkDisplay::syncPendingAsync() {}
void FreeInkDisplay::syncRedRamFromFrameBuffer() {}
void FreeInkDisplay::displayWindow(uint16_t, uint16_t, uint16_t, uint16_t, bool) {
  publish(frameBuffer, displayWidth, displayHeight, FAST_REFRESH);
}
void FreeInkDisplay::refreshDisplay(RefreshMode mode, bool off) { displayBuffer(mode, off); }
void FreeInkDisplay::requestResync(uint8_t) {}
void FreeInkDisplay::setReaderRefresh(bool) {}
void FreeInkDisplay::setOverlayFullTone(bool) {}
void FreeInkDisplay::setRefreshIdleHook(void (*)(void*), void*) {}
void FreeInkDisplay::skipInitialResync() {}
void FreeInkDisplay::beginDisplayWork() {}
void FreeInkDisplay::abortPostRefresh() {}
bool FreeInkDisplay::postRefreshAborted() const { return false; }
bool FreeInkDisplay::displayCommitted() const { return true; }
void FreeInkDisplay::runMaintenance() {}
bool FreeInkDisplay::hasPendingMaintenance() const { return false; }
void FreeInkDisplay::controllerIdle() {}
void FreeInkDisplay::grayscaleRevert() {}
void FreeInkDisplay::setCustomLUT(bool, const unsigned char*) {}
void FreeInkDisplay::deepSleep() {}
void FreeInkDisplay::syncWriteBufferFromActive() const {}
void FreeInkDisplay::saveFrameBufferAsPBM(const char*) {}

// Grayscale: the sim shows the black/white base only (gray planes are dropped).
void FreeInkDisplay::preconditionGrayscale() {}
void FreeInkDisplay::preconditionGrayscale(uint16_t, uint16_t, uint16_t, uint16_t) {}
void FreeInkDisplay::displayGrayscaleBase(RefreshMode fallback, bool off) { displayBuffer(fallback, off); }
bool FreeInkDisplay::displayGrayscaleBase(GrayscaleMode, RefreshMode fallback, bool off) {
  displayBuffer(fallback, off);
  return true;
}
void FreeInkDisplay::copyGrayscaleBuffers(const uint8_t*, const uint8_t*) {}
void FreeInkDisplay::copyGrayscaleLsbBuffers(const uint8_t*) {}
void FreeInkDisplay::copyGrayscaleMsbBuffers(const uint8_t*) {}
void FreeInkDisplay::writeGrayscalePlaneStrip(GrayPlane, const uint8_t*, uint16_t, uint16_t) {}
GrayscaleCapabilities FreeInkDisplay::grayscaleCapabilities(GrayscaleMode) const { return {}; }
bool FreeInkDisplay::supportsBusyGrayscaleStaging() const { return false; }
void FreeInkDisplay::prepareGrayscaleTarget() {}
bool FreeInkDisplay::supportsStripGrayscale() const { return false; }
bool FreeInkDisplay::combinesGrayscaleBase() const { return false; }
void FreeInkDisplay::cleanupGrayscaleBuffers(const uint8_t*) {}
#ifndef EINK_DISPLAY_SINGLE_BUFFER_MODE
void FreeInkDisplay::cleanupGrayscaleWithPreviousBuffer() {}
#endif
bool FreeInkDisplay::supportsAsyncGrayscaleBase() const { return false; }
bool FreeInkDisplay::supportsDeferredGrayscaleBase() const { return false; }
bool FreeInkDisplay::displayGrayscaleBaseAsync(RefreshMode fallback) {
  displayBuffer(fallback);
  return true;
}
bool FreeInkDisplay::canUpdateGrayscaleWindow() const { return false; }
bool FreeInkDisplay::displayGrayscaleWindow(uint16_t, uint16_t, uint16_t, uint16_t) { return false; }
void FreeInkDisplay::displayGrayBuffer(bool, const unsigned char*, bool) {}
void FreeInkDisplay::displayGrayCalibration(uint16_t, uint16_t, uint16_t, uint16_t) {}
bool FreeInkDisplay::displayRetainedGrayscaleOverlay(uint16_t, uint16_t, uint16_t, uint16_t, bool) { return false; }

void FreeInkDisplay::releaseBuffers() {}
bool FreeInkDisplay::reallocBuffers() { return true; }
void FreeInkDisplay::returnBuildStorage() { _buildLent = false; }
bool FreeInkDisplay::panelPowered() const { return false; }
#ifndef EINK_DISPLAY_SINGLE_BUFFER_MODE
bool FreeInkDisplay::releaseSecondaryBuffer() { return false; }
bool FreeInkDisplay::reallocSecondaryBuffer() { return true; }
bool FreeInkDisplay::hasSecondaryBuffer() const { return false; }
bool FreeInkDisplay::returnSecondaryBuffer() { return true; }
#endif

EpdBus::~EpdBus() = default;

}  // namespace freeink

namespace freeink {
uint8_t* FreeInkDisplay::lendBuildStorage(uint32_t* sizeOut) {
  if (_buildLent) return nullptr;
  _buildLent = true;
  if (sizeOut) *sizeOut = bufferSize;
  return frameBuffer;
}
#ifndef EINK_DISPLAY_SINGLE_BUFFER_MODE
uint8_t* FreeInkDisplay::borrowSecondaryBuffer(size_t* size) {
  if (size) *size = 0;
  return nullptr;
}
#endif
}  // namespace freeink
