#include <windows.h>

// Define our own DLL callback. Otherwise the linker may satisfy the CRT's
// DllMain reference from XInputUap.lib and call XInput's initializer with our
// module handle. Subsystem initialization belongs to the runtime factories,
// outside the loader lock; the CRT still handles global constructors and TLS.
extern "C" BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {
  return TRUE;
}
