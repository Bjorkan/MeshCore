#pragma once
#include <mishmesh/core/SettingsPanel.h>
#include <mishmesh/widgets/ListMenu.h>
#include <mishmesh/widgets/StepperDialog.h>

namespace mishmesh {
class PowerSavingPanel : public SettingsPanel {
public:
  const char* title() const override { return "Power saving"; }
  void begin(AppletContext& ctx) override;
  int renderBody(Canvas& c, int x, int y, int w, int h) override;
  bool onInput(InputEvent ev) override;
  bool modalActive() const override { return _editing >= 0; }
private:
  struct Model : ListModel {
    PowerSavingInfo info;
    bool gps = false;
    bool rejected = false;
    int count() const override { return gps ? 5 : 4; }
    const char* label(int i) const override;
    const char* value(int i) const override;
    mutable char buf[32];
  } _model;
  AppServices* _app = nullptr;
  ListMenu _list;
  StepperDialog _stepper;
  int _editing = -1;
};
PowerSavingPanel& powerSavingPanel();
}
