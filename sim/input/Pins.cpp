// Pins, ADC and interrupts for the sim. Button pins come from BoardConfig::ACTIVE (X4 Pro: Up=GPIO0,
// Down=GPIO7, Power=GPIO3, active-low; Left/Right/Back/Confirm have no pin there; Home is the
// GT911 key, see Gt911Sim.cpp). The XteinkAdcLadder boards (X4/X3) read the ladder on GPIO1/2.
// Charging status (GPIO21 on the X4 Pro) and usbDetect, if assigned, follow sim::usbPower().
// Pins nobody drives read as pulled up (or down with INPUT_PULLDOWN); outputs read back.

#include <Arduino.h>
#include <BoardConfig.h>
#include <driver/gpio.h>

#include "SimHost.h"
#include "SimInput.h"

namespace {

constexpr int PINS = 64;
constexpr int ADC_IDLE = 4095;

struct Pin {
  uint8_t mode = INPUT;
  int level = HIGH;  // last written level (outputs)
  void (*isr)() = nullptr;
  void (*isrArg)(void*) = nullptr;
  void* arg = nullptr;
  int trigger = 0;
};
Pin pins[PINS];

Pin* pinAt(int p) { return p >= 0 && p < PINS ? &pins[p] : nullptr; }

int idleLevel(const Pin& p) { return p.mode == INPUT_PULLDOWN ? LOW : HIGH; }

// Level a button or status line shows: `active` when pressed.
int pressedLevel(bool pressed, bool activeHigh) { return pressed == activeHigh ? HIGH : LOW; }

// Values recorded from real X4 ladders (InputManager.cpp ADC_RANGES_*).
int ladderValue(uint8_t pin) {
  using B = sim::Button;
  if (pin == 1) {
    if (sim::buttonDown(B::Back)) return 3512;
    if (sim::buttonDown(B::Confirm)) return 2694;
    if (sim::buttonDown(B::Left)) return 1493;
    if (sim::buttonDown(B::Right)) return 5;
  } else if (pin == 2) {
    if (sim::buttonDown(B::Up)) return 2242;
    if (sim::buttonDown(B::Down)) return 5;
  }
  return ADC_IDLE;
}

// Returns true and sets `level` when `pin` is a driven input line.
bool drivenLevel(int pin, int& level) {
  using B = sim::Button;
  const auto& b = BoardConfig::ACTIVE;
  const auto& in = b.input;
  if (b.touch.controller != BoardConfig::TouchController::None && pin == b.touch.irq) {
    level = sim::gt911IntLevel();
    return true;
  }
  if (pin == in.power) {
    level = pressedLevel(sim::buttonDown(B::Power), in.powerActiveHigh);
    return true;
  }
  if (b.inputStyle != BoardConfig::InputStyle::XteinkAdcLadder) {
    const struct {
      int8_t pin;
      B button;
    } map[] = {{in.back, B::Back}, {in.confirm, B::Confirm}, {in.left, B::Left},
               {in.right, B::Right}, {in.up, B::Up}, {in.down, B::Down}};
    for (const auto& m : map) {
      if (m.pin >= 0 && m.pin == pin) {
        level = pressedLevel(sim::buttonDown(m.button), false);
        return true;
      }
    }
  }
  if (pin == b.batteryChargeStatus) {
    level = pressedLevel(sim::usbPower(), b.batteryChargeStatusActiveHigh);
    return true;
  }
  if (pin == b.usbDetect) {
    level = pressedLevel(sim::usbPower(), b.usbDetectActiveHigh);
    return true;
  }
  return false;
}

}  // namespace

namespace sim {
void pinEdge(int pin, int level) {
  Pin* p = pinAt(pin);
  if (!p || p->trigger == 0) return;
  const bool fire = p->trigger == CHANGE || (p->trigger == RISING && level == HIGH) ||
                    (p->trigger == FALLING && level == LOW) || (p->trigger == ONHIGH && level == HIGH) ||
                    (p->trigger == ONLOW && level == LOW);
  if (!fire) return;
  if (p->isr) p->isr();
  if (p->isrArg) p->isrArg(p->arg);
}
}  // namespace sim

int sim_gpio_get_level(int pin) {
  Pin* p = pinAt(pin);
  if (p && (p->mode == OUTPUT || p->mode == OPEN_DRAIN)) return p->level;
  int level;
  if (drivenLevel(pin, level)) return level;
  return p ? idleLevel(*p) : HIGH;
}

void pinMode(uint8_t pin, uint8_t mode) {
  if (Pin* p = pinAt(pin)) p->mode = mode;
}
void digitalWrite(uint8_t pin, uint8_t val) {
  if (Pin* p = pinAt(pin)) p->level = val ? HIGH : LOW;
}
int digitalRead(uint8_t pin) { return sim_gpio_get_level(pin); }

uint16_t analogRead(uint8_t pin) {
  return BoardConfig::ACTIVE.inputStyle == BoardConfig::InputStyle::XteinkAdcLadder ? ladderValue(pin) : ADC_IDLE;
}
uint32_t analogReadMilliVolts(uint8_t pin) { return analogRead(pin) * 3300u / 4095u; }
void analogSetAttenuation(adc_attenuation_t) {}
void analogSetPinAttenuation(uint8_t, adc_attenuation_t) {}
void analogReadResolution(uint8_t) {}
void analogWrite(uint8_t, int) {}

void attachInterrupt(uint8_t pin, void (*isr)(), int mode) {
  if (Pin* p = pinAt(pin)) {
    p->isr = isr;
    p->isrArg = nullptr;
    p->trigger = mode;
  }
}
void attachInterruptArg(uint8_t pin, void (*isr)(void*), void* arg, int mode) {
  if (Pin* p = pinAt(pin)) {
    p->isr = nullptr;
    p->isrArg = isr;
    p->arg = arg;
    p->trigger = mode;
  }
}
void detachInterrupt(uint8_t pin) {
  if (Pin* p = pinAt(pin)) {
    p->isr = nullptr;
    p->isrArg = nullptr;
    p->trigger = 0;
  }
}
