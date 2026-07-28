/* Dashboard UI matching the clawdmeter-plus usage screen (compact 368x448
 * breakpoint): Tiempos serif title, Styrene percentages/pills/captions on
 * dark rounded panels, usage-colored bars, Clawd pixel logo, and a mono
 * spinner status line. Layout values and palette come from the upstream
 * ui.cpp/theme.h; fonts and logo are vendored bitmaps (see fonts/NOTICE.md).
 * Deliberate deviations: wall-clock reset captions ("Resets 12:20pm", user
 * preference over countdowns) and the title slot permanently shows the clock
 * once NTP syncs (upstream's optional mode).
 *
 * Four views live here, cycled by the BOOT button (buttons.h): this dashboard,
 * the current session, a diagnostics readout, and a legend explaining it. Only
 * one is unhidden at a time. The screen tap is deliberately unbound — brightness moved
 * to the power key — but touch still drives LVGL, which is what scrolls the two
 * text views. */
#include "ui.h"

#include <WiFi.h>
#include <time.h>

#include "display.h"
#include "fonts/fonts.h"
#include "icons/clawd_logo.h"
#include "net.h"
#include "theme.h"

/* Upstream compute_layout(), compact branch */
#define MARGIN 20
/* Upstream is 30. Raised so the header's lowest ink — the "pm" descender at
 * TITLE_Y+57 — clears the first panel by PANEL_GAP, the same 12px that
 * separates the two panels. Leaves a 22px top margin, near MARGIN's 20. */
#define TITLE_Y 16
#define CONTENT_Y 85
#define PANEL_H 130
#define PANEL_GAP 12
#define BAR_Y 48
#define RESET_Y 78
#define CONTENT_W (LCD_H_RES - 2 * MARGIN)

struct Panel {
  lv_obj_t *pct_label;
  lv_obj_t *bar;
  lv_obj_t *caption;
};

/* The dashboard's root. Kept as its own name because the burn-in nudge and the
 * original layout both address it directly. */
static lv_obj_t *view_usage;
static lv_obj_t *lbl_title_clock;
static lv_obj_t *lbl_status;
static Panel session_panel;
static Panel weekly_panel;

/* View 2: the session Claude Code is running right now — model, reasoning
 * effort, context fullness, working directory. Deliberately the same panel
 * furniture as the dashboard with the logo mirrored to the right edge, so the
 * two read as a pair: what the session is, next to what it has spent. */
static lv_obj_t *view_session;
static lv_obj_t *lbl_dir;
static Panel model_panel;
static Panel ctx_panel;

/* View 3: device diagnostics — a task manager for the board itself. Deliberately
 * carries no usage numbers; that is the dashboard's job. Taller than the panel,
 * so the list scrolls by touch drag. */
static lv_obj_t *view_detail;
static lv_obj_t *detail_list;

enum DetailRow {
  ROW_UPTIME = 0,
  ROW_HEAP,
  ROW_PSRAM,
  ROW_CPU,
  ROW_TEMP,
  ROW_WIFI,
  ROW_SSID,
  ROW_BOARD_IP,
  ROW_MAC_IP,
  ROW_STATE,
  ROW_FETCHED,
  ROW_COUNT,
};
static lv_obj_t *detail_values[ROW_COUNT];

/* Styrene is proportional, so a value column cannot be aligned with spaces —
 * each row is a name label at DETAIL_MARGIN and a value label at this fixed x.
 * The two are measured, not guessed: the widest remaining name ("Fetched:") is
 * 122px, so the value column has to clear 134px or the name runs into it — the
 * bug that "Heap min:" (139px) hit. The right edge is equally tight the other
 * way: 148 leaves 208px, just enough for a 14-character IP without triggering
 * the marquee. Renaming or re-padding a row means re-checking both. */
#define DETAIL_MARGIN 12
#define DETAIL_VALUE_X 148
#define DETAIL_ROW_PITCH 34

