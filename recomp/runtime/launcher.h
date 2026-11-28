// The launcher's settings, shared by every platform. The launcher window (launcher_win.c on
// Windows; Linux and Android will bring their own) writes launcher-settings.ini beside the
// program, and the program reads it back at start-up, so playing from the launcher and
// starting the program by hand behave the same. An environment variable already set wins.
#pragma once
#include <stddef.h>

#define LAUNCHER_SETTINGS_FILE "launcher-settings.ini"

typedef struct {
  char scale[8];       // The picture's size against the Wii's: 1, 3/2, 2, 5/2, 3 or 4.
  char aspect[8];      // 16:9 or 4:3.
  char vsync[12];      // on, off or mailbox.
  char attachment[12]; // nunchuk, classic or none.
  int fullscreen;
  int shader_cache;
  int volume;          // A percentage, 0 to 200.
  int show_fps;        // The frame rate in the window title.
  char audio_buffer[8]; // Milliseconds of sound kept ready: 60 to 400. More rides out slow moments.
  int save_backups;    // Copy the saves to SaveBackups when a game starts.
  int auto_play;       // Start the game at once when the program opens; Shift opens the launcher.
  int verbose_log;     // Extra lines in the log (a status line every second), for bug reports.
  char aa[8];          // Anti-aliasing: Off, FXAA, 2x or 4x (multisampling).
  char aniso[8];       // Anisotropic filtering: Off, 2x, 4x, 8x or 16x.
  char last_folder[512];
} LauncherSettings;

void launcher_defaults(LauncherSettings *settings);
int launcher_app_folder(char *folder, size_t size);  // The folder the program is in. 1 if known.
void launcher_load(LauncherSettings *settings);      // Defaults, then the file's changes.
int launcher_save(const LauncherSettings *settings); // 1 if written.
void launcher_apply_env(const LauncherSettings *settings);

#ifdef _WIN32
int launcher_run(int settings_only);  // The launcher window, on its settings tab if asked. Returns when it closes.
// Adds the program to Steam as a non-Steam game, with its artwork (steam_win.c).
int steam_add_shortcut(const char *app_folder, const char *exe, const char *game_file, char *message, size_t size);
#endif
