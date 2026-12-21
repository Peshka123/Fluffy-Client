#ifndef ENGINE_SHARED_PROFILE_IMPORT_H
#define ENGINE_SHARED_PROFILE_IMPORT_H

#include <base/detect.h>
#if defined(CONF_FAMILY_WINDOWS)
#include <cstddef>

extern "C" int windows_pick_game_folder(wchar_t *pOutput, size_t Capacity);
using FProfilePicker = decltype(&windows_pick_game_folder);
extern "C" int fluffy_import_profile(int CfgOnly, FProfilePicker Picker);
extern "C" bool fluffy_profile_nearby();
extern "C" int fluffy_profile_preview(int Source, const char *pMarker, char *pOut, size_t Capacity, FProfilePicker Picker);
extern "C" bool fluffy_profile_approve();
extern "C" bool fluffy_profile_finish();
#endif
#endif
