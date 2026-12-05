#include "platform.h"

#include <cstdlib>

#if defined(_WIN32)
#include <winapifamily.h>
#endif

#if defined(_WIN32) && WINAPI_FAMILY == WINAPI_FAMILY_APP
#include <winrt/Windows.Storage.h>
#else
#include <rex/filesystem.h>
#endif

namespace ssf2t {

std::filesystem::path PortFolder() {
#if defined(_WIN32) && WINAPI_FAMILY == WINAPI_FAMILY_APP
  // Packaged game files, save data and logs share the app's writable local storage.
  const auto root = winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path();
  return std::filesystem::path(root.c_str());
#else
#if !defined(_WIN32)
  // An AppImage runs from a read-only mount that is gone once it exits.
  if (const char* appimage = std::getenv("APPIMAGE"); appimage && *appimage) {
    return std::filesystem::path(appimage).parent_path();
  }
#endif
  return rex::filesystem::GetExecutableFolder();
#endif
}

}  // namespace ssf2t
