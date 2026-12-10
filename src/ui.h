/*
 * ui.h - Interactive console user interface: the menus. Validated input
 * comes from input.c and screen output of results from viewer.c;
 * processing is delegated to the session / ops / analysis modules.
 */
#ifndef UI_H
#define UI_H

#include "session.h"

/* Run the interactive main menu. initial_file may be NULL. */
int ui_run(const char *initial_file);

#endif
