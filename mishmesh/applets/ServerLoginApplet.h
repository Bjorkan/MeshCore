// mishmesh/applets/ServerLoginApplet.h
#pragma once
#include <mishmesh/core/Applet.h>
#include <mishmesh/core/ContactsService.h>
#include <mishmesh/applets/KeypadApplet.h>
#include <mishmesh/widgets/ConfirmDialog.h>

namespace mishmesh {

// Logs into a room-server contact with a password, then opens its message thread.
// Opens straight through when already logged in this power
// cycle; else auto-logs in with a password remembered in AppletStorage, or prompts
// via the keypad. Polls ContactsService::loginSeq() for the async server result
// and, on a freshly-typed password, offers to remember it. Host-safe.
class ServerLoginApplet : public Applet {
public:
  ServerLoginApplet() : Applet("Server login") {}
  void setTarget(const uint8_t* pubKey, const char* name);
  void onStart(AppletContext& ctx) override;
  void onForeground() override;
  int  onRender(Canvas& c) override;
  bool onInput(InputEvent ev) override;

private:
  enum class Phase : uint8_t { Start, Entering, WaitingLogin, AskRemember };

  AppletHost*      _host = nullptr;
  ContactsService* _svc = nullptr;
  AppletContext*   _ctx = nullptr;
  AppletStorage*   _storage = nullptr;
  uint8_t  _pub[6] = {0};
  char     _name[32] = {0};
  char     _pwBuf[KeypadApplet::KP_MAX + 1] = {0};
  Phase    _phase = Phase::Start;
  bool     _submitted = false;
  bool     _freshPw = false;
  uint32_t _seqStart = 0;
  uint32_t _waitStartMs = 0;
  ConfirmDialog _remember;

  void startLogin();
  void promptPassword();
  void onSuccess();              // open the room's message thread
  int  storageKey(char* dst, int cap) const;   // "rmpw" + hex6
  static void onPwDone(void* ctx, const char* text);

  static const uint32_t LOGIN_TIMEOUT_MS = 25000;
};

ServerLoginApplet& serverLoginApplet();

}  // namespace mishmesh
