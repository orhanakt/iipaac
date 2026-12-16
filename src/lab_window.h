#ifndef LAB_WINDOW_H
#define LAB_WINDOW_H
#include "session.h"
#ifdef _WIN32
int lab_window(void *owner, void *font, void *bold, int dpi, Session *session);
#endif
#endif
