#include "testsupport.h"

#include <cwchar>

#include "startup_sync.h"

namespace {

const wchar_t kTaskXml[] =
    L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
    L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
    L"  <Triggers><LogonTrigger><Enabled>true</Enabled><UserId>ANYXIR-PC\\akram</UserId>"
    L"<Delay>PT0S</Delay></LogonTrigger></Triggers>\r\n"
    L"  <Actions Context=\"Author\"><Exec>"
    L"<Command>C:\\AnyProject\\Anymix\\build\\AnyMix.exe</Command>"
    L"<Arguments>--startup</Arguments></Exec></Actions>\r\n"
    L"</Task>\r\n";

}  // namespace

void RunStartupTests() {
  // Vérité du terrain : le cache peut dire « tout va » alors que la tâche a
  // disparu — c'est précisément l'état cassé observé sur la machine.
  Expect(StartupNeedsResync(true, false, false, true, true),
         "cache matches but the scheduled task is gone -> resync");
  Expect(StartupNeedsResync(true, true, false, true, true),
         "task exists but points at another exe -> resync");
  Expect(StartupNeedsResync(true, true, true, false, true), "Run key value missing -> resync");
  Expect(!StartupNeedsResync(true, true, true, true, true), "cache, task, command and Run key agree -> no resync");
  Expect(StartupNeedsResync(false, true, true, true, true), "cache mismatch -> resync");
  Expect(!StartupNeedsResync(true, false, false, false, false), "off and clean -> no resync");
  Expect(StartupNeedsResync(true, true, false, false, false), "off but the task survived -> resync");
  Expect(StartupNeedsResync(true, false, false, true, false), "off but the Run key survived -> resync");

  // Caractérisation du XML de tâche (extraction verbatim de main.cpp).
  wchar_t xml[4096];
  const bool built =
      BuildStartupTaskXml(L"ANYXIR-PC\\akram", L"C:\\AnyProject\\Anymix\\build\\AnyMix.exe", xml, 4096);
  Expect(built, "the startup task XML builds");
  Expect(wcsstr(xml, L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>") != nullptr, "the task XML declares UTF-16");
  Expect(wcsstr(xml, L"<LogonTrigger>") != nullptr, "the task fires at logon");
  Expect(wcsstr(xml, L"<Delay>PT0S</Delay>") != nullptr, "the logon trigger has no delay");
  Expect(wcsstr(xml, L"<UserId>ANYXIR-PC\\akram</UserId>") != nullptr, "the task runs as the signed-in user");
  Expect(wcsstr(xml, L"<Command>C:\\AnyProject\\Anymix\\build\\AnyMix.exe</Command>") != nullptr,
         "the task launches the current exe");
  Expect(wcsstr(xml, L"<Arguments>--startup</Arguments>") != nullptr, "the task launches with --startup");
  Expect(wcsstr(xml, L"</Task>") != nullptr, "the task XML is closed");

  wchar_t escaped[4096];
  BuildStartupTaskXml(L"ANYXIR-PC\\akram", L"C:\\A & B\\AnyMix.exe", escaped, 4096);
  Expect(wcsstr(escaped, L"C:\\A &amp; B\\AnyMix.exe") != nullptr, "special characters are escaped");

  wchar_t tiny[8];
  Expect(!BuildStartupTaskXml(L"ANYXIR-PC\\akram", L"C:\\AnyProject\\Anymix\\build\\AnyMix.exe", tiny, 8),
         "a buffer that is too small is refused");

  // Lecture de la commande réelle depuis le XML rendu par schtasks.
  wchar_t cmd[512];
  Expect(ExtractTaskCommand(kTaskXml, cmd, 512) && wcscmp(cmd, L"C:\\AnyProject\\Anymix\\build\\AnyMix.exe") == 0,
         "the task command is read from the OS XML");
  Expect(ExtractTaskCommand(L"<Task><Actions><Exec><Command>C:\\A &amp; B\\AnyMix.exe</Command></Exec></Actions></Task>",
                            cmd, 512) &&
             wcscmp(cmd, L"C:\\A & B\\AnyMix.exe") == 0,
         "escaped characters in the command are restored");
  Expect(!ExtractTaskCommand(L"<Task></Task>", cmd, 512), "XML without a command is refused");
}
