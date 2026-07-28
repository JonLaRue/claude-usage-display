/* Copy to config.h (gitignored) and fill in your values. */
#pragma once

#define WIFI_SSID "YourNetwork"       /* 2.4 GHz network — the ESP32-S3 has no 5 GHz */
#define WIFI_PASS "YourPassword"

/* Bonjour name of the Mac running usage_server.py, WITHOUT the ".local"
 * suffix. Get it with: scutil --get LocalHostName */
#define MAC_HOSTNAME "Your-MacBook-Pro"

/* Optional pinned IP, used only when mDNS resolution fails. Set to "" to
 * disable. Prefer leaving it empty unless mDNS is unreliable on your LAN —
 * a stale value here just delays noticing that the name lookup broke. */
#define MAC_HOST_FALLBACK ""

#define MAC_PORT 8787

#define POLL_INTERVAL_MS 20000        /* how often to fetch /usage */

/* Boot default for the on-device clock only. The companion serves the Mac's
 * own POSIX TZ string and the device adopts it on the first successful fetch,
 * so the clock follows the Mac across timezone changes — this value just
 * covers the seconds before that, and the case where the Mac is unreachable. */
#define TZ_INFO "EST5EDT,M3.2.0,M11.1.0"

/* Brightness is not configured here: press the power key — the button below
 * the USB-C port — to cycle 64/128/200/255 (persisted in NVS — see
 * src/brightness.cpp). The button above it cycles views. */
