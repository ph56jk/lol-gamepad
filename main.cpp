// lol-gamepad — Xbox controller -> WASD + skills cho League of Legends (chế độ WASD), trên macOS.
//
//   Keybind ingame:  Skill1=MB2  Skill2=LShift  Skill3=E  Skill4=R
//                    Summoner1=Q  Summoner2=F  NhiemVu=V
//                    Item1=1 Item2=2 Item3=3 PhuKien=4
//
//   Left stick   -> di chuyển (W/A/S/D, 8 hướng, có hysteresis chống rung)
//   Right stick  -> di con trỏ chuột (aim skillshot / chọn mục tiêu)
//   RT           -> chuột trái (di chuyển / tấn công)
//   LT           -> chuột phải = MB2 = Kỹ Năng 1
//   X            -> LShift     = Kỹ Năng 2
//   A            -> E          = Kỹ Năng 3
//   B            -> R          = Kỹ Năng 4 (Ult)
//   Y            -> Q          = Phép Bổ Trợ 1
//   LB           -> F          = Phép Bổ Trợ 2
//   RB           -> V          = Nhiệm Vụ
//   DPad ↑       -> 1          = Trang Bị 1
//   DPad ←       -> 2          = Trang Bị 2
//   DPad →       -> 3          = Trang Bị 3
//   DPad ↓       -> 4          = Phụ Kiện
//   Start        -> B          = Về nhà (Recall)
//   R3           -> Space      = Center camera
//   Back         -> BẬT/TẮT bộ điều khiển
//
// Build & quyền chạy: xem README.md
//
// LƯU Ý ANTI-CHEAT: đây là remap input 1:1 (người chơi vẫn điều khiển thật).
// TUYỆT ĐỐI không thêm automation/scripting -> ban vĩnh viễn. Tự chịu rủi ro với anti-cheat.

#include <SDL2/SDL.h>
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <unistd.h>
#include <vector>

// ----------------------------- TINH CHỈNH ---------------------------------
static const double STICK_MAX      = 32767.0;
static const double MOVE_HI        = 0.12;  // nhấn ngay khi đẩy nhẹ tay
static const double MOVE_LO        = 0.06;  // thả rất muộn -> không micro-pause khi đổi hướng
static const double AIM_DEADZONE   = 0.06;  // deadzone nhỏ -> aim cực nhạy
static const double AIM_SPEED      = 700.0; // tốc độ chuột vừa phải (tăng/giảm theo ý muốn)
static const double AIM_EXPO       = 2.0;   // expo cao = nhẹ tay thì chuột đi chậm, dễ aim chính xác
static const double AIM_ACCEL      = 2.5;   // tăng tốc nhẹ khi giữ stick lâu
static const double AIM_ACCEL_MAX  = 2.0;   // tốc độ tối đa = AIM_SPEED * 2x
static const int    LOOP_HZ        = 1000;  // 1000Hz = latency 1ms

// ------------------- macOS virtual keycodes (HIToolbox) -------------------
enum {
  KEY_A=0x00, KEY_S=0x01, KEY_D=0x02, KEY_F=0x03, KEY_V=0x09, KEY_B=0x0B,
  KEY_Q=0x0C, KEY_W=0x0D, KEY_E=0x0E, KEY_R=0x0F,
  KEY_1=0x12, KEY_2=0x13, KEY_3=0x14, KEY_4=0x15,
  KEY_SPACE=0x31, KEY_LSHIFT=0x38,
};

// ------------------- chuyển input source (tránh IME tiếng Việt) ----------
static TISInputSourceRef g_prevSource = nullptr;

static void enableEnglishInput() {
  if (g_prevSource) CFRelease(g_prevSource);
  g_prevSource = TISCopyCurrentKeyboardInputSource();

  CFStringRef keys[]   = { kTISPropertyInputSourceID };
  CFStringRef values[] = { CFSTR("com.apple.keylayout.US") };
  CFDictionaryRef filter = CFDictionaryCreate(kCFAllocatorDefault,
      (const void**)keys, (const void**)values, 1, nullptr, nullptr);
  CFArrayRef list = TISCreateInputSourceList(filter, false);
  CFRelease(filter);
  if (list) {
    if (CFArrayGetCount(list) > 0)
      TISSelectInputSource((TISInputSourceRef)CFArrayGetValueAtIndex(list, 0));
    CFRelease(list);
  }
}

static void restoreInput() {
  if (g_prevSource) {
    TISSelectInputSource(g_prevSource);
    CFRelease(g_prevSource);
    g_prevSource = nullptr;
  }
}

// --------------------------- giả lập input --------------------------------
static CGEventSourceRef g_src = nullptr;
static volatile bool    g_running = true;
static bool             g_active  = true; // bật/tắt bằng nút Back

static void keyEvent(CGKeyCode k, bool down) {
  CGEventRef e = CGEventCreateKeyboardEvent(g_src, k, down);
  if (k == KEY_LSHIFT)
    CGEventSetFlags(e, down ? kCGEventFlagMaskShift : 0);
  CGEventPost(kCGHIDEventTap, e);
  CFRelease(e);
}

