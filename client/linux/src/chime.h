#pragma once

#include "app.h"

G_BEGIN_DECLS

/** Initializes chime playback/state. Safe to call more than once. */
void app_chime_init(App *app);

/** Clears tracked slot phases (e.g. on logout) so the next session starts silent. */
void app_chime_reset(App *app);

/** Checks slot boundaries against the previous tick and chimes on begin/end. */
void app_chime_check(App *app, GDateTime *now);

/** Releases libcanberra and tracking state. */
void app_chime_cleanup(App *app);

G_END_DECLS
