#pragma once

/* Build all four views. Call once after display_init(). */
void ui_init();

/* Refresh the visible view from net/power/clock state. Call ~1x per second. */
void ui_tick();

/* Advance usage dashboard -> session -> detail -> help -> usage. Driven by the
 * BOOT button (see buttons.h); the view is not persisted, so a reboot lands
 * back on the dashboard. */
void ui_next_view();