static CGPoint currentMouse() {
  CGEventRef ev = CGEventCreate(nullptr);
  CGPoint p = CGEventGetLocation(ev);
  CFRelease(ev);
  return p;
}

static void mouseMove(double nx, double ny, double dx, double dy) {
  CGEventRef e = CGEventCreateMouseEvent(g_src, kCGEventMouseMoved,
                                         CGPointMake(nx, ny), kCGMouseButtonLeft);
  CGEventSetIntegerValueField(e, kCGMouseEventDeltaX, (int64_t)dx);
  CGEventSetIntegerValueField(e, kCGMouseEventDeltaY, (int64_t)dy);
  CGEventPost(kCGHIDEventTap, e);
  CFRelease(e);
}

static void mouseButton(bool left, bool down) {
  CGEventType t = left ? (down ? kCGEventLeftMouseDown : kCGEventLeftMouseUp)
                       : (down ? kCGEventRightMouseDown : kCGEventRightMouseUp);
  CGPoint p = currentMouse();
  CGEventRef e = CGEventCreateMouseEvent(g_src, t, p,
                                         left ? kCGMouseButtonLeft : kCGMouseButtonRight);
  CGEventPost(kCGHIDEventTap, e);
  CFRelease(e);
}

// Phím/nút "giữ trạng thái": chỉ phát sự kiện khi đổi trạng thái nhấn<->thả.
struct Held {
  CGKeyCode code; bool isMouse; bool left; bool down=false;
  void set(bool want) {
    if (want == down) return;
    down = want;
    if (isMouse) mouseButton(left, want); else keyEvent(code, want);
  }
};
static std::vector<Held*> g_allHeld; // để thả hết khi thoát

static Held* mkKey(CGKeyCode c)  { Held* h = new Held{c,false,false}; g_allHeld.push_back(h); return h; }
static Held* mkMouse(bool left)  { Held* h = new Held{0,true,left};  g_allHeld.push_back(h); return h; }

// (axisKey đã thay bằng 8-directional angle-based bên dưới)

static void cleanup() {
  for (Held* h : g_allHeld) h->set(false); // thả mọi phím còn giữ
}
static void onSigint(int) { g_running = false; }

