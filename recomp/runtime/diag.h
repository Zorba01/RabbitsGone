// Bug reports: a watchdog that notices the game has stopped showing pictures and writes a
// report on its own, and the same report on demand (F8 in the game, or the launcher's
// "Create bug report"). It all lands in diagnostics\ beside the program as a folder and a
// zip. Nothing from the game's disc goes in: only text, the settings and a screenshot.
#pragma once
#include <stdio.h>

void diag_frame(void);                    // A picture was shown: the game is alive.
void diag_start(void);                    // Starts the watchdog, once. Safe to call again.
void diag_report(const char *reason, int open_folder);  // Writes the report now, from any thread.
void diag_request_report(void);           // The same on a thread of its own, for a key press: opens the folder.
