#include <mishmesh/applets/ClockApplet.h>
#include <mishmesh/applets/settings/TimeSettingsPanel.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/AppletRegistry.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/Metrics.h>
#include <mishmesh/core/TimeFormat.h>
#include <mishmesh/widgets/Modal.h>
#include <mishmesh/text/Fonts.h>
#include <stdio.h>
#include <string.h>

namespace mishmesh {

static const int BAR_H = 13;

// "MM:SS.d" under an hour, then "H:MM:SS" (fontNum has no room for both).
static void fmtStopwatch(char* out, size_t cap, uint32_t ms) {
  if (ms >= 3600000u)
    snprintf(out, cap, "%u:%02u:%02u", (unsigned)(ms / 3600000u),
             (unsigned)((ms / 60000u) % 60), (unsigned)((ms / 1000u) % 60));
  else
    snprintf(out, cap, "%02u:%02u.%u", (unsigned)(ms / 60000u),
             (unsigned)((ms / 1000u) % 60), (unsigned)((ms / 100u) % 10));
}

// Countdown rounds up so the display hits 00:00 exactly when the timer fires.
static void fmtCountdown(char* out, size_t cap, uint32_t ms) {
  uint32_t s = (ms + 999u) / 1000u;
  if (s >= 3600u)
    snprintf(out, cap, "%u:%02u:%02u", (unsigned)(s / 3600u),
             (unsigned)((s / 60u) % 60), (unsigned)(s % 60));
  else
    snprintf(out, cap, "%02u:%02u", (unsigned)(s / 60u), (unsigned)(s % 60));
}

// ---- models ----

const char* ClockApplet::AlarmModel::value(int i) const {
  if (i != Time) return nullptr;
  static char buf[12];
  LocalTime lt{};
  lt.hour = clockService().alarmHour();
  lt.minute = clockService().alarmMinute();
  formatClock(buf, sizeof(buf), lt, app && app->timeFormat12h());
  return buf;
}

void ClockApplet::onStart(AppletContext& ctx) {
  _host = ctx.host;
  _app = ctx.app;
  _alarmModel.app = _app;
  timeSettings().begin(ctx);
  _tabs.clear();
  _tabs.addTab("Stopwatch", (uint16_t)Icon::Clock);
  _tabs.addTab("Timer", (uint16_t)Icon::Hourglass);
  _tabs.addTab("Alarm", (uint16_t)Icon::AlarmClock);
  _tabs.addTab("Settings", (uint16_t)Icon::Settings);
  _tab = 0;
  _editor.open = false;
  _alarmList.setModel(&_alarmModel);
  _alarmList.setRowHeight(14);
  _alarmList.resetSelection();   // singleton reuse: setModel skips reset on same-ptr rebind
}

int ClockApplet::onRender(Canvas& c) {
  _now = c.now();
  int w = c.width(), h = c.height();
  _tabs.setBattery(_app ? _app->batteryMillivolts() : 0);
  const int barH = barHeight(c, BAR_H);
  _tabs.draw(c, 0, 0, w, barH);
  int bodyY = barH + 1;
  int bodyH = h - bodyY;

  if (settingsTab()) return timeSettings().renderBody(c, 0, bodyY, w, bodyH);
  int next;
  switch (_tab) {
    case TAB_STOPWATCH: next = renderStopwatch(c, bodyY, bodyH); break;
    case TAB_TIMER:     next = renderTimer(c, bodyY, bodyH); break;
    case TAB_ALARM:     next = renderAlarm(c, bodyY, bodyH); break;
    default:            next = 500; break;
  }
  if (_editor.open) { drawEditor(c); return 100; }
  return next;
}

// A magnified readout has to clear the width it is centred in, not just the
// panel height: on a 122x250 portrait canvas the height says "roomy" while the
// scale-2 digits run off both edges.
static int numScale(Canvas& c, const char* str, int maxW) {
  return c.fitScale(fontNum(), str, maxW, numScaleCap(c));
}
static const Font* hintFont(Canvas& c) { return tierFont(c); }

// A centred hint has to be measured against the canvas WIDTH. tierFont() keys off
// height, so a 122x250 portrait panel reads "roomy" and picks a tier the line then
// runs off both edges in - the same trap numScale() above exists for. Drop to the
// dense tier when the regular one does not fit.
static const Font* hintFontFor(Canvas& c, const char* hint) {
  const Font* f = tierFont(c);
  return c.textWidth(f, hint) <= c.width() ? f : fontCaption();
}

// Every hint in this file goes out through here: densest tier that fits, then
// ellipsized so a longer string added later degrades instead of bleeding.
static void drawHint(Canvas& c, int y, const char* hint) {
  c.drawTextEllipsized(hintFontFor(c, hint), c.width() / 2, y, c.width(), hint,
                       DisplayDriver::LIGHT, TextAlign::Center);
}

int ClockApplet::renderStopwatch(Canvas& c, int y, int h) {
  ClockService& svc = clockService();
  uint32_t ms = svc.swElapsedMs(_now);
  char buf[16];
  fmtStopwatch(buf, sizeof(buf), ms);
  const char* hint = svc.swRunning() ? "Sel stop / up lap / hold reset"
                    : ms ? "Sel resume / hold reset" : "Select to start";
  int capH = c.lineHeight(hintFontFor(c, hint));
  int lapH = c.lineHeight(fontCaption());   // the lap list stays in the dense tier
  int avail = h - capH - 2;               // body above the hint line
  int laps = svc.swLapCount();
  // Laps stack under the readout on a portrait panel: the 40px column they take
  // in landscape is a third of a 122px width, and the readout loses a whole
  // magnification step to pay for it.
  const bool sideLaps = laps > 0 && !isPortrait(c);
  const int lapW = 40;                    // "8 88:88.8" in the caption tier
  int numW = sideLaps ? c.width() - lapW : c.width();
  const int ns = numScale(c, buf, numW);
  int nh = c.fontHeightScaled(fontNum(), ns);
  int ny = y + (avail - nh) / 2;          // vertically centred readout
  if (laps == 0) {
    c.drawTextScaled(fontNum(), c.width() / 2, ny, buf, DisplayDriver::LIGHT, ns, TextAlign::Center);
  } else if (!sideLaps) {
    ny = y + 1;                           // readout on top, laps fill below it
    c.drawTextScaled(fontNum(), c.width() / 2, ny, buf, DisplayDriver::LIGHT, ns, TextAlign::Center);
    int ly = ny + nh + 3;
    int maxRows = (y + avail - ly) / lapH;
    for (int i = 0; i < laps && i < maxRows; i++) {
      char lap[16], line[20];
      fmtStopwatch(lap, sizeof(lap), svc.swLapMs(i));
      snprintf(line, sizeof(line), "%d %s", svc.swLapNumber(i), lap);
      c.drawText(fontCaption(), 2, ly, line, DisplayDriver::LIGHT);
      ly += lapH;
    }
  } else {
    // Two columns: readout centred in the left column, lap list (newest first)
    // down the right edge - fits several laps instead of two.
    int lx = c.width() - lapW;
    c.drawTextScaled(fontNum(), lx / 2, ny, buf, DisplayDriver::LIGHT, ns, TextAlign::Center);
    int maxRows = (avail - 1) / lapH;
    int ly = y + 1;
    for (int i = 0; i < laps && i < maxRows; i++) {
      char lap[16], line[20];
      fmtStopwatch(lap, sizeof(lap), svc.swLapMs(i));
      snprintf(line, sizeof(line), "%d %s", svc.swLapNumber(i), lap);
      c.drawText(fontCaption(), lx, ly, line, DisplayDriver::LIGHT);
      ly += lapH;
    }
  }

  drawHint(c, y + h - capH, hint);
  return svc.swRunning() ? 50 : 60000;
}

int ClockApplet::renderTimer(Canvas& c, int y, int h) {
  ClockService& svc = clockService();
  char buf[16];
  fmtCountdown(buf, sizeof(buf), svc.tmRemainingMs(_now));
  const int ns = numScale(c, buf, c.width());
  const bool paused = svc.tmPaused();
  const char* hint = svc.tmRunning() ? "Sel pause / hold reset"
                    : paused ? "Sel resume / hold reset"
                             : "Up/down set / sel start";
  const Font* hf = hintFont(c);              // the "Paused" label keeps the regular tier
  int nh = c.fontHeightScaled(fontNum(), ns);
  int capH = c.lineHeight(hf);
  int hintH = c.lineHeight(hintFontFor(c, hint));
  int avail = h - hintH - 2;
  int block = paused ? nh + 2 + capH : nh;   // centre readout (+ "Paused") as one block
  int ny = y + (avail - block) / 2;
  c.drawTextScaled(fontNum(), c.width() / 2, ny, buf, DisplayDriver::LIGHT, ns, TextAlign::Center);
  if (paused)
    c.drawText(hf, c.width() / 2, ny + nh + 2, "Paused",
               DisplayDriver::LIGHT, TextAlign::Center);

  drawHint(c, y + h - hintH, hint);
  return svc.tmRunning() ? 200 : 60000;
}

int ClockApplet::renderAlarm(Canvas& c, int y, int h) {
  int listH = 2 * _alarmList.rowHeight() + 2;
  _alarmList.draw(c, 0, y, c.width(), listH < h ? listH : h);

  char buf[28] = "";
  if (clockService().alarmEnabled() && _app) {
    int32_t mins = clockService().alarmMinutesAway(_app->epochSeconds(), _app->tzOffsetMinutes());
    if (mins < 0) snprintf(buf, sizeof(buf), "Clock not set");
    else if (mins == 0) snprintf(buf, sizeof(buf), "Rings now");
    else if (mins >= 60) snprintf(buf, sizeof(buf), "Rings in %ldh %02ldm", (long)(mins / 60), (long)(mins % 60));
    else snprintf(buf, sizeof(buf), "Rings in %ldm", (long)mins);
  }
  if (buf[0])
    c.drawText(fontCaption(), c.width() / 2, y + h - c.lineHeight(fontCaption()), buf,
               DisplayDriver::LIGHT, TextAlign::Center);
  return _alarmList.needsAnimation() ? ListMenu::TICK_MS
         : clockService().alarmEnabled() ? 15000 : 60000;
}

void ClockApplet::openAlarmEditor() {
  int h24 = clockService().alarmHour();
  _editor = TimeEditor{};
  _editor.title = "Alarm time";
  _editor.vals[1] = clockService().alarmMinute();
  _editor.maxs[1] = 60;
  if (_app && _app->timeFormat12h()) {   // hour shown 1..12 + an AM/PM field
    _editor.nFields = 3;
    _editor.vals[0] = h24 % 12 ? h24 % 12 : 12;
    _editor.mins[0] = 1;
    _editor.maxs[0] = 13;
    _editor.vals[2] = h24 >= 12 ? 1 : 0;
    _editor.maxs[2] = 2;
    _editor.ampmField = 2;
  } else {
    _editor.nFields = 2;
    _editor.vals[0] = h24;
    _editor.maxs[0] = 24;
  }
  _editor.open = true;
}

void ClockApplet::openTimerEditor() {
  uint32_t s = clockService().tmDurationSecs();
  _editor = TimeEditor{};
  _editor.title = "Timer";
  _editor.nFields = 3;
  _editor.vals[0] = (int)(s / 3600);
  _editor.vals[1] = (int)((s / 60) % 60);
  _editor.vals[2] = (int)(s % 60);
  _editor.maxs[0] = (int)(ClockService::TIMER_MAX_SECS / 3600) + 1;
  _editor.maxs[1] = 60;
  _editor.maxs[2] = 60;
  _editor.sel = 1;   // minutes is the field people usually mean
  _editor.forTimer = true;
  _editor.open = true;
}

void ClockApplet::drawEditor(Canvas& c) {
  // Title line over one row of digits - the frame has no reason to be taller.
  Canvas box = drawModalChrome(c, 0, 3 + c.lineHeight(fontBody()) + 4
                                       + c.fontHeight(fontNum()) + 3 + 4);
  int w = box.width();
  box.drawText(fontBody(), w / 2, 3, _editor.title, DisplayDriver::LIGHT, TextAlign::Center);

  int nh = c.fontHeight(fontNum());
  int ty = 3 + c.lineHeight(fontBody()) + 4;
  int colonW = box.textWidth(fontNum(), ":");
  int digitW = box.textWidth(fontNum(), "00");
  int ampmW = box.textWidth(fontSubtitle(), "PM");   // fontNum has no letters
  int total = 0;
  for (int i = 0; i < _editor.nFields; i++) {
    total += i == _editor.ampmField ? ampmW : digitW;
    if (i < _editor.nFields - 1) total += (i + 1 == _editor.ampmField) ? 6 : colonW + 4;
  }
  int x = (w - total) / 2;
  for (int i = 0; i < _editor.nFields; i++) {
    int fw;
    if (i == _editor.ampmField) {
      fw = ampmW;
      box.drawText(fontSubtitle(), x, ty + nh - c.fontHeight(fontSubtitle()),
                   _editor.vals[i] ? "PM" : "AM", DisplayDriver::LIGHT);
    } else {
      fw = digitW;
      char v[4];
      snprintf(v, sizeof(v), "%02u", (unsigned)_editor.vals[i]);
      box.drawText(fontNum(), x, ty, v, DisplayDriver::LIGHT);
    }
    if (i == _editor.sel)
      box.fillRect(x, ty + nh + 1, fw, 2, DisplayDriver::LIGHT);   // active field
    x += fw;
    if (i < _editor.nFields - 1) {
      if (i + 1 == _editor.ampmField) x += 6;
      else {
        box.drawText(fontNum(), x + 2, ty, ":", DisplayDriver::LIGHT);
        x += colonW + 4;
      }
    }
  }
  box.drawText(fontCaption(), w / 2, box.height() - c.lineHeight(fontCaption()) - 2,
               "Select to save", DisplayDriver::LIGHT, TextAlign::Center);
}

bool ClockApplet::inputEditor(InputEvent ev) {
  TimeEditor& e = _editor;
  if (ev == InputEvent::NavLeft || ev == InputEvent::NavRight) {
    int d = ev == InputEvent::NavRight ? 1 : -1;
    e.sel = (e.sel + e.nFields + d) % e.nFields;
  } else if (ev == InputEvent::NavUp || ev == InputEvent::NavDown) {
    int d = ev == InputEvent::NavUp ? 1 : -1;
    int range = e.maxs[e.sel] - e.mins[e.sel];
    e.vals[e.sel] = e.mins[e.sel] + (e.vals[e.sel] - e.mins[e.sel] + range + d) % range;
  } else if (ev == InputEvent::Select) {
    if (e.forTimer) {
      clockService().tmSetDurationSecs(
          (uint32_t)e.vals[0] * 3600u + (uint32_t)e.vals[1] * 60u + (uint32_t)e.vals[2]);
    } else {
      int h24 = e.ampmField >= 0 ? (e.vals[0] % 12) + (e.vals[e.ampmField] ? 12 : 0)
                                 : e.vals[0];
      // Saving a time is arming it: enable in the same step.
      clockService().setAlarm((uint8_t)h24, (uint8_t)e.vals[1], true,
                              _app ? _app->epochSeconds() : 0,
                              _app ? _app->tzOffsetMinutes() : 0);
      if (_host) _host->postToast("Alarm set");
    }
    e.open = false;
  } else if (ev == InputEvent::Back || ev == InputEvent::Cancel) {
    e.open = false;
  }
  return true;   // swallow everything while modal
}

bool ClockApplet::onInput(InputEvent ev) {
  // Settings tab: delegate entirely to the shared panel.
  if (settingsTab()) {
    if (timeSettings().modalActive()) return timeSettings().onInput(ev);
    if (_tabs.onInput(ev)) { _tab = _tabs.selected(); return true; }
    if (timeSettings().onInput(ev)) return true;
    return false;   // Back bubbles
  }

  if (_editor.open) return inputEditor(ev);
  if (_tabs.onInput(ev)) {
    _tab = _tabs.selected();
    return true;
  }
  switch (_tab) {
    case TAB_STOPWATCH: return inputStopwatch(ev);
    case TAB_TIMER:     return inputTimer(ev);
    case TAB_ALARM:     return inputAlarm(ev);
    default:            return false;
  }
}

bool ClockApplet::inputStopwatch(InputEvent ev) {
  ClockService& svc = clockService();
  if (ev == InputEvent::Select) { svc.swToggle(_now); return true; }
  if (ev == InputEvent::SelectLong) { svc.swReset(); return true; }
  if (ev == InputEvent::NavUp && svc.swRunning()) { svc.swLap(_now); return true; }
  return false;
}

bool ClockApplet::inputTimer(InputEvent ev) {
  ClockService& svc = clockService();
  if (ev == InputEvent::Select) { svc.tmToggle(_now); return true; }
  if (ev == InputEvent::SelectLong) { svc.tmReset(); return true; }
  if ((ev == InputEvent::NavUp || ev == InputEvent::NavDown) && !svc.tmRunning() && !svc.tmPaused()) {
    openTimerEditor();
    return true;
  }
  return false;
}

bool ClockApplet::inputAlarm(InputEvent ev) {
  ClockService& svc = clockService();
  if (_alarmList.onInput(ev)) return true;
  if (ev == InputEvent::Select) {
    if (_alarmList.selected() == AlarmModel::Time) {
      openAlarmEditor();
    } else {
      svc.setAlarm(svc.alarmHour(), svc.alarmMinute(), !svc.alarmEnabled(),
                   _app ? _app->epochSeconds() : 0,
                   _app ? _app->tzOffsetMinutes() : 0);
    }
    return true;
  }
  return false;
}

ClockApplet& clockApplet() {
  static ClockApplet a;
  return a;
}

MISHMESH_REGISTER_APPLET_ICON(&clockApplet(), Placement::AppMenu, "Clock", 5,
                              (uint16_t)Icon::Clock);

}  // namespace mishmesh