// --------------------------------- main -----------------------------------
int main() {
  signal(SIGINT, onSigint);
  signal(SIGTERM, onSigint);

  if (SDL_Init(SDL_INIT_GAMECONTROLLER) != 0) {
    fprintf(stderr, "SDL init lỗi: %s\n", SDL_GetError());
    return 1;
  }
  g_src = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);

  SDL_GameController* pad = nullptr;
  for (int i = 0; i < SDL_NumJoysticks(); ++i)
    if (SDL_IsGameController(i)) { pad = SDL_GameControllerOpen(i); break; }
  if (!pad) {
    fprintf(stderr, "Không thấy tay cầm. Cắm/ghép Bluetooth Xbox controller rồi chạy lại.\n");
    return 1;
  }
  printf("Đã kết nối: %s\n", SDL_GameControllerName(pad));
  printf("BACK = bật/tắt. Ctrl+C để thoát. Đang BẬT.\n");
  enableEnglishInput(); // chuyển sang US English ngay khi khởi động

  // hướng di chuyển
  Held* W = mkKey(KEY_W); Held* A = mkKey(KEY_A);
  Held* S = mkKey(KEY_S); Held* D = mkKey(KEY_D);
  // chuột
  Held* MOUSE_L = mkMouse(true); Held* MOUSE_R = mkMouse(false);
  // nút -> phím
  struct Btn { SDL_GameControllerButton b; Held* k; };
  Btn btns[] = {
    {SDL_CONTROLLER_BUTTON_X, mkKey(KEY_LSHIFT)}, // Kỹ Năng 2
    {SDL_CONTROLLER_BUTTON_A, mkKey(KEY_E)},       // Kỹ Năng 3
    {SDL_CONTROLLER_BUTTON_B, mkKey(KEY_R)},       // Kỹ Năng 4 (Ult)
    {SDL_CONTROLLER_BUTTON_Y, mkKey(KEY_Q)},       // Phép Bổ Trợ 1
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER,  mkKey(KEY_F)}, // Phép Bổ Trợ 2
    {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, mkKey(KEY_V)}, // Nhiệm Vụ
    {SDL_CONTROLLER_BUTTON_DPAD_UP,    mkKey(KEY_1)}, // Trang Bị 1
    {SDL_CONTROLLER_BUTTON_DPAD_LEFT,  mkKey(KEY_2)}, // Trang Bị 2
    {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, mkKey(KEY_3)}, // Trang Bị 3
    {SDL_CONTROLLER_BUTTON_DPAD_DOWN,  mkKey(KEY_4)}, // Phụ Kiện
    {SDL_CONTROLLER_BUTTON_START,         mkKey(KEY_B)},     // Recall
    {SDL_CONTROLLER_BUTTON_RIGHTSTICK,    mkKey(KEY_SPACE)}, // Center camera
  };

  CGRect screen = CGDisplayBounds(CGMainDisplayID());
  CGPoint m = currentMouse();
  double mx = m.x, my = m.y;
  double aimHeld = 0.0; // thời gian đang giữ stick phải (cho acceleration)

  bool backPrev = false;
  const useconds_t frameUs = 1000000 / LOOP_HZ;
  Uint32 last = SDL_GetTicks();

  while (g_running) {
    SDL_GameControllerUpdate();
    Uint32 now = SDL_GetTicks();
    double dt = (now - last) / 1000.0; if (dt <= 0) dt = 1.0 / LOOP_HZ;
    last = now;

    // toggle bằng Back (chỉ kích hoạt lúc vừa nhấn)
    bool back = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK);
    if (back && !backPrev) {
      g_active = !g_active;
      if (g_active) {
        enableEnglishInput();
      } else {
        cleanup();
        restoreInput(); // khôi phục bộ gõ tiếng Việt khi tắt
      }
      printf("[%s]\n", g_active ? "BẬT" : "TẮT");
    }
    backPrev = back;

    if (g_active) {
      // ---- LEFT STICK -> WASD 8 hướng: sector 135° overlap + hysteresis 5° ----
      // Mỗi phím có sector 135° (rộng hơn 90°) nên các góc chéo kích hoạt 2 phím cùng lúc.
      // Hysteresis 5° trên ranh giới: giữ phím đến khi qua vùng đệm mới thả -> không khựng.
      double lx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / STICK_MAX;
      double ly = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / STICK_MAX;
      double mag = std::sqrt(lx*lx + ly*ly);
      bool anyMove = W->down || A->down || S->down || D->down;
      if (mag > (anyMove ? MOVE_LO : MOVE_HI)) {
        double ang = std::atan2(ly, lx);
        const double D1 = 22.5 * M_PI/180.0;  // 22.5°
        const double D3 = 67.5 * M_PI/180.0;  // 67.5°
        const double D5 = 112.5* M_PI/180.0;  // 112.5°
        const double D7 = 157.5* M_PI/180.0;  // 157.5°
        const double HY = 5.0  * M_PI/180.0;  // 5° hysteresis
        // W (lên):  sector [-157.5°, -22.5°]
        W->set(ang >= -(D7+(W->down?HY:0)) && ang <= -(D1-(W->down?HY:0)));
        // S (xuống): sector [+22.5°, +157.5°]
        S->set(ang >=  (D1-(S->down?HY:0)) && ang <=  (D7+(S->down?HY:0)));
        // D (phải): sector [-67.5°, +67.5°]
        D->set(ang >= -(D3+(D->down?HY:0)) && ang <=  (D3+(D->down?HY:0)));
        // A (trái): |ang| >= 112.5° (wrap ±180°)
        A->set(ang <= -(D5-(A->down?HY:0)) || ang >= (D5-(A->down?HY:0)));
      } else {
        W->set(false); A->set(false); S->set(false); D->set(false);
      }

      // ---- RIGHT STICK -> chuột (có acceleration) ----
      double rx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX) / STICK_MAX;
      double ry = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY) / STICK_MAX;
      double aimMag = SDL_sqrt(rx*rx + ry*ry);
      if (aimMag > AIM_DEADZONE) {
        aimHeld += dt;
        double scaled  = (aimMag - AIM_DEADZONE) / (1.0 - AIM_DEADZONE);
        double base    = SDL_pow(scaled, AIM_EXPO) * AIM_SPEED;
        double accel   = 1.0 + (AIM_ACCEL - 1.0) * SDL_min(aimHeld / 0.6, 1.0);
        double speed   = base * SDL_min(accel, AIM_ACCEL_MAX);
        double inv = speed / aimMag;
        double dx = rx * inv * dt, dy = ry * inv * dt;
        mx += dx; my += dy;
        if (mx < screen.origin.x) mx = screen.origin.x;
        if (my < screen.origin.y) my = screen.origin.y;
        if (mx > screen.origin.x + screen.size.width  - 1) mx = screen.origin.x + screen.size.width  - 1;
        if (my > screen.origin.y + screen.size.height - 1) my = screen.origin.y + screen.size.height - 1;
        mouseMove(mx, my, dx, dy);
      } else {
        aimHeld = 0.0;
        CGPoint p = currentMouse(); mx = p.x; my = p.y;
      }

      // ---- TRIGGERS -> chuột trái/phải ----
      double rt = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / STICK_MAX;
      double lt = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT)  / STICK_MAX;
      MOUSE_L->set(rt > 0.5);
      MOUSE_R->set(lt > 0.5);

      // ---- nút -> phím ----
      for (auto& bn : btns)
        bn.k->set(SDL_GameControllerGetButton(pad, bn.b));
    }

    usleep(frameUs);
  }

  cleanup();
  restoreInput(); // khôi phục bộ gõ khi thoát
  SDL_GameControllerClose(pad);
  if (g_src) CFRelease(g_src);
  SDL_Quit();
  printf("\nĐã thoát, thả hết phím.\n");
  return 0;
}
