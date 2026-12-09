// QA harness (dev builds only): replaces SDL's implementation of SDL_OpenURL
// and the file dialog entry points, so a QA run can never open a browser or a
// blocking NSOpenPanel. Outside a QA run they behave exactly like SDL's own
// (same code as SDL3 src/misc/SDL_url.c and src/dialog/SDL_dialog.c).
//
// How: SDL is linked statically with its dynamic-API layer, so the public
// SDL_OpenURL() jumps to SDL_OpenURL_REAL(). Defining the *_REAL functions here
// keeps the linker from pulling SDL_url.c.o / SDL_dialog.c.o (each defines only
// these symbols) and routes every call through this file. If SDL ever adds a
// symbol to those objects the link fails loudly with a duplicate symbol.
#if !defined(SHIBA_RELEASE_IDENTITY)

#include <SDL3/SDL.h>

#include "qa/qa_hooks.hpp"

extern "C" {

bool SDL_SYS_OpenURL(const char* url);
void SDL_SYS_ShowFileDialogWithProperties(SDL_FileDialogType type, SDL_DialogFileCallback callback, void* userdata,
                                          SDL_PropertiesID props);
const char* validate_filters(const SDL_DialogFileFilter* filters, int nfilters);

bool SDL_OpenURL_REAL(const char* url) {
  if (url == nullptr) return SDL_SetError("Parameter '%s' is invalid", "url");
  if (qa::active()) {
    qa::recordOpenUrl(url);
    return true;
  }
  return SDL_SYS_OpenURL(url);
}

void SDL_ShowFileDialogWithProperties_REAL(SDL_FileDialogType type, SDL_DialogFileCallback callback, void* userdata,
                                           SDL_PropertiesID props) {
  if (callback == nullptr) return;
  if (qa::active()) {
    qa::answerFileDialog(static_cast<int>(type), callback, userdata);
    return;
  }
  auto* filters = static_cast<SDL_DialogFileFilter*>(SDL_GetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, nullptr));
  const int nfilters = static_cast<int>(SDL_GetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, -1));
  if (filters != nullptr && nfilters == -1) {
    SDL_SetError("Set filter pointers, but didn't set number of filters (SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER)");
    callback(userdata, nullptr, -1);
    return;
  }
  if (const char* msg = validate_filters(filters, nfilters)) {
    SDL_SetError("Invalid dialog file filters: %s", msg);
    callback(userdata, nullptr, -1);
    return;
  }
  switch (type) {
    case SDL_FILEDIALOG_OPENFILE:
    case SDL_FILEDIALOG_SAVEFILE:
    case SDL_FILEDIALOG_OPENFOLDER:
      SDL_SYS_ShowFileDialogWithProperties(type, callback, userdata, props);
      break;
    default:
      SDL_SetError("Unsupported file dialog type: %d", static_cast<int>(type));
      callback(userdata, nullptr, -1);
      break;
  }
}

void SDL_ShowOpenFileDialog_REAL(SDL_DialogFileCallback callback, void* userdata, SDL_Window* window,
                                 const SDL_DialogFileFilter* filters, int nfilters, const char* default_location,
                                 bool allow_many) {
  const SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, const_cast<SDL_DialogFileFilter*>(filters));
  SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, nfilters);
  SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, window);
  SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, default_location);
  SDL_SetBooleanProperty(props, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN, allow_many);
  SDL_ShowFileDialogWithProperties_REAL(SDL_FILEDIALOG_OPENFILE, callback, userdata, props);
  SDL_DestroyProperties(props);
}

void SDL_ShowSaveFileDialog_REAL(SDL_DialogFileCallback callback, void* userdata, SDL_Window* window,
                                 const SDL_DialogFileFilter* filters, int nfilters, const char* default_location) {
  const SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, const_cast<SDL_DialogFileFilter*>(filters));
  SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, nfilters);
  SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, window);
  SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, default_location);
  SDL_ShowFileDialogWithProperties_REAL(SDL_FILEDIALOG_SAVEFILE, callback, userdata, props);
  SDL_DestroyProperties(props);
}

void SDL_ShowOpenFolderDialog_REAL(SDL_DialogFileCallback callback, void* userdata, SDL_Window* window,
                                   const char* default_location, bool allow_many) {
  const SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, window);
  SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, default_location);
  SDL_SetBooleanProperty(props, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN, allow_many);
  SDL_ShowFileDialogWithProperties_REAL(SDL_FILEDIALOG_OPENFOLDER, callback, userdata, props);
  SDL_DestroyProperties(props);
}

}  // extern "C"

#endif  // !SHIBA_RELEASE_IDENTITY
