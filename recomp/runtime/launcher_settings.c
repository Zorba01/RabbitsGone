#include "launcher.h"
#include "version.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <limits.h>
#else
#include <limits.h>
#include <unistd.h>
#endif

void launcher_defaults(LauncherSettings *s) {
  memset(s, 0, sizeof *s);
  strcpy(s->scale, "5/2");
  strcpy(s->aspect, "16:9");
  strcpy(s->vsync, "on");
  strcpy(s->attachment, "nunchuk");
  s->shader_cache = 1;
  s->volume = 100;
  s->show_fps = 1;
  strcpy(s->audio_buffer, "150");
  strcpy(s->pack_tier, "Off");
  s->save_backups = 1;
}

int launcher_app_folder(char *folder, size_t size) {
#ifdef _WIN32
  DWORD got = GetModuleFileNameA(0, folder, (DWORD)size);
  if (!got || got >= size) return 0;
#elif defined(__APPLE__)
  uint32_t length = (uint32_t)size;
  if (_NSGetExecutablePath(folder, &length)) return 0;
#else
  ssize_t got = readlink("/proc/self/exe", folder, size - 1);
  if (got <= 0) return 0;
  folder[got] = 0;
#endif
  char *slash = strrchr(folder, '/');
  char *back = strrchr(folder, '\\');
  if (back > slash) slash = back;
  if (!slash) return 0;
  *slash = 0;
  return 1;
}

static int settings_path(char *path, size_t size) {
  char folder[512];
  if (!launcher_app_folder(folder, sizeof folder)) return 0;
  snprintf(path, size, "%s/%s", folder, LAUNCHER_SETTINGS_FILE);
  return 1;
}

static void copy_word(char *to, size_t size, const char *from) {
  snprintf(to, size, "%s", from);
}

static int truth(const char *value) {
  return !strcmp(value, "yes") || !strcmp(value, "true") || !strcmp(value, "1") || !strcmp(value, "on");
}

void launcher_load(LauncherSettings *s) {
  char path[600], line[700];
  launcher_defaults(s);
  if (!settings_path(path, sizeof path)) return;
  FILE *file = fopen(path, "rb");
  if (!file) return;
  while (fgets(line, sizeof line, file)) {
    char *key = line, *value = strchr(line, '=');
    if (*key == '#' || *key == '[' || !value) continue;
    *value++ = 0;
    while (isspace((unsigned char)*key)) key++;
    for (char *end = key + strlen(key); end > key && isspace((unsigned char)end[-1]);) *--end = 0;
    while (isspace((unsigned char)*value)) value++;
    for (char *end = value + strlen(value); end > value && isspace((unsigned char)end[-1]);) *--end = 0;
    if (!strcmp(key, "scale")) copy_word(s->scale, sizeof s->scale, value);
    else if (!strcmp(key, "aspect")) copy_word(s->aspect, sizeof s->aspect, value);
    else if (!strcmp(key, "vsync")) copy_word(s->vsync, sizeof s->vsync, value);
    else if (!strcmp(key, "attachment")) copy_word(s->attachment, sizeof s->attachment, value);
    else if (!strcmp(key, "fullscreen")) s->fullscreen = truth(value);
    else if (!strcmp(key, "shader_cache")) s->shader_cache = truth(value);
    else if (!strcmp(key, "save_backups")) s->save_backups = truth(value);
    else if (!strcmp(key, "auto_play")) s->auto_play = truth(value);
    else if (!strcmp(key, "show_fps")) s->show_fps = truth(value);
    else if (!strcmp(key, "audio_buffer")) copy_word(s->audio_buffer, sizeof s->audio_buffer, value);
    else if (!strcmp(key, "volume")) s->volume = atoi(value);
    else if (!strcmp(key, "enhanced_pack")) copy_word(s->pack_tier, sizeof s->pack_tier, value);
    else if (!strcmp(key, "texture_pack")) copy_word(s->texture_pack, sizeof s->texture_pack, value);
    else if (!strcmp(key, "last_folder")) copy_word(s->last_folder, sizeof s->last_folder, value);
  }
  fclose(file);
  if (s->volume < 0) s->volume = 0;
  if (s->volume > 200) s->volume = 200;
}

int launcher_save(const LauncherSettings *s) {
  char path[600];
  if (!settings_path(path, sizeof path)) return 0;
  FILE *file = fopen(path, "wb");
  if (!file) return 0;
  fprintf(file,
          "# " APP_NAME " " APP_VERSION " settings. The launcher writes this file; the program reads it when it starts.\n"
          "scale = %s\n"
          "aspect = %s\n"
          "vsync = %s\n"
          "attachment = %s\n"
          "fullscreen = %s\n"
          "shader_cache = %s\n"
          "volume = %d\n"
          "show_fps = %s\n"
          "audio_buffer = %s\n"
          "save_backups = %s\n"
          "auto_play = %s\n"
          "enhanced_pack = %s\n"
          "texture_pack = %s\n"
          "last_folder = %s\n",
          s->scale, s->aspect, s->vsync, s->attachment, s->fullscreen ? "yes" : "no", s->shader_cache ? "yes" : "no",
          s->volume, s->show_fps ? "yes" : "no", s->audio_buffer, s->save_backups ? "yes" : "no", s->auto_play ? "yes" : "no", s->pack_tier, s->texture_pack, s->last_folder);
  return fclose(file) == 0;
}

void launcher_apply_env(const LauncherSettings *s) {
  char number[16];
  setenv("WII_RECOMP_SCALE", s->scale, 0);
  setenv("WII_RECOMP_ASPECT", s->aspect, 0);
  snprintf(number, sizeof number, "%d", s->volume);
  setenv("WII_RECOMP_VOLUME", number, 0);
  setenv("WII_RECOMP_FPS", s->show_fps ? "1" : "0", 0);
  setenv("WII_RECOMP_AUDIO_BUFFER", s->audio_buffer, 0);
  if (s->fullscreen) setenv("WII_RECOMP_FULLSCREEN", "1", 0);
  if (!s->shader_cache) setenv("WII_RECOMP_NO_SHADER_CACHE", "1", 0);
  if (!strcmp(s->vsync, "off")) setenv("WII_RECOMP_PRESENT", "immediate", 0);
  else if (!strcmp(s->vsync, "mailbox")) setenv("WII_RECOMP_PRESENT", "mailbox", 0);
  setenv("WII_RECOMP_ATTACHMENT", s->attachment, 0);
  if (!s->texture_pack[0] && strcmp(s->pack_tier, "Off")) {
    char folder[512], pack[600];
    if (launcher_app_folder(folder, sizeof folder)) {
      snprintf(pack, sizeof pack, "%s/texture-pack/%s", folder, s->pack_tier);
      setenv("WII_RECOMP_TEXTURE_PACK", pack, 0);
    }
  }
  if (s->texture_pack[0]) setenv("WII_RECOMP_TEXTURE_PACK", s->texture_pack, 0);
}
