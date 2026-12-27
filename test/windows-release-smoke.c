/* Exercise a packaged plugin without Visual Studio runtime search paths. */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0602
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "frei0r.h"

typedef int (*init_fn)(void);
typedef void (*deinit_fn)(void);
typedef f0r_instance_t (*construct_fn)(unsigned int, unsigned int);
typedef void (*destruct_fn)(f0r_instance_t);
typedef void (*set_param_fn)(f0r_instance_t, f0r_param_t, int);
typedef void (*update_fn)(f0r_instance_t, double, const uint32_t *, uint32_t *);

int main(int argc, char **argv)
{
  static const wchar_t *debug_crts[] = {
    L"ucrtbased.dll", L"VCRUNTIME140D.dll", L"MSVCP140D.dll"
  };
  const uint8_t input[16] = {
    0, 64, 128, 17, 255, 0, 64, 31,
    128, 255, 0, 127, 64, 128, 255, 255
  };
  const uint8_t expected[16] = {
    128, 160, 192, 17, 255, 128, 160, 31,
    192, 255, 128, 127, 160, 192, 255, 255
  };
  uint32_t inframe[4], outframe[4] = {0};
  double brightness = 0.75;
  HMODULE plugin;
  f0r_instance_t instance;
  init_fn init;
  deinit_fn deinit;
  construct_fn construct;
  destruct_fn destruct;
  set_param_fn set_param;
  update_fn update;
  size_t i;

  if (argc != 2) return 1;
  /* No user directories are added. Already-loaded Windows DLLs remain usable,
   * while even System32 is excluded: hosted runners can install debug CRTs there.
   */
  if (!SetDllDirectoryW(L"")) return 1;
  if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_USER_DIRS)) return 1;
  for (i = 0; i < sizeof(debug_crts) / sizeof(debug_crts[0]); ++i) {
    HMODULE crt = LoadLibraryExW(debug_crts[i], NULL, LOAD_LIBRARY_SEARCH_USER_DIRS);
    if (crt) {
      FreeLibrary(crt);
      fprintf(stderr, "Debug CRT available on the restricted DLL search path: %ls\n", debug_crts[i]);
      return 1;
    }
  }
  plugin = LoadLibraryExA(argv[1], NULL, LOAD_LIBRARY_SEARCH_USER_DIRS);
  if (!plugin) {
    fprintf(stderr, "LoadLibraryEx failed: %lu\n", GetLastError());
    return 1;
  }
  /* MSVC C4191 is expected for Windows' documented GetProcAddress conversion. */
#pragma warning(push)
#pragma warning(disable: 4191)
  init = (init_fn)GetProcAddress(plugin, "f0r_init");
  deinit = (deinit_fn)GetProcAddress(plugin, "f0r_deinit");
  construct = (construct_fn)GetProcAddress(plugin, "f0r_construct");
  destruct = (destruct_fn)GetProcAddress(plugin, "f0r_destruct");
  set_param = (set_param_fn)GetProcAddress(plugin, "f0r_set_param_value");
  update = (update_fn)GetProcAddress(plugin, "f0r_update");
#pragma warning(pop)
  if (!init || !deinit || !construct || !destruct || !set_param || !update) return 1;
  if (!init()) return 1;
  instance = construct(2, 2);
  if (!instance) return 1;
  memcpy(inframe, input, sizeof(input));
  set_param(instance, &brightness, 0);
  update(instance, 0.0, inframe, outframe);
  destruct(instance);
  deinit();
  FreeLibrary(plugin);
  if (memcmp(outframe, expected, sizeof(expected))) {
    fprintf(stderr, "brightness.dll produced unexpected RGBA pixels\n");
    return 1;
  }
  puts("brightness.dll: load, init, construct, set parameter, update, destruct, deinit passed");
  puts("Debug CRTs unavailable; DLL directory search disabled (no user directories)");
  return 0;
}
