// Called only from an explicit Copy button in the DustBuster inspector.
#include <string>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <cstring>
#elif defined(__APPLE__)
#include <ApplicationServices/ApplicationServices.h>
#endif

namespace fbshot {
void copyGrade(const std::string &grade) {
#ifdef _WIN32
  HWND owner = GetActiveWindow();
  if (!owner) owner = GetForegroundWindow();
  DWORD pid = 0;
  GetWindowThreadProcessId(owner, &pid);
  if (!owner || pid != GetCurrentProcessId())
    throw std::runtime_error("Activate the DustBuster window and press Copy again.");
  const std::wstring wide(grade.begin(), grade.end()); // Grade format is ASCII.
  const size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
  HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (!block) throw std::bad_alloc();
  void *dst = GlobalLock(block);
  if (!dst) { GlobalFree(block); throw std::bad_alloc(); }
  std::memcpy(dst, wide.c_str(), bytes);
  GlobalUnlock(block);
  bool copied = false;
  if (OpenClipboard(owner)) {
    copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, block);
    CloseClipboard();
  }
  if (!copied) {
    GlobalFree(block);
    throw std::runtime_error("Clipboard unavailable. Press Copy again.");
  }
#elif defined(__APPLE__)
  PasteboardRef board = nullptr;
  if (PasteboardCreate(kPasteboardClipboard, &board) != noErr || !board)
    throw std::runtime_error("Could not open the clipboard.");
  CFDataRef data = CFDataCreate(nullptr, reinterpret_cast<const UInt8 *>(grade.data()), grade.size());
  const bool copied = data && PasteboardClear(board) == noErr &&
      PasteboardPutItemFlavor(board, reinterpret_cast<PasteboardItemID>(1),
                              CFSTR("public.utf8-plain-text"), data, 0) == noErr;
  if (data) CFRelease(data);
  CFRelease(board);
  if (!copied) throw std::runtime_error("Could not copy the shot grade.");
#else
  (void)grade;
  throw std::runtime_error("Shot-grade copying requires Windows or macOS.");
#endif
}
}
