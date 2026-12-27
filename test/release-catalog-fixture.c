/* Metadata fixture: legacy zero init, UTF-8, JSON escaping, and nullable text. */
#include <stdio.h>
#include <stdlib.h>
#include "frei0r.h"

static int initialized;

int f0r_init(void)
{
  initialized = 1;
  puts("plugin initialization diagnostic");
  fflush(stdout);
  return 0;
}

void f0r_deinit(void) { initialized = 0; }

void f0r_get_plugin_info(f0r_plugin_info_t *info)
{
  if (!initialized) abort();
  info->name = "Quoted \"plugin\"";
  info->author = "Auteur \xc3\xa9";
  info->plugin_type = F0R_PLUGIN_TYPE_FILTER;
  info->color_model = F0R_COLOR_MODEL_RGBA8888;
  info->frei0r_version = FREI0R_MAJOR_VERSION;
  info->major_version = 3;
  info->minor_version = 7;
#ifdef INVALID_METADATA
  info->num_params = -1;
#else
  info->num_params = 2;
#endif
  info->explanation = "line 1\nline 2\\path\tcontrol";
}

void f0r_get_param_info(f0r_param_info_t *info, int index)
{
  info->name = index ? "Text" : "Gain";
  info->type = index ? F0R_PARAM_STRING : F0R_PARAM_DOUBLE;
  info->explanation = index ? NULL : "a \"quoted\" value";
}

void f0r_update(f0r_instance_t instance, double time,
                const uint32_t *input, uint32_t *output)
{
  (void)instance;
  (void)time;
  (void)input;
  (void)output;
}