/* View 4: a legend for view 3. Static text built once at init and never
 * refreshed — it explains what each diagnostic means and what a bad value looks
 * like, so the numbers next door are readable without a datasheet. Too tall for
 * the panel on purpose; it scrolls by touch drag. */
static lv_obj_t *view_help;

enum View { VIEW_USAGE = 0, VIEW_SESSION, VIEW_DETAIL, VIEW_HELP, VIEW_COUNT };
static lv_obj_t *views[VIEW_COUNT];
static uint8_t cur_view = VIEW_USAGE;

static uint32_t tick_count = 0;

/* ---- Status-line animation state (upstream ui_tick_anim port) ---- */
static const char *const spinner_frames[] = {
    "\xC2\xB7", "\xE2\x9C\xBB", "\xE2\x9C\xBD",
    "\xE2\x9C\xB6", "\xE2\x9C\xB3", "\xE2\x9C\xA2",
};
#define SPINNER_COUNT 6
#define SPINNER_PHASES (2 * (SPINNER_COUNT - 1)) /* ping-pong 0..5..0 */
static const uint16_t spinner_ms[SPINNER_COUNT] = {260, 130, 130, 130, 130, 260};
#define ANIM_MSG_MS 4000

static const char *const anim_messages[] = {
    "Accomplishing", "Elucidating", "Perusing",
    "Actioning", "Enchanting", "Philosophising",
    "Actualizing", "Envisioning", "Pondering",
    "Baking", "Finagling", "Pontificating",
    "Booping", "Flibbertigibbeting", "Processing",
    "Brewing", "Forging", "Puttering",
    "Calculating", "Forming", "Puzzling",
    "Cerebrating", "Frolicking", "Reticulating",
    "Channelling", "Generating", "Ruminating",
    "Churning", "Germinating", "Scheming",
    "Clauding", "Hatching", "Schlepping",
    "Coalescing", "Herding", "Shimmying",
    "Cogitating", "Honking", "Shucking",
    "Combobulating", "Hustling", "Simmering",
    "Computing", "Ideating", "Smooshing",
    "Concocting", "Imagining", "Spelunking",
    "Conjuring", "Incubating", "Spinning",
    "Considering", "Inferring", "Stewing",
    "Contemplating", "Jiving", "Sussing",
    "Cooking", "Manifesting", "Synthesizing",
    "Crafting", "Marinating", "Thinking",
    "Creating", "Meandering", "Tinkering",
    "Crunching", "Moseying", "Transmuting",
    "Deciphering", "Mulling", "Unfurling",
    "Deliberating", "Mustering", "Unravelling",
    "Determining", "Musing", "Vibing",
    "Discombobulating", "Noodling", "Wandering",
    "Divining", "Percolating", "Whirring",
    "Doing", "Wibbling",
    "Effecting", "Wizarding",
    "Working", "Wrangling",
};
#define ANIM_MSG_COUNT (sizeof(anim_messages) / sizeof(anim_messages[0]))

static uint32_t anim_last_ms = 0;
static uint8_t anim_spinner_idx = 0;
static uint8_t anim_phase = 0;
static uint8_t anim_msg_idx = 0;
static uint32_t anim_msg_start = 0;

/* Latest state cached by ui_tick() for the fast spinner timer. */
static NetState s_net_state = NetState::WIFI_CONNECTING;
static bool s_have_data = false;
static bool s_active = false;
static bool s_stale = false;

static lv_color_t pct_color(int pct) {
  if (pct >= 80) return THEME_RED;
  if (pct >= 50) return THEME_AMBER;
  return THEME_GREEN;
}

/* Context window the companion measures ctx_pct against — display only, so the
 * caption can read "106k of 200k". Keep in step with CTX_LIMIT in
 * companion/usage_server.py. */
#define CTX_LIMIT_K 200

/* Reasoning effort arrives as the raw level string the status line reports.
 * There are five, so the bar reads them as fifths; an empty string means the
 * model has no effort setting, which is a different thing from "low". */
