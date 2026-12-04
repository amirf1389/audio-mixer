// THE SHELL'S OWN WINDOW (Windows): what PLUG-IN WINDOW opens in AmF X1, and the plug-in window in any VST3 host.
// Every exposed knob is a slider with its own wording ("90° UP", "2.2 s"); a design with AZIMUTH and DISTANCE (CINEMA PAN) also gets a
// round panner: the listener in the middle, the sound a dot to drag (the angle is the azimuth, the distance from the middle the
// distance). Plain Win32 and GDI, drawn into a back buffer; edits go to the host as begin / perform / end edit, and the window follows
// automation at 15 frames a second. pluginterfaces/gui/iplugview.h is not among the kept SDK headers, so the view interface is declared
// here in the SDK's own order (as vst3_host.cpp does for the host side).
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>

#include <atomic>
#include <cmath>
#include <string>
#include <vector>

namespace Steinberg {
struct ViewRect { int32 left = 0, top = 0, right = 0, bottom = 0; };
class IPlugFrame;
class IPlugView : public FUnknown {
 public:
  virtual tresult PLUGIN_API isPlatformTypeSupported(FIDString type) = 0;
  virtual tresult PLUGIN_API attached(void* parent, FIDString type) = 0;
  virtual tresult PLUGIN_API removed() = 0;
  virtual tresult PLUGIN_API onWheel(float distance) = 0;
  virtual tresult PLUGIN_API onKeyDown(char16 key, int16 keyCode, int16 modifiers) = 0;
  virtual tresult PLUGIN_API onKeyUp(char16 key, int16 keyCode, int16 modifiers) = 0;
  virtual tresult PLUGIN_API getSize(ViewRect* size) = 0;
  virtual tresult PLUGIN_API onSize(ViewRect* newSize) = 0;
  virtual tresult PLUGIN_API onFocus(TBool state) = 0;
  virtual tresult PLUGIN_API setFrame(IPlugFrame* frame) = 0;
  virtual tresult PLUGIN_API canResize() = 0;
  virtual tresult PLUGIN_API checkSizeConstraint(ViewRect* rect) = 0;
};
// IPlugView's interface id, as the SDK defines it (5BC32507-D06049EA-A6151B52-2B755B29)
static const TUID kIPlugViewIid = INLINE_UID(0x5BC32507, 0xD06049EA, 0xA6151B52, 0x2B755B29);
}  // namespace Steinberg

