#include <mishmesh/applets/TimezonePickerApplet.h>
#include <mishmesh/applets/AppletChrome.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/WorldClock.h>
#include <mishmesh/core/TimeFormat.h>
#include <mishmesh/text/Fonts.h>

namespace mishmesh {

TimezonePickerApplet::TimezonePickerApplet() : Applet("Time zone") {}

int TimezonePickerApplet::count() const { return timezoneOptionCount(); }

const char* TimezonePickerApplet::label(int i) const {
  if (i < 0 || i >= timezoneOptionCount()) return "";
  return formatTimezoneLabel(timezoneOptionId(i), _label, sizeof(_label));
}

const char* TimezonePickerApplet::value(int i) const {
  if (i < 0 || i >= timezoneOptionCount()) return "";
  uint32_t now = _app ? _app->epochSeconds() : 0;
  formatOffset(_val, sizeof(_val), worldCityOffsetNow(timezoneOptionId(i), now));
  return _val;
}

bool TimezonePickerApplet::radioOn(int i) const { return i == timezoneOptionRow(_pending); }

void TimezonePickerApplet::onStart(AppletContext& ctx) {
  _app = ctx.app;
  _host = ctx.host;
  _list.setRowHeight(14);
  _list.setModel(this);
  _list.resetSelection();
  int row = timezoneOptionRow(_pending);
  if (row >= 0) _list.setSelected(row);
}

int TimezonePickerApplet::onRender(Canvas& c) {
  int w = c.width(), h = c.height();
  int barH = drawTopBar(c, _bar, "Time zone", _app, w);   // title + battery
  _list.draw(c, 0, barH + 1, w, h - barH - 1);
  return _list.needsAnimation() ? ListMenu::TICK_MS : 500;
}

bool TimezonePickerApplet::onInput(InputEvent ev) {
  if (_list.onInput(ev)) return true;
  if (ev == InputEvent::Select) {
    if (_cb) _cb(_ctx, timezoneOptionId(_list.selected()));
    if (_host) _host->pop();
    return true;
  }
  return false;   // Back bubbles -> host pops
}

TimezonePickerApplet& timezonePickerApplet() {
  static TimezonePickerApplet s;
  return s;
}

}  // namespace mishmesh
