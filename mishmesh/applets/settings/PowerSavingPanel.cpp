#include <mishmesh/applets/settings/PowerSavingPanel.h>
#include <mishmesh/core/Canvas.h>
#include <stdio.h>

namespace mishmesh {
static const char* profileName(int value) {
  switch (value) {
    case 0: return "Off";
    case 1: return "Conservative";
    case 2: return "Balanced";
    case 3: return "Max (guarded)";
    default: return "Custom";
  }
}
static int profileIndex(const PowerSavingInfo& info) {
  if (!info.rxEnabled) return 0;
  switch (info.rxLevel) {
    case 3: return 1;
    case 6: return 2;
    case 8: return 3;
    default: return 4;
  }
}
static void profileLabel(int value, char* out, uint16_t cap) {
  snprintf(out, cap, "%s", profileName(value));
}
static void enabledLabel(int value, char* out, uint16_t cap) {
  snprintf(out, cap, "%s", value ? "On" : "Off");
}
static void minutesLabel(int value, char* out, uint16_t cap) {
  snprintf(out, cap, "%d min", value);
}
const char* PowerSavingPanel::Model::label(int i) const {
  switch (i) {
    case 0: return "CPU / GPS";
    case 1: return "RX profile";
    case 2: return "RX actual";
    case 3: return "RX failures";
    case 4: return "GPS sleep";
    default: return "";
  }
}
const char* PowerSavingPanel::Model::value(int i) const {
  switch (i) {
    case 0: return info.enabled ? "On" : "Off";
    case 1: return info.rxSupported ? profileName(profileIndex(info)) : "N/A";
    case 2:
      if (!info.rxSupported) return "N/A";
      if (rejected) return "Rejected";
      if (info.rxError) {
        snprintf(buf, sizeof(buf), "Error %d", (int)info.rxError);
        return buf;
      }
      return info.rxArmed ? "Duty cycle" : "Continuous";
    case 3:
      snprintf(buf, sizeof(buf), "%lu", (unsigned long)info.rxFailures);
      return buf;
    case 4:
      snprintf(buf, sizeof(buf), "%u min", (unsigned)info.gpsSleepMinutes);
      return buf;
    default: return nullptr;
  }
}
void PowerSavingPanel::begin(AppletContext& ctx) {
  _app = ctx.app;
  _model.info = PowerSavingInfo{};
  if (_app) _app->powerSavingInfo(_model.info);
  _model.gps = _app && _app->gpsSupported();
  _model.rejected = false;
  _editing = -1;
  _list.setRowHeight(14);
  _list.setModel(&_model);
  _list.resetSelection();
}
int PowerSavingPanel::renderBody(Canvas& c, int x, int y, int w, int h) {
  if (_app) _app->powerSavingInfo(_model.info);
  _list.draw(c, x, y, w, h);
  if (_editing >= 0) {
    _stepper.draw(c, 0, 0, c.width(), c.height());
    return 100;
  }
  return _list.needsAnimation() ? ListMenu::TICK_MS : 1000;
}
bool PowerSavingPanel::onInput(InputEvent ev) {
  if (_editing >= 0) {
    if (_stepper.onInput(ev) && _stepper.result() != StepperResult::None) {
      if (_stepper.result() == StepperResult::Confirmed && _app) {
        int value = _stepper.value();
        if (_editing == 0) _app->setPowerSaving(value != 0);
        if (_editing == 1) _model.rejected = !_app->setRxPowerProfile((uint8_t)value);
        if (_editing == 4) _app->setGpsSleepMinutes((uint16_t)value);
        _app->powerSavingInfo(_model.info);
      }
      _stepper.reset();
      _editing = -1;
    }
    return true;
  }
  if (_list.onInput(ev)) return true;
  if (ev != InputEvent::Select) return false;
  if (!_app) return true;
  _app->powerSavingInfo(_model.info);
  switch (_list.selected()) {
    case 0:
      _stepper.configure("CPU / GPS", _model.info.enabled, 0, 1, enabledLabel);
      _editing = 0;
      break;
    case 1:
      if (_model.info.rxSupported) {
        int index = profileIndex(_model.info);
        _stepper.configure("RX profile", index == 4 ? 2 : index, 0, 3, profileLabel);
        _editing = 1;
      }
      break;
    case 4:
      if (_model.gps) {
        _stepper.configure("GPS sleep", _model.info.gpsSleepMinutes, 5, 120, minutesLabel);
        _editing = 4;
      }
      break;
    default: break; // read-only diagnostics
  }
  return true;
}
PowerSavingPanel& powerSavingPanel() {
  static PowerSavingPanel panel;
  return panel;
}
}