namespace amshell {
using namespace Steinberg; using namespace Steinberg::Vst;

class Editor final : public IPlugView {
 public:
  // ctrl: the plug-in's controller (owned by the plug-in, which outlives its view); handler: where edits go (may be null)
  Editor(IEditController* ctrl, IComponentHandler* const* handler, ParamID bypassId) : ctrl_(ctrl), handler_(handler), bypassId_(bypassId) {
    ctrl_->addRef();
    const int32 n = ctrl_->getParameterCount();
    for (int32 i = 0; i < n; ++i) { ParameterInfo pi{}; if (ctrl_->getParameterInfo(i, pi) != kResultOk) continue; Row r; r.id = pi.id; r.title = narrow(pi.title); r.bypass = pi.id == bypassId_;
      if (r.title == "AZIMUTH") az_ = static_cast<int>(rows_.size()); if (r.title == "DISTANCE") dist_ = static_cast<int>(rows_.size()); rows_.push_back(r); }
    pan_ = az_ >= 0 && dist_ >= 0;
    sliders_ = 0; for (std::size_t i = 0; i < rows_.size(); ++i) if (!(pan_ && (static_cast<int>(i) == az_ || static_cast<int>(i) == dist_))) ++sliders_;
    w_ = pan_ ? 820 : 520; h_ = std::max(pan_ ? 420 : 120, 64 + sliders_ * kRow + 20);
  }
  ~Editor() { removed(); ctrl_->release(); }
  tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
    if (std::memcmp(iid, FUnknown_iid, 16) == 0 || std::memcmp(iid, kIPlugViewIid, 16) == 0) { addRef(); *obj = static_cast<IPlugView*>(this); return kResultOk; }
    *obj = nullptr; return kNoInterface;
  }
  uint32 PLUGIN_API addRef() override { return ++refs_; }
  uint32 PLUGIN_API release() override { const uint32 r = --refs_; if (!r) delete this; return r; }
  tresult PLUGIN_API isPlatformTypeSupported(FIDString t) override { return t && std::strcmp(t, "HWND") == 0 ? kResultTrue : kResultFalse; }
  tresult PLUGIN_API attached(void* parent, FIDString t) override {
    if (!parent || hwnd_ || isPlatformTypeSupported(t) != kResultTrue) return kResultFalse;
    registerClass();
    hwnd_ = CreateWindowExW(0, L"AmfShellEditor", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, w_, h_, static_cast<HWND>(parent), nullptr, instance(), this);
    if (!hwnd_) return kResultFalse;
    SetTimer(hwnd_, 1, 66, nullptr); return kResultOk;
  }
  tresult PLUGIN_API removed() override { if (hwnd_) { KillTimer(hwnd_, 1); SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0); DestroyWindow(hwnd_); hwnd_ = nullptr; } return kResultOk; }
  tresult PLUGIN_API onWheel(float) override { return kResultFalse; }
  tresult PLUGIN_API onKeyDown(char16, int16, int16) override { return kResultFalse; }
  tresult PLUGIN_API onKeyUp(char16, int16, int16) override { return kResultFalse; }
  tresult PLUGIN_API getSize(ViewRect* r) override { if (!r) return kInvalidArgument; r->left = 0; r->top = 0; r->right = w_; r->bottom = h_; return kResultOk; }
  tresult PLUGIN_API onSize(ViewRect* r) override { if (r && hwnd_) SetWindowPos(hwnd_, nullptr, 0, 0, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOMOVE); return kResultOk; }
  tresult PLUGIN_API onFocus(TBool) override { return kResultOk; }
  tresult PLUGIN_API setFrame(IPlugFrame*) override { return kResultOk; }
  tresult PLUGIN_API canResize() override { return kResultFalse; }
  tresult PLUGIN_API checkSizeConstraint(ViewRect*) override { return kResultOk; }

 private:
  struct Row { ParamID id = 0; std::string title; bool bypass = false; RECT box{}; };
  static constexpr int kRow = 30;
  static std::string narrow(const TChar* s) { std::string o; for (int i = 0; i < 128 && s[i]; ++i) { const unsigned c = static_cast<unsigned>(s[i]) & 0xffff;
      if (c < 0x80) o += static_cast<char>(c); else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 0x3F)); }
      else { o += static_cast<char>(0xE0 | (c >> 12)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); } } return o; }
  static std::wstring wide(const TChar* s) { std::wstring o; for (int i = 0; i < 128 && s[i]; ++i) o += static_cast<wchar_t>(s[i]); return o; }
  static std::wstring wideOf(const std::string& s) { std::wstring o; for (std::size_t i = 0; i < s.size(); ++i) o += static_cast<wchar_t>(static_cast<unsigned char>(s[i])); return o; }   // titles are ASCII
  static HINSTANCE instance() { HMODULE h = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&Editor::proc), &h); return h; }
  static void registerClass() {
    static bool done = false; if (done) return; WNDCLASSW wc{}; wc.lpfnWndProc = &Editor::proc; wc.hInstance = instance(); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"AmfShellEditor";
    RegisterClassW(&wc); done = true;   // a second register of the same class in the same module fails harmlessly
  }
  static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) { SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams)); return DefWindowProcW(h, m, w, l); }
    auto* e = reinterpret_cast<Editor*>(GetWindowLongPtrW(h, GWLP_USERDATA)); if (!e) return DefWindowProcW(h, m, w, l);
    switch (m) {
      case WM_ERASEBKGND: return 1;
      case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); e->paint(dc); EndPaint(h, &ps); return 0; }
      case WM_TIMER: if (!e->drag_.active) InvalidateRect(h, nullptr, FALSE); return 0;
      case WM_LBUTTONDOWN: SetCapture(h); e->press(GET_X_LPARAM(l), GET_Y_LPARAM(l), (w & MK_CONTROL) != 0); return 0;
      case WM_LBUTTONDBLCLK: return 0;
      case WM_MOUSEMOVE: if (e->drag_.active) e->move(GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0;
      case WM_LBUTTONUP: case WM_CAPTURECHANGED: e->releaseDrag(); if (m == WM_LBUTTONUP) ReleaseCapture(); return 0;
      default: return DefWindowProcW(h, m, w, l);
    }
  }
  // ---- edits ----
  void begin(ParamID id) { if (*handler_) (*handler_)->beginEdit(id); }
  void set(ParamID id, double v) { v = std::clamp(v, 0.0, 1.0); ctrl_->setParamNormalized(id, v); if (*handler_) (*handler_)->performEdit(id, v); InvalidateRect(hwnd_, nullptr, FALSE); }
  void end(ParamID id) { if (*handler_) (*handler_)->endEdit(id); }
  struct Drag { bool active = false, pan = false; int row = -1; int x0 = 0; double v0 = 0; } drag_;
  RECT disc() const { const int s = h_ - 104; return RECT{40, 58, 40 + s, 58 + s}; }
  void press(int x, int y, bool reset) {
    if (pan_) { const RECT d = disc(); const double cx = (d.left + d.right) / 2.0, cy = (d.top + d.bottom) / 2.0, rr = (d.right - d.left) / 2.0;
      if (std::hypot(x - cx, y - cy) <= rr + 6) { drag_ = {true, true, -1, 0, 0}; begin(rows_[az_].id); begin(rows_[dist_].id); move(x, y); return; } }
    for (std::size_t i = 0; i < rows_.size(); ++i) { const RECT& b = rows_[i].box; if (x < b.left || x > b.right || y < b.top || y > b.bottom) continue;
      const ParamID id = rows_[i].id;
      if (rows_[i].bypass) { begin(id); set(id, ctrl_->getParamNormalized(id) >= 0.5 ? 0.0 : 1.0); end(id); return; }
      if (reset) { ParameterInfo pi{}; for (int32 k = 0; k < ctrl_->getParameterCount(); ++k) if (ctrl_->getParameterInfo(k, pi) == kResultOk && pi.id == id) { begin(id); set(id, pi.defaultNormalizedValue); end(id); } return; }   // Ctrl+click: back to the default
      drag_ = {true, false, static_cast<int>(i), x, ctrl_->getParamNormalized(id)}; begin(id); move(x, y); return; }
  }
  void move(int x, int y) {
    if (drag_.pan) { const RECT d = disc(); const double cx = (d.left + d.right) / 2.0, cy = (d.top + d.bottom) / 2.0, rr = (d.right - d.left) / 2.0;
      const double dx = x - cx, dy = y - cy; const double ang = std::atan2(dx, -dy) * 180.0 / 3.14159265358979;   // 0 = front (up), +90 = right
      set(rows_[az_].id, 0.5 + ang / 360.0); set(rows_[dist_].id, std::min(1.0, std::hypot(dx, dy) / rr)); return; }
    if (drag_.row < 0) return; const RECT& b = rows_[static_cast<std::size_t>(drag_.row)].box; const RECT tr = track(b);
    set(rows_[static_cast<std::size_t>(drag_.row)].id, (x - tr.left) / static_cast<double>(std::max<LONG>(1, tr.right - tr.left)));
  }
  void releaseDrag() { if (!drag_.active) return; if (drag_.pan) { end(rows_[az_].id); end(rows_[dist_].id); } else if (drag_.row >= 0) end(rows_[static_cast<std::size_t>(drag_.row)].id); drag_ = {}; }
  static RECT track(const RECT& b) { return RECT{b.left + 130, b.top + 11, b.right - 110, b.top + 19}; }
  // ---- drawing ----
  std::wstring valueText(ParamID id) { String128 s{}; if (ctrl_->getParamStringByValue(id, ctrl_->getParamNormalized(id), s) == kResultOk) return wide(s); return L""; }
  void paint(HDC out) {
    RECT all{0, 0, w_, h_}; HDC dc = CreateCompatibleDC(out); HBITMAP bm = CreateCompatibleBitmap(out, w_, h_); HGDIOBJ oldBm = SelectObject(dc, bm);
    HBRUSH bg = CreateSolidBrush(RGB(16, 18, 22)); FillRect(dc, &all, bg); DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);
    HFONT title = CreateFontW(-18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"), small = CreateFontW(-12, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HGDIOBJ oldF = SelectObject(dc, title); SetTextColor(dc, RGB(245, 165, 36)); RECT tr{24, 12, w_ - 24, 36}; DrawTextW(dc, L"AMFB AUDIO", -1, &tr, DT_LEFT | DT_SINGLELINE);
    SetTextColor(dc, RGB(156, 151, 141)); SelectObject(dc, small); DrawTextW(dc, L"drag a slider · Ctrl+click: back to the default", -1, &tr, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
    int x0 = 24;
    if (pan_) { paintDisc(dc, small); x0 = disc().right + 44; }
    int y = 52;
    for (std::size_t i = 0; i < rows_.size(); ++i) {
      if (pan_ && (static_cast<int>(i) == az_ || static_cast<int>(i) == dist_)) continue;
      Row& r = rows_[i]; r.box = RECT{x0, y, w_ - 20, y + kRow - 2}; const double v = ctrl_->getParamNormalized(r.id);
      SetTextColor(dc, RGB(201, 197, 188)); RECT lab{r.box.left, r.box.top, r.box.left + 124, r.box.bottom}; DrawTextW(dc, wideOf(r.title).c_str(), -1, &lab, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      if (r.bypass) { const bool on = v >= 0.5; RECT btn{r.box.left + 130, r.box.top + 4, r.box.left + 210, r.box.bottom - 4}; HBRUSH b = CreateSolidBrush(on ? RGB(255, 74, 58) : RGB(42, 45, 53)); FillRect(dc, &btn, b); DeleteObject(b);
        SetTextColor(dc, on ? RGB(0, 0, 0) : RGB(201, 197, 188)); DrawTextW(dc, on ? L"BYPASSED" : L"ACTIVE", -1, &btn, DT_CENTER | DT_VCENTER | DT_SINGLELINE); }
      else { const RECT t = track(r.box); HBRUSH b = CreateSolidBrush(RGB(42, 45, 53)); FillRect(dc, &t, b); DeleteObject(b);
        RECT fill = t; fill.right = t.left + static_cast<LONG>(std::lround(v * (t.right - t.left))); HBRUSH f = CreateSolidBrush(RGB(245, 165, 36)); FillRect(dc, &fill, f);
        RECT knob{fill.right - 4, t.top - 6, fill.right + 4, t.bottom + 6}; FillRect(dc, &knob, f); DeleteObject(f);
        SetTextColor(dc, RGB(243, 241, 236)); RECT val{t.right + 10, r.box.top, r.box.right, r.box.bottom}; DrawTextW(dc, valueText(r.id).c_str(), -1, &val, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); }
      y += kRow;
    }
    BitBlt(out, 0, 0, w_, h_, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldF); DeleteObject(title); DeleteObject(small); SelectObject(dc, oldBm); DeleteObject(bm); DeleteDC(dc);
  }
  void paintDisc(HDC dc, HFONT small) {
    const RECT d = disc(); const int cx = (d.left + d.right) / 2, cy = (d.top + d.bottom) / 2, rr = (d.right - d.left) / 2;
    HBRUSH face = CreateSolidBrush(RGB(24, 27, 33)); HPEN ring = CreatePen(PS_SOLID, 1, RGB(58, 62, 72)); HGDIOBJ ob = SelectObject(dc, face), op = SelectObject(dc, ring);
    for (int k = 4; k >= 1; --k) { const int r = rr * k / 4; Ellipse(dc, cx - r, cy - r, cx + r, cy + r); }
    MoveToEx(dc, cx - rr, cy, nullptr); LineTo(dc, cx + rr, cy); MoveToEx(dc, cx, cy - rr, nullptr); LineTo(dc, cx, cy + rr);
    SelectObject(dc, GetStockObject(NULL_BRUSH));
    SelectObject(dc, small); SetTextColor(dc, RGB(156, 151, 141));
    RECT f{cx - 60, d.top - 18, cx + 60, d.top - 2}; DrawTextW(dc, L"FRONT", -1, &f, DT_CENTER | DT_SINGLELINE);
    RECT b{cx - 60, d.bottom + 2, cx + 60, d.bottom + 18}; DrawTextW(dc, L"BEHIND", -1, &b, DT_CENTER | DT_SINGLELINE);
    RECT lft{d.left - 20, cy - 8, d.left + 20, cy + 8}; DrawTextW(dc, L"L", -1, &lft, DT_CENTER | DT_SINGLELINE); RECT rgt{d.right - 20, cy - 8, d.right + 20, cy + 8}; DrawTextW(dc, L"R", -1, &rgt, DT_CENTER | DT_SINGLELINE);
    HBRUSH you = CreateSolidBrush(RGB(201, 197, 188)); SelectObject(dc, you); SelectObject(dc, GetStockObject(NULL_PEN)); Ellipse(dc, cx - 7, cy - 7, cx + 7, cy + 7);
    const double az = (ctrl_->getParamNormalized(rows_[az_].id) - 0.5) * 2 * 3.14159265358979, dv = ctrl_->getParamNormalized(rows_[dist_].id);
    const int px = cx + static_cast<int>(std::lround(std::sin(az) * dv * rr)), py = cy - static_cast<int>(std::lround(std::cos(az) * dv * rr));
    HPEN line = CreatePen(PS_SOLID, 2, RGB(245, 165, 36)); SelectObject(dc, line); MoveToEx(dc, cx, cy, nullptr); LineTo(dc, px, py);
    HBRUSH dot = CreateSolidBrush(RGB(245, 165, 36)); SelectObject(dc, dot); Ellipse(dc, px - 11, py - 11, px + 11, py + 11);
    SetTextColor(dc, RGB(243, 241, 236)); RECT txt{d.left, d.bottom + 20, d.right, d.bottom + 38};
    const std::wstring s = valueText(rows_[az_].id) + L"  ·  " + valueText(rows_[dist_].id); DrawTextW(dc, s.c_str(), -1, &txt, DT_CENTER | DT_SINGLELINE);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(face); DeleteObject(ring); DeleteObject(you); DeleteObject(line); DeleteObject(dot);
  }
  IEditController* ctrl_; IComponentHandler* const* handler_; ParamID bypassId_; std::vector<Row> rows_; int az_ = -1, dist_ = -1, sliders_ = 0; bool pan_ = false;
  int w_ = 520, h_ = 300; HWND hwnd_ = nullptr; std::atomic<uint32> refs_{1};
};
}  // namespace amshell
#endif