static const char *const effort_levels[] = {"low", "medium", "high", "xhigh", "max"};
#define EFFORT_COUNT 5

static int effort_index(const char *effort) {
  if (!effort || !*effort) return -1;
  for (int i = 0; i < EFFORT_COUNT; i++)
    if (strcmp(effort, effort_levels[i]) == 0) return i;
  return -1;
}

static int effort_pct(const char *effort) {
  int i = effort_index(effort);
  return i < 0 ? 0 : (i + 1) * 100 / EFFORT_COUNT;
}

static const char *effort_caption(const char *effort) {
  static const char *const captions[EFFORT_COUNT] = {
      "Low effort", "Medium effort", "High effort", "XHigh effort", "Max effort",
  };
  int i = effort_index(effort);
  return i < 0 ? "No effort setting" : captions[i];
}

static Panel make_usage_panel(lv_obj_t *parent, int y, const char *pill_text) {
  Panel p;

  lv_obj_t *panel = lv_obj_create(parent);
  lv_obj_remove_style_all(panel);
  lv_obj_set_pos(panel, MARGIN, y);
  lv_obj_set_size(panel, CONTENT_W, PANEL_H);
  lv_obj_set_style_bg_color(panel, THEME_PANEL, 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(panel, 8, 0);
  lv_obj_set_style_pad_left(panel, 16, 0);
  lv_obj_set_style_pad_right(panel, 16, 0);
  lv_obj_set_style_pad_top(panel, 12, 0);
  lv_obj_set_style_pad_bottom(panel, 12, 0);
  lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_EVENT_BUBBLE);

  p.pct_label = lv_label_create(panel);
  lv_label_set_text(p.pct_label, "---%");
  lv_obj_set_style_text_font(p.pct_label, &font_styrene_48, 0);
  lv_obj_set_style_text_color(p.pct_label, THEME_TEXT, 0);
  lv_obj_set_pos(p.pct_label, 0, 0);

  /* Pill: a padded label with a circular-radius background. Optional — the
   * session view's model panel passes nullptr, because the panel's 296px of
   * inner width is entirely spoken for by the model name at Styrene 48
   * ("Sonnet 4.5" alone is 262px) and a pill would force it to marquee. */
  if (pill_text) {
    lv_obj_t *pill = lv_label_create(panel);
    lv_label_set_text(pill, pill_text);
    lv_obj_set_style_text_font(pill, &font_styrene_28, 0);
    lv_obj_set_style_text_color(pill, THEME_TEXT, 0);
    lv_obj_set_style_bg_color(pill, THEME_BAR_BG, 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_left(pill, 18, 0);
    lv_obj_set_style_pad_right(pill, 18, 0);
    lv_obj_set_style_pad_top(pill, 6, 0);
    lv_obj_set_style_pad_bottom(pill, 6, 0);
    lv_obj_align(pill, LV_ALIGN_TOP_RIGHT, 0, 1);
  }

  p.bar = lv_bar_create(panel);
  lv_obj_set_pos(p.bar, 0, BAR_Y);
  lv_obj_set_size(p.bar, CONTENT_W - 32, 24);
  lv_bar_set_range(p.bar, 0, 100);
  lv_bar_set_value(p.bar, 0, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(p.bar, THEME_BAR_BG, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(p.bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(p.bar, 6, LV_PART_MAIN);
  lv_obj_set_style_bg_color(p.bar, THEME_GREEN, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(p.bar, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(p.bar, 6, LV_PART_INDICATOR);
  lv_obj_add_flag(p.bar, LV_OBJ_FLAG_EVENT_BUBBLE);

  p.caption = lv_label_create(panel);
  lv_label_set_text(p.caption, "---");
  lv_obj_set_style_text_font(p.caption, &font_styrene_28, 0);
  lv_obj_set_style_text_color(p.caption, THEME_DIM, 0);
  lv_obj_set_pos(p.caption, 0, RESET_Y);

  return p;
}

static void tick_status_anim(lv_timer_t *);
static void refresh_views();

/* Every view is a full-screen transparent container pinned at the origin, so
 * they stack and the burn-in nudge can offset all of them identically. */
static lv_obj_t *make_view_root(lv_obj_t *scr) {
  lv_obj_t *v = lv_obj_create(scr);
  lv_obj_remove_style_all(v);
  lv_obj_set_size(v, LCD_H_RES, LCD_V_RES);
  lv_obj_set_pos(v, 0, 0);
  lv_obj_clear_flag(v, LV_OBJ_FLAG_SCROLLABLE);
  return v;
}

void ui_init() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, THEME_BG, 0);
  /* LVGL screens are scrollable by default, which let a drag pan the whole UI
   * around — never intentional, just the default left in place. Off here so the
   * only thing a drag does anywhere is scroll the detail list. */
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  view_usage = make_view_root(scr);
  lv_obj_t *root = view_usage;

  /* Clawd logo, scaled so its ink box matches the clock's digit block: the
   * art's alpha bbox is rows 16-66 (51px) of the 80x80 source, and Tiempos 56
   * digits run cap-top to baseline in 41px, so zoom = 256*41/51. Zoom pivots
   * on the image center, which is why the object sits at (12,1): it puts the
   * scaled ink at x=20 (the panel margin) and y=22, the cap top. Antialias off
   * keeps the pixel art crisp — it resamples to hard edges, no blur. */
  lv_obj_t *logo = lv_img_create(root);
  lv_img_set_src(logo, &clawd_logo_dsc);
  lv_img_set_zoom(logo, 206);
  lv_img_set_antialias(logo, false);
  lv_obj_set_pos(logo, 12, 1);

  /* Title slot shows "Usage" until NTP lands, then becomes the clock. Right
   * edge sits on MARGIN, the same column as the Current/Weekly pills below, so
   * it never shifts as the string narrows; the widest ("12:33pm", ~211px in
   * Tiempos 56) still clears the 80px logo. */
  lbl_title_clock = lv_label_create(root);
  lv_label_set_text(lbl_title_clock, "Usage");
  lv_obj_set_style_text_font(lbl_title_clock, &font_tiempos_56, 0);
  lv_obj_set_style_text_color(lbl_title_clock, THEME_TEXT, 0);
  lv_obj_align(lbl_title_clock, LV_ALIGN_TOP_RIGHT, -MARGIN, TITLE_Y);

  session_panel = make_usage_panel(root, CONTENT_Y, "Current");
  weekly_panel = make_usage_panel(root, CONTENT_Y + PANEL_H + PANEL_GAP, "Weekly");

  lbl_status = lv_label_create(root);
  lv_obj_set_style_text_font(lbl_status, &font_mono_32, 0);
  lv_obj_set_style_text_color(lbl_status, THEME_ACCENT, 0);
  lv_obj_align(lbl_status, LV_ALIGN_BOTTOM_MID, 0, -15);
  lv_label_set_text(lbl_status, "");

  /* ---- View 2: session ---- */
  view_session = make_view_root(scr);

  /* Same logo, mirrored to the right edge. x=276 is the
   * reflection of the dashboard's x=12: the zoom pivots on the object center,
   * so this lands the scaled ink's right edge on 348 — MARGIN in from the far
   * side, exactly where the dashboard's left edge sits at 20. */
  lv_obj_t *logo_r = lv_img_create(view_session);
  lv_img_set_src(logo_r, &clawd_logo_dsc);
  lv_img_set_zoom(logo_r, 206);
  lv_img_set_antialias(logo_r, false);
  lv_obj_set_pos(logo_r, LCD_H_RES - 80 - 12, 1);

  lv_obj_t *lbl_session_title = lv_label_create(view_session);
  lv_label_set_text(lbl_session_title, "Session");
  lv_obj_set_style_text_font(lbl_session_title, &font_tiempos_56, 0);
  lv_obj_set_style_text_color(lbl_session_title, THEME_TEXT, 0);
  lv_obj_set_pos(lbl_session_title, MARGIN, TITLE_Y);

  model_panel = make_usage_panel(view_session, CONTENT_Y, nullptr);
  ctx_panel = make_usage_panel(view_session, CONTENT_Y + PANEL_H + PANEL_GAP, "Context");

  /* The model panel's bar carries the reasoning effort, which has five discrete
   * levels — 20/40/60/80/100 is a real reading of it, not decoration. It keeps
   * the accent color rather than the usage ramp: a full context window is the
   * bad direction, but high effort is not a warning about anything. */
  lv_obj_set_style_bg_color(model_panel.bar, THEME_ACCENT, LV_PART_INDICATOR);

  lbl_dir = lv_label_create(view_session);
  lv_obj_set_style_text_font(lbl_dir, &font_mono_32, 0);
  lv_obj_set_style_text_color(lbl_dir, THEME_DIM, 0);
  lv_label_set_text(lbl_dir, "");
  lv_obj_set_width(lbl_dir, CONTENT_W);
  lv_label_set_long_mode(lbl_dir, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_style_text_align(lbl_dir, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(lbl_dir, LV_ALIGN_BOTTOM_MID, 0, -15);

  /* ---- View 3: detail ---- */
  view_detail = make_view_root(scr);

  /* The list is its own scrollable child of the view root: the root has to stay
   * un-scrolled so the burn-in nudge keeps positioning it, and only this inner
   * container should react to a drag. Eleven rows at a 34px pitch come to 386px
   * and fit the 448px panel, so the scrolling here is slack, not a requirement —
   * unlike the help view, which genuinely overruns. */
  detail_list = lv_obj_create(view_detail);
  lv_obj_remove_style_all(detail_list);
  lv_obj_set_pos(detail_list, 0, 0);
  lv_obj_set_size(detail_list, LCD_H_RES, LCD_V_RES);
  lv_obj_set_scroll_dir(detail_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(detail_list, LV_SCROLLBAR_MODE_AUTO);

  /* "Board:" rather than "Board IP:" purely to fit the column — see
   * DETAIL_VALUE_X. It sits directly above "Mac IP:", so which end of the link
   * it names stays clear. */
  static const char *const row_names[ROW_COUNT] = {
      "Uptime:", "Heap:", "PSRAM:", "CPU:",    "Temp:",   "WiFi:",
      "SSID:",   "Board:", "Mac IP:", "State:", "Fetched:",
  };
  for (int i = 0; i < ROW_COUNT; i++) {
    int y = DETAIL_MARGIN + i * DETAIL_ROW_PITCH;

    lv_obj_t *name = lv_label_create(detail_list);
    lv_label_set_text(name, row_names[i]);
    lv_obj_set_style_text_font(name, &font_styrene_28, 0);
    lv_obj_set_style_text_color(name, THEME_DIM, 0);
    lv_obj_set_pos(name, DETAIL_MARGIN, y);

    lv_obj_t *val = lv_label_create(detail_list);
    lv_label_set_text(val, "--");
    lv_obj_set_style_text_font(val, &font_styrene_28, 0);
    lv_obj_set_style_text_color(val, THEME_TEXT, 0);
    lv_obj_set_pos(val, DETAIL_VALUE_X, y);
    /* Marquee anything wider than its column instead of clipping it — in
     * practice the SSID, which can easily beat the ~200px available. */
    lv_obj_set_width(val, LCD_H_RES - DETAIL_VALUE_X - DETAIL_MARGIN);
    lv_label_set_long_mode(val, LV_LABEL_LONG_SCROLL_CIRCULAR);

    detail_values[i] = val;
  }

  /* ---- View 4: help ---- */
  view_help = make_view_root(scr);

  struct HelpSection {
    const char *title;
    const char *body;
  };
  /* Plain ASCII throughout: the vendored fonts are subset to 0x20-0x7E, so a
   * degree sign or an em dash would render as a blank box. */
  static const HelpSection help_sections[] = {
      {"Heap",
       "Free RAM inside the ESP32 itself. Boots near 180 KB. Holding steady is "
       "healthy; a slow one-way slide is a leak. Below about 40 KB it starts "
       "failing allocations and the UI misbehaves."},
      {"PSRAM",
       "The separate 8 MB memory chip. LVGL's draw buffers live there, which is "
       "why the internal heap stays roomy. Expect roughly 7.9 MB free. A 0 here "
       "means PSRAM never initialized - a real fault, not a display glitch."},
      {"CPU",
       "240 MHz is the S3 at full speed and the only value you should see. 160 "
       "or 80 means something turned on frequency scaling or a power-save mode, "
       "and the screen will feel sluggish."},
      {"Temp",
       "Die temperature, not room temperature - it runs 20-30 above ambient. "
       "Normal is 40-60 C. Keep an eye on it past 80 C. The chip throttles near "
       "100 C and is rated to 125 C."},
      {"WiFi",
       "Signal strength in dBm, always negative; closer to zero is stronger. "
       "-30 to -60 is excellent, -60 to -70 is fine, -70 to -80 gets flaky and "
       "drops fetches, below -80 will not hold a connection."},
      {"State",
       "The link to the Mac. Connecting means still joining WiFi. No Mac means "
       "WiFi is up but the companion service did not answer - check the Mac, "
       "not the board. OK means the last poll of /usage succeeded."},
      {"Fetched",
       "How long ago that poll landed. The Mac is polled every few seconds, so "
       "anything past a minute means fetches are quietly failing even while "
       "State still reads OK."},
  };

  lv_obj_t *help_list = lv_obj_create(view_help);
  lv_obj_remove_style_all(help_list);
  lv_obj_set_pos(help_list, 0, 0);
  lv_obj_set_size(help_list, LCD_H_RES, LCD_V_RES);
  lv_obj_set_scroll_dir(help_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(help_list, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_style_pad_all(help_list, DETAIL_MARGIN, 0);
  lv_obj_set_style_pad_bottom(help_list, 40, 0);
  /* Flex column so the sections stack without hand-computed y values — the
   * bodies wrap to different heights depending on the string. */
  lv_obj_set_flex_flow(help_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(help_list, 6, 0);

  for (unsigned i = 0; i < sizeof(help_sections) / sizeof(help_sections[0]); i++) {
    lv_obj_t *title = lv_label_create(help_list);
    lv_label_set_text(title, help_sections[i].title);
    lv_obj_set_style_text_font(title, &font_styrene_28, 0);
    lv_obj_set_style_text_color(title, THEME_ACCENT, 0);
    /* Space above each heading except the first, so sections read as blocks. */
    if (i > 0) lv_obj_set_style_pad_top(title, 18, 0);

    lv_obj_t *body = lv_label_create(help_list);
    lv_label_set_text(body, help_sections[i].body);
    lv_obj_set_style_text_font(body, &font_styrene_28, 0);
    lv_obj_set_style_text_color(body, THEME_DIM, 0);
    lv_obj_set_width(body, LCD_H_RES - 2 * DETAIL_MARGIN);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
  }

  views[VIEW_USAGE] = view_usage;
  views[VIEW_SESSION] = view_session;
  views[VIEW_DETAIL] = view_detail;
  views[VIEW_HELP] = view_help;
  for (int i = 1; i < VIEW_COUNT; i++) lv_obj_add_flag(views[i], LV_OBJ_FLAG_HIDDEN);

  lv_timer_create(tick_status_anim, 30, nullptr);
}

void ui_next_view() {
  lv_obj_add_flag(views[cur_view], LV_OBJ_FLAG_HIDDEN);
  cur_view = (cur_view + 1) % VIEW_COUNT;
  lv_obj_clear_flag(views[cur_view], LV_OBJ_FLAG_HIDDEN);
  Serial.printf("View -> %d\n", cur_view);
  refresh_views(); /* repaint now rather than showing up to a second of stale */
}

/* Spinner + word status line, upstream cadence: glyph ping-pongs at
 * 130-260ms per frame, the word advances every 4s. Runs on its own fast
 * timer; state comes from the statics ui_tick() refreshes each second. */
static void tick_status_anim(lv_timer_t *) {
  uint32_t now = lv_tick_get();

  if (now - anim_msg_start >= ANIM_MSG_MS) {
    anim_msg_idx = (anim_msg_idx + 1) % ANIM_MSG_COUNT;
    anim_msg_start = now;
  }

  if (now - anim_last_ms < spinner_ms[anim_spinner_idx]) return;
  anim_last_ms = now;
  anim_phase = (anim_phase + 1) % SPINNER_PHASES;
  anim_spinner_idx = (anim_phase < SPINNER_COUNT) ? anim_phase
                                                  : (SPINNER_PHASES - anim_phase);

  const char *text;
  lv_color_t color;
  if (s_net_state == NetState::WIFI_CONNECTING) {
    text = "Waiting";
    color = THEME_DIM;
  } else if (s_net_state == NetState::MAC_UNREACHABLE || !s_have_data) {
    text = "Can't reach Mac";
    color = THEME_RED;
  } else if (s_active) {
    text = anim_messages[anim_msg_idx];
    color = s_stale ? THEME_DIM : THEME_ACCENT;
  } else {
    text = "Idle";
    color = THEME_DIM;
  }

  static char buf[80];
  snprintf(buf, sizeof(buf), "%s %s\xE2\x80\xA6", spinner_frames[anim_spinner_idx], text);
  lv_obj_set_style_text_color(lbl_status, color, 0);
  lv_label_set_text(lbl_status, buf);
}

/* Only the visible view is refreshed — the hidden ones are repainted by
 * ui_next_view() the moment they are shown, so there is no stale frame. The
 * spinner statics are updated unconditionally because the 30ms animation timer
 * reads them whether or not the dashboard is up. */
static void refresh_views() {
  struct tm tm_now;
  bool have_time = getLocalTime(&tm_now, 0);

  UsageData d;
  s_have_data = net_get_usage(d);
  s_net_state = net_state();
  s_active = d.active;
  s_stale = d.stale;

  switch (cur_view) {
    case VIEW_USAGE:
      if (have_time) {
        lv_label_set_text_fmt(lbl_title_clock, "%d:%02d%s",
                              tm_now.tm_hour % 12 ? tm_now.tm_hour % 12 : 12,
                              tm_now.tm_min, tm_now.tm_hour < 12 ? "am" : "pm");
      }
      if (s_have_data) {
        lv_label_set_text_fmt(session_panel.pct_label, "%d%%", d.session_pct);
        lv_bar_set_value(session_panel.bar, d.session_pct, LV_ANIM_ON);
        lv_obj_set_style_bg_color(session_panel.bar, pct_color(d.session_pct), LV_PART_INDICATOR);
        lv_label_set_text_fmt(session_panel.caption, "Resets %s", d.session_resets);

        lv_label_set_text_fmt(weekly_panel.pct_label, "%d%%", d.weekly_pct);
        lv_bar_set_value(weekly_panel.bar, d.weekly_pct, LV_ANIM_ON);
        lv_obj_set_style_bg_color(weekly_panel.bar, pct_color(d.weekly_pct), LV_PART_INDICATOR);
        lv_label_set_text_fmt(weekly_panel.caption, "Resets %s", d.weekly_resets);
      }
      break;

    case VIEW_SESSION:
      if (s_have_data) {
        lv_label_set_text(model_panel.pct_label, *d.model ? d.model : "--");
        lv_bar_set_value(model_panel.bar, effort_pct(d.effort), LV_ANIM_ON);
        lv_label_set_text(model_panel.caption, effort_caption(d.effort));

        lv_label_set_text_fmt(ctx_panel.pct_label, "%d%%", d.ctx_pct);
        lv_bar_set_value(ctx_panel.bar, d.ctx_pct, LV_ANIM_ON);
        lv_obj_set_style_bg_color(ctx_panel.bar, pct_color(d.ctx_pct), LV_PART_INDICATOR);
        lv_label_set_text_fmt(ctx_panel.caption, "%dk of %dk", d.ctx_tokens / 1000,
                              CTX_LIMIT_K);

        lv_label_set_text(lbl_dir, d.dir);
      }
      break;

    case VIEW_DETAIL: {
      uint32_t up_s = millis() / 1000;
      lv_label_set_text_fmt(detail_values[ROW_UPTIME], "%ud %uh %um",
                            (unsigned)(up_s / 86400), (unsigned)(up_s % 86400 / 3600),
                            (unsigned)(up_s % 3600 / 60));
      lv_label_set_text_fmt(detail_values[ROW_HEAP], "%u KB",
                            (unsigned)(ESP.getFreeHeap() / 1024));
      lv_label_set_text_fmt(detail_values[ROW_PSRAM], "%u.%u MB",
                            (unsigned)(ESP.getFreePsram() / (1024 * 1024)),
                            (unsigned)((ESP.getFreePsram() % (1024 * 1024)) * 10 / (1024 * 1024)));
      lv_label_set_text_fmt(detail_values[ROW_CPU], "%u MHz", (unsigned)ESP.getCpuFreqMHz());
      /* Die temperature, not ambient — it reads well above room temperature.
       * No degree sign: the vendored fonts are subset to ASCII 0x20-0x7E. */
      lv_label_set_text_fmt(detail_values[ROW_TEMP], "%d C", (int)temperatureRead());

      bool wifi_up = WiFi.status() == WL_CONNECTED;
      if (wifi_up) {
        lv_label_set_text_fmt(detail_values[ROW_WIFI], "%d dBm", (int)WiFi.RSSI());
        lv_label_set_text(detail_values[ROW_SSID], WiFi.SSID().c_str());
        lv_label_set_text(detail_values[ROW_BOARD_IP], WiFi.localIP().toString().c_str());
      } else {
        lv_label_set_text(detail_values[ROW_WIFI], "--");
        lv_label_set_text(detail_values[ROW_SSID], "--");
        lv_label_set_text(detail_values[ROW_BOARD_IP], "--");
      }

      char ip[20];
      if (!net_mac_ip(ip, sizeof(ip))) snprintf(ip, sizeof(ip), "unresolved");
      lv_label_set_text(detail_values[ROW_MAC_IP], ip);

      const char *state_name = s_net_state == NetState::WIFI_CONNECTING ? "Connecting"
                               : s_net_state == NetState::MAC_UNREACHABLE ? "No Mac"
                                                                          : "OK";
      lv_label_set_text(detail_values[ROW_STATE], state_name);

      if (s_have_data)
        lv_label_set_text_fmt(detail_values[ROW_FETCHED], "%us ago",
                              (unsigned)((millis() - d.fetched_ms) / 1000));
      else
        lv_label_set_text(detail_values[ROW_FETCHED], "never");
      break;
    }

    case VIEW_HELP:
      break; /* static text, built once in ui_init() */
  }
}

void ui_tick() {
  tick_count++;
  refresh_views();

  /* Burn-in mitigation: nudge the whole UI by a couple of pixels every ~3
   * minutes, cycling through 4 offsets. Applied to every view, not just the
   * visible one, so switching views can't land on an un-nudged root. */
  if (tick_count % 180 == 0) {
    static const int8_t offsets[4][2] = {{0, 0}, {2, 0}, {0, 2}, {2, 2}};
    int phase = (tick_count / 180) % 4;
    for (int i = 0; i < VIEW_COUNT; i++)
      lv_obj_set_pos(views[i], offsets[phase][0], offsets[phase][1]);
  }
}
