/* Print the metadata exposed by every plugin in a linked frei0r bundle. */
#include <frei0r/bundle.h>
#include <inttypes.h>
#include <stdio.h>

static void json_string(const char *text)
{
  if (!text) {
    fputs("null", stdout);
    return;
  }
  putchar('"');
  for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
    if (*p == '"' || *p == '\\')
      putchar('\\');
    if (*p < 0x20)
      printf("\\u%04x", (unsigned int)*p);
    else
      putchar(*p);
  }
  putchar('"');
}

static int print_plugin(const f0r_plugin_descriptor_t *plugin, size_t index)
{
  f0r_plugin_info_t info = {0};
  if (!plugin || !plugin->id ||
      plugin->descriptor_version != F0R_PLUGIN_DESCRIPTOR_VERSION ||
      plugin->descriptor_size < F0R_PLUGIN_DESCRIPTOR_SIZE ||
      f0r_bundle_plugin_by_id(plugin->id) != plugin)
    return 0;

  /* Match the registry contract. Some plugins return zero from a no-op init. */
  plugin->init();
  plugin->get_plugin_info(&info);
  if (!info.name || info.num_params < 0) {
    plugin->deinit();
    return 0;
  }

  printf("{\"index\":%zu,\"id\":", index);
  json_string(plugin->id);
  fputs(",\"name\":", stdout);
  json_string(info.name);
  fputs(",\"author\":", stdout);
  json_string(info.author);
  fputs(",\"explanation\":", stdout);
  json_string(info.explanation);
  printf(",\"descriptor_version\":%" PRIu32
         ",\"descriptor_size\":%" PRIu32
         ",\"plugin_type\":%d,\"color_model\":%d"
         ",\"frei0r_version\":%d,\"major_version\":%d,\"minor_version\":%d"
         ",\"update\":%s,\"update2\":%s,\"num_params\":%d,\"parameters\":[",
         plugin->descriptor_version, plugin->descriptor_size,
         info.plugin_type, info.color_model, info.frei0r_version,
         info.major_version, info.minor_version, plugin->update ? "true" : "false",
         plugin->update2 ? "true" : "false", info.num_params);

  for (int i = 0; i < info.num_params; ++i) {
    f0r_param_info_t param = {0};
    plugin->get_param_info(&param, i);
    if (i)
      putchar(',');
    printf("{\"index\":%d,\"type\":%d,\"name\":", i, param.type);
    json_string(param.name);
    fputs(",\"explanation\":", stdout);
    json_string(param.explanation);
    putchar('}');
  }
  fputs("]}", stdout);
  plugin->deinit();
  return 1;
}

int main(void)
{
  size_t count = f0r_bundle_plugin_count();
#define JSON_ENUM(value) "\"" #value "\":%d"
  printf("{\"schema_version\":1,\"enum_values\":{"
         "\"plugin_type\":{" JSON_ENUM(F0R_PLUGIN_TYPE_FILTER) ","
         JSON_ENUM(F0R_PLUGIN_TYPE_SOURCE) "," JSON_ENUM(F0R_PLUGIN_TYPE_MIXER2)
         "," JSON_ENUM(F0R_PLUGIN_TYPE_MIXER3) "},"
         "\"color_model\":{" JSON_ENUM(F0R_COLOR_MODEL_BGRA8888) ","
         JSON_ENUM(F0R_COLOR_MODEL_RGBA8888) "," JSON_ENUM(F0R_COLOR_MODEL_PACKED32) "},"
         "\"parameter_type\":{" JSON_ENUM(F0R_PARAM_BOOL) "," JSON_ENUM(F0R_PARAM_DOUBLE)
         "," JSON_ENUM(F0R_PARAM_COLOR) "," JSON_ENUM(F0R_PARAM_POSITION) ","
         JSON_ENUM(F0R_PARAM_STRING) "}},\"plugins\":[",
         F0R_PLUGIN_TYPE_FILTER, F0R_PLUGIN_TYPE_SOURCE, F0R_PLUGIN_TYPE_MIXER2,
         F0R_PLUGIN_TYPE_MIXER3, F0R_COLOR_MODEL_BGRA8888, F0R_COLOR_MODEL_RGBA8888,
         F0R_COLOR_MODEL_PACKED32, F0R_PARAM_BOOL, F0R_PARAM_DOUBLE,
         F0R_PARAM_COLOR, F0R_PARAM_POSITION, F0R_PARAM_STRING);
#undef JSON_ENUM
  for (size_t i = 0; i < count; ++i) {
    if (i)
      puts(",");
    if (!print_plugin(f0r_bundle_plugin_by_index(i), i)) {
      fprintf(stderr, "Cannot read metadata for bundle plugin %zu\n", i);
      return 1;
    }
  }
  puts("]}");
  return fflush(stdout) == EOF || ferror(stdout);
}
