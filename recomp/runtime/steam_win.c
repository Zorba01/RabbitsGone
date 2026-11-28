// "Add to Steam": writes Rabbits Gone into Steam's shortcuts.vdf as a non-Steam game, with
// the artwork in the sizes Steam's library expects. Windows only for now.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "launcher.h"
#include "version.h"

static unsigned crc32_of(const char *text) {
  unsigned crc = 0xFFFFFFFFu;
  for (; *text; text++) {
    crc ^= (unsigned char)*text;
    for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}

static int steam_running(void) {
  PROCESSENTRY32 entry = {sizeof entry};
  HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  int found = 0;
  if (all == INVALID_HANDLE_VALUE) return 0;
  for (BOOL more = Process32First(all, &entry); more; more = Process32Next(all, &entry))
    if (!_stricmp(entry.szExeFile, "steam.exe")) found = 1;
  CloseHandle(all);
  return found;
}

static int steam_folder(char *out, DWORD size) {
  HKEY key;
  DWORD length = size;
  if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", 0, KEY_READ, &key) != ERROR_SUCCESS) return 0;
  int ok = RegQueryValueExA(key, "SteamPath", 0, 0, (BYTE *)out, &length) == ERROR_SUCCESS;
  RegCloseKey(key);
  for (char *c = out; ok && *c; c++)
    if (*c == '/') *c = '\\';
  return ok;
}

typedef struct { char *data; size_t size, capacity; } Buffer;

static void put(Buffer *b, const void *bytes, size_t count) {
  if (b->size + count > b->capacity) {
    b->capacity = (b->size + count) * 2 + 256;
    b->data = realloc(b->data, b->capacity);
  }
  memcpy(b->data + b->size, bytes, count);
  b->size += count;
}
static void put_byte(Buffer *b, char value) { put(b, &value, 1); }
static void put_text(Buffer *b, const char *text) { put(b, text, strlen(text) + 1); }
static void put_string(Buffer *b, const char *name, const char *value) { put_byte(b, 1), put_text(b, name), put_text(b, value); }
static void put_number(Buffer *b, const char *name, unsigned value) { put_byte(b, 2), put_text(b, name), put(b, &value, 4); }

static int count_entries(const char *data, size_t size) {
  static const char needle[] = "\x01" "appname";  // The name's case differs between Steam versions.
  int count = 0;
  for (size_t i = 0; i + 8 < size; i++)
    if (data[i] == 1 && !_strnicmp(data + i + 1, "appname", 7) && data[i + 8] == 0) count++;
  (void)needle;
  return count;
}

static int copy_art(const char *from_folder, const char *grid, const char *file, const char *to_name) {
  char from[MAX_PATH], to[MAX_PATH];
  snprintf(from, sizeof from, "%s\\steam-art\\%s", from_folder, file);
  snprintf(to, sizeof to, "%s\\%s", grid, to_name);
  return CopyFileA(from, to, FALSE);
}

static int add_for_user(const char *app_folder, const char *config, const char *exe, const char *options, unsigned appid) {
  char path[MAX_PATH], backup[MAX_PATH], grid[MAX_PATH], icon[MAX_PATH], quoted[MAX_PATH + 4], start[MAX_PATH + 4], name[48];
  Buffer b = {0};
  snprintf(path, sizeof path, "%s\\shortcuts.vdf", config);
  snprintf(backup, sizeof backup, "%s\\shortcuts.vdf.rabbitsgone-backup", config);
  snprintf(grid, sizeof grid, "%s\\grid", config);
  snprintf(icon, sizeof icon, "%s\\steam-art\\icon_256.png", app_folder);
  snprintf(quoted, sizeof quoted, "\"%s\"", exe);
  snprintf(start, sizeof start, "\"%s\"", app_folder);

  FILE *file = fopen(path, "rb");
  int index = 0;
  if (file) {
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *old = malloc(length > 0 ? length : 1);
    if (!old || fread(old, 1, length, file) != (size_t)length) { fclose(file); free(old); return 0; }
    fclose(file);
    CopyFileA(path, backup, TRUE);
    for (long i = 0; i + 14 < length; i++)
      if (!_strnicmp(old + i, APP_NAME, strlen(APP_NAME))) { free(old); return 2; }  // Already in the list.
    if (length < 2 || old[length - 1] != 8 || old[length - 2] != 8) { free(old); return 0; }
    index = count_entries(old, length);
    put(&b, old, length - 2);
    free(old);
  } else {
    put_byte(&b, 0), put_text(&b, "shortcuts");
  }
  snprintf(name, sizeof name, "%d", index);
  put_byte(&b, 0), put_text(&b, name);
  put_number(&b, "appid", appid);
  put_string(&b, "AppName", APP_NAME);
  put_string(&b, "Exe", quoted);
  put_string(&b, "StartDir", start);
  put_string(&b, "icon", icon);
  put_string(&b, "ShortcutPath", "");
  put_string(&b, "LaunchOptions", options);
  put_number(&b, "IsHidden", 0);
  put_number(&b, "AllowDesktopConfig", 1);
  put_number(&b, "AllowOverlay", 1);
  put_number(&b, "OpenVR", 0);
  put_number(&b, "Devkit", 0);
  put_string(&b, "DevkitGameID", "");
  put_number(&b, "LastPlayTime", 0);
  put_byte(&b, 0), put_text(&b, "tags"), put_byte(&b, 8);
  put_byte(&b, 8);
  put_byte(&b, 8), put_byte(&b, 8);

  CreateDirectoryA(config, 0);
  file = fopen(path, "wb");
  int ok = file && fwrite(b.data, 1, b.size, file) == b.size;
  if (file) fclose(file);
  free(b.data);
  if (!ok) return 0;

  CreateDirectoryA(grid, 0);
  char target[64];
  snprintf(target, sizeof target, "%u.png", appid), copy_art(app_folder, grid, "grid_landscape_920x430.png", target);
  snprintf(target, sizeof target, "%up.png", appid), copy_art(app_folder, grid, "grid_portrait_600x900.png", target);
  snprintf(target, sizeof target, "%u_hero.png", appid), copy_art(app_folder, grid, "hero_1920x620.png", target);
  snprintf(target, sizeof target, "%u_logo.png", appid), copy_art(app_folder, grid, "logo_1280x720.png", target);
  snprintf(target, sizeof target, "%u_icon.png", appid), copy_art(app_folder, grid, "icon_256.png", target);
  return 1;
}

// Returns 1 if added, 2 if it was there already, 0 on failure; `message` says what happened.
int steam_add_shortcut(const char *app_folder, const char *exe, const char *game_file, char *message, size_t size) {
  char steam[MAX_PATH], users[MAX_PATH], pattern[MAX_PATH], options[MAX_PATH + 8] = "", seed[2 * MAX_PATH];
  WIN32_FIND_DATAA data;
  int added = 0, present = 0;
  if (!steam_folder(steam, sizeof steam)) {
    snprintf(message, size, "Steam was not found on this PC. Install and start it once, then try again.");
    return 0;
  }
  if (steam_running()) {
    snprintf(message, size, "Steam is open, and it would overwrite the change. Close Steam completely (Steam menu, Exit), then press this again.");
    return 0;
  }
  if (game_file && game_file[0]) snprintf(options, sizeof options, "\"%s\"", game_file);
  snprintf(seed, sizeof seed, "\"%s\"%s", exe, APP_NAME);
  unsigned appid = crc32_of(seed) | 0x80000000u;
  snprintf(users, sizeof users, "%s\\userdata", steam);
  snprintf(pattern, sizeof pattern, "%s\\*", users);
  HANDLE found = FindFirstFileA(pattern, &data);
  if (found != INVALID_HANDLE_VALUE) {
    do {
      char config[MAX_PATH];
      if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || data.cFileName[0] < '1' || data.cFileName[0] > '9') continue;
      snprintf(config, sizeof config, "%s\\%s\\config", users, data.cFileName);
      int result = add_for_user(app_folder, config, exe, options, appid);
      if (result == 1) added++;
      else if (result == 2) present++;
    } while (FindNextFileA(found, &data));
    FindClose(found);
  }
  if (added) {
    snprintf(message, size, "Added to Steam. Start Steam and look in your library under Non-Steam games (or the Games list).");
    return 1;
  }
  if (present) {
    snprintf(message, size, "Rabbits Gone is already in your Steam library.");
    return 2;
  }
  snprintf(message, size, "Could not write Steam's shortcut list. Start Steam once and sign in, then try again.");
  return 0;
}
