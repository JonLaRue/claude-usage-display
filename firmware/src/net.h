#pragma once

#include <Arduino.h>

enum class NetState {
  WIFI_CONNECTING,
  MAC_UNREACHABLE,  /* WiFi up but /usage fetch failing */
  OK,
};

struct UsageData {
  int session_pct = 0;
  char session_resets[24] = "";
  int weekly_pct = 0;
  char weekly_resets[24] = "";
  bool active = false;
  bool stale = false;
  uint32_t fetched_ms = 0;  /* millis() of last successful fetch */

  /* Current session, for the session view. The companion lifts these off the
   * status line's stdin blob; all of them are empty/zero when it is serving an
   * older snapshot that predates those fields. `effort` is the raw level
   * ("low".."max") and is empty on models that have no reasoning effort. */
  char model[24] = "";
  char effort[8] = "";
  char dir[32] = "";  /* already shortened to two path components */
  int ctx_pct = 0;
  int ctx_tokens = 0;
};

/* Starts WiFi + NTP and a background FreeRTOS task that polls the Mac. */
void net_init();

NetState net_state();

/* Thread-safe copy of the latest good data. Returns false if none yet. */
bool net_get_usage(UsageData &out);

/* Dotted-quad of the Mac's currently cached address into `out`, for the detail
 * view. False (and `out` untouched) when nothing has resolved yet. */
bool net_mac_ip(char *out, size_t len);
