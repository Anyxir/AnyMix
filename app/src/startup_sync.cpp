#include "startup_sync.h"

#include <cstdio>
#include <cwchar>

namespace {

// Echappement XML (extrait tel quel de main.cpp) : & < > deviennent des
// entites, le reste du chemin est recopie tel quel.
void XmlEscape(wchar_t* dst, int cap, const wchar_t* src) {
  int n = 0;
  if (src == nullptr || cap <= 0) {
    return;
  }
  for (int i = 0; src[i] != 0 && n + 6 < cap; ++i) {
    const wchar_t c = src[i];
    const wchar_t* rep = nullptr;
    if (c == L'&') {
      rep = L"&amp;";
    } else if (c == L'<') {
      rep = L"&lt;";
    } else if (c == L'>') {
      rep = L"&gt;";
    }
    if (rep != nullptr) {
      for (int k = 0; rep[k] != 0 && n + 1 < cap; ++k) {
        dst[n++] = rep[k];
      }
    } else {
      dst[n++] = c;
    }
  }
  dst[n] = 0;
}

// Restitution des entites utilisees par XmlEscape.
void XmlUnescape(wchar_t* dst, int cap, const wchar_t* src) {
  int n = 0;
  if (dst == nullptr || cap <= 0) {
    return;
  }
  for (int i = 0; src[i] != 0 && n + 1 < cap; ++i) {
    const wchar_t* rep = nullptr;
    int len = 0;
    if (src[i] == L'&' && src[i + 1] == L'a' && src[i + 2] == L'm' && src[i + 3] == L'p' && src[i + 4] == L';') {
      rep = L"&";
      len = 5;
    } else if (src[i] == L'&' && src[i + 1] == L'l' && src[i + 2] == L't' && src[i + 3] == L';') {
      rep = L"<";
      len = 4;
    } else if (src[i] == L'&' && src[i + 1] == L'g' && src[i + 2] == L't' && src[i + 3] == L';') {
      rep = L">";
      len = 4;
    }
    if (rep != nullptr) {
      dst[n++] = rep[0];
      i += len - 1;
    } else {
      dst[n++] = src[i];
    }
  }
  dst[n] = 0;
}

}  // namespace

bool StartupNeedsResync(bool cacheMatches, bool taskExists, bool taskCommandMatchesExe, bool runPresent,
                        bool desiredOn) {
  if (!cacheMatches) {
    return true;
  }
  if (desiredOn) {
    // L'état désiré n'est atteint que si la tâche existe vraiment, pointe
    // vers cet exe et si le Run key (secours) est présent.
    return !(taskExists && taskCommandMatchesExe && runPresent);
  }
  // Côté off, tout doit avoir réellement disparu.
  return taskExists || runPresent;
}

bool BuildStartupTaskXml(const wchar_t* account, const wchar_t* exe, wchar_t* buf, int cap) {
  if (account == nullptr || exe == nullptr || buf == nullptr || cap <= 0) {
    return false;
  }
  buf[0] = 0;
  wchar_t escaped[520]{};
  XmlEscape(escaped, static_cast<int>(sizeof(escaped) / sizeof(escaped[0])), exe);
  // %ls, pas %s : avec ce runtime, %s lit un char* étroit et le wide-string
  // UTF-16 s'arrête au premier octet NUL ( UserId -> "A" ), ce que schtasks
  // rejette ensuite en silence.
  const int written =
      swprintf(buf, static_cast<size_t>(cap),
               L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
               L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
               L"  <Triggers><LogonTrigger><Enabled>true</Enabled><UserId>%ls</UserId><Delay>PT0S</Delay>"
               L"</LogonTrigger></Triggers>\r\n"
               L"  <Principals><Principal id=\"Author\"><UserId>%ls</UserId><LogonType>InteractiveToken</LogonType>"
               L"<RunLevel>LeastPrivilege</RunLevel></Principal></Principals>\r\n"
               L"  <Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
               L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
               L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
               L"<AllowHardTerminate>false</AllowHardTerminate>"
               L"<StartWhenAvailable>true</StartWhenAvailable>"
               L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings>\r\n"
               L"  <Actions Context=\"Author\"><Exec><Command>%ls</Command><Arguments>--startup</Arguments>"
               L"</Exec></Actions>\r\n"
               L"</Task>\r\n",
               account, account, escaped);
  if (written < 0) {
    buf[0] = 0;
    return false;
  }
  return true;
}

bool ExtractTaskCommand(const wchar_t* xml, wchar_t* out, int cap) {
  if (xml == nullptr || out == nullptr || cap <= 0) {
    return false;
  }
  out[0] = 0;
  const wchar_t* start = wcsstr(xml, L"<Command>");
  if (start == nullptr) {
    return false;
  }
  start += 9;  // wcslen(L"<Command>")
  const wchar_t* end = wcsstr(start, L"</Command>");
  if (end == nullptr || end <= start) {
    return false;
  }
  const int len = static_cast<int>(end - start);
  wchar_t raw[520]{};
  if (len >= static_cast<int>(sizeof(raw) / sizeof(raw[0]))) {
    return false;
  }
  for (int i = 0; i < len; ++i) {
    raw[i] = start[i];
  }
  raw[len] = 0;
  XmlUnescape(out, cap, raw);
  return out[0] != 0;
}
