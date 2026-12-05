// Exercises compatibility exports on the Windows CI host, not on an Xbox.
#include <rex/platform/uwp_kernel.h>
#include <cstdio>

static void* protected_page;
static volatile LONG faults_handled;
static LONG CALLBACK HandleFault(EXCEPTION_POINTERS* fault) {
  if (fault->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
      fault->ExceptionRecord->ExceptionInformation[1] != reinterpret_cast<ULONG_PTR>(protected_page)) {
    return EXCEPTION_CONTINUE_SEARCH;
  }
  ULONG old_protection;
  if (!VirtualProtectFromApp(protected_page, 4096, PAGE_READWRITE, &old_protection))
    return EXCEPTION_CONTINUE_SEARCH;
  InterlockedIncrement(&faults_handled);
  return EXCEPTION_CONTINUE_EXECUTION;
}
static DWORD WINAPI ThreadBody(void*) { return 1; }

int main() {
  std::puts("Starting unpackaged Windows-host kernel compatibility probe.");
  std::fflush(stdout);
  try {
    const auto& api = rex::platform::uwp::Kernel();
    protected_page = VirtualAllocFromApp(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READONLY);
    if (!protected_page) return 1;
    void* handler = api.add_exception(1, HandleFault);
    if (!handler) return 2;
    *static_cast<volatile unsigned char*>(protected_page) = 42;
    if (faults_handled != 1 || *static_cast<volatile unsigned char*>(protected_page) != 42) return 3;
    if (!api.remove_exception(handler)) return 4;
    VirtualFree(protected_page, 0, MEM_RELEASE);
    HANDLE event = CreateEventExW(nullptr, nullptr, CREATE_EVENT_MANUAL_RESET, EVENT_ALL_ACCESS);
    if (!event || !api.pulse(event)) return 5;
    CloseHandle(event);
    HANDLE thread = CreateThread(nullptr, 0, ThreadBody, nullptr, CREATE_SUSPENDED, nullptr);
    if (!thread || !api.terminate(thread, 42)) return 6;
    if (WaitForSingleObjectEx(thread, 5000, FALSE) != WAIT_OBJECT_0) return 7;
    DWORD exit_code;
    if (!GetExitCodeThread(thread, &exit_code) || exit_code != 42) return 8;
    CloseHandle(thread);
    std::puts("Windows host only: memory fault resumed, handler removed, event pulsed, thread terminated and joined.");
    return 0;
  } catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 9;
  }
}
