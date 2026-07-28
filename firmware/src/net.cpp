#include "net.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "config.h"

static UsageData latest;
static bool have_data = false;
static volatile NetState state = NetState::WIFI_CONNECTING;
static SemaphoreHandle_t data_mutex;
static uint32_t consecutive_failures = 0;

/* The Mac's address is a DHCP lease and moves (a router swap silently broke
 * this once). Resolve the Bonjour name instead and cache the result; the
 * cache is dropped on any fetch failure so the next poll re-resolves. */
static IPAddress mac_ip;
static bool mac_ip_valid = false;

static bool resolve_mac() {
  IPAddress ip = MDNS.queryHost(MAC_HOSTNAME, 3000);
  if (ip != IPAddress((uint32_t)0)) {
    mac_ip = ip;
    mac_ip_valid = true;
    Serial.printf("mDNS: %s.local -> %s\n", MAC_HOSTNAME, ip.toString().c_str());
    return true;
  }
  /* Fall back to a pinned address so a flaky responder can't black out the
   * display; empty string disables the fallback. */
  if (strlen(MAC_HOST_FALLBACK) && mac_ip.fromString(MAC_HOST_FALLBACK)) {
    mac_ip_valid = true;
    Serial.printf("mDNS: %s.local unresolved, falling back to %s\n",
                  MAC_HOSTNAME, MAC_HOST_FALLBACK);
    return true;
  }
  Serial.printf("mDNS: %s.local unresolved, no usable fallback\n", MAC_HOSTNAME);
  return false;
}

/* The Mac serves its own POSIX TZ string, so the clock follows it across
 * timezone changes and DST without a reflash. TZ_INFO is only the default
 * until the first successful fetch. */
static char applied_tz[48] = "";

static void apply_tz(const char *tz) {
  if (!tz || !*tz || strcmp(tz, applied_tz) == 0) return;
  strlcpy(applied_tz, tz, sizeof(applied_tz));
  setenv("TZ", applied_tz, 1);
  tzset();
  Serial.printf("TZ: %s\n", applied_tz);
}

static bool fetch_usage() {
  if (!mac_ip_valid && !resolve_mac()) return false;

  HTTPClient http;
  char url[64];
  snprintf(url, sizeof(url), "http://%s:%d/usage", mac_ip.toString().c_str(), MAC_PORT);
  http.setConnectTimeout(3000);
  http.setTimeout(3000);
  if (!http.begin(url)) return false;
  int code = http.GET();
  if (code != 200) {
    http.end();
    return false;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err) return false;

  UsageData d;
  d.session_pct = doc["session_pct"] | 0;
  d.weekly_pct = doc["weekly_pct"] | 0;
  strlcpy(d.session_resets, doc["session_resets_str"] | "", sizeof(d.session_resets));
  strlcpy(d.weekly_resets, doc["weekly_resets_str"] | "", sizeof(d.weekly_resets));
  d.active = doc["active"] | false;
  d.stale = doc["stale"] | false;
  strlcpy(d.model, doc["model"] | "", sizeof(d.model));
  strlcpy(d.effort, doc["effort"] | "", sizeof(d.effort));
  strlcpy(d.dir, doc["dir"] | "", sizeof(d.dir));
  d.ctx_pct = doc["ctx_pct"] | 0;
  d.ctx_tokens = doc["ctx_tokens"] | 0;
  d.fetched_ms = millis();

  apply_tz(doc["tz"] | "");

  xSemaphoreTake(data_mutex, portMAX_DELAY);
  latest = d;
  have_data = true;
  xSemaphoreGive(data_mutex);
  return true;
}

static void net_task(void *) {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  configTzTime(TZ_INFO, "pool.ntp.org", "time.apple.com");

  bool mdns_started = false;

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      state = NetState::WIFI_CONNECTING;
      mac_ip_valid = false;  /* may come back on a different network */
      WiFi.reconnect();
      vTaskDelay(pdMS_TO_TICKS(5000));
      continue;
    }
    if (!mdns_started) {
      mdns_started = MDNS.begin("claude-usage-display");
      if (!mdns_started) {
        Serial.println("mDNS: responder failed to start");
        vTaskDelay(pdMS_TO_TICKS(5000));
        continue;
      }
    }
    if (fetch_usage()) {
      consecutive_failures = 0;
      state = NetState::OK;
      vTaskDelay(pdMS_TO_TICKS(POLL_INTERVAL_MS));
    } else {
      consecutive_failures++;
      mac_ip_valid = false;  /* re-resolve next poll: the lease may have moved */
      if (consecutive_failures >= 2) state = NetState::MAC_UNREACHABLE;
      vTaskDelay(pdMS_TO_TICKS(10000));  /* retry faster while failing */
    }
  }
}

void net_init() {
  data_mutex = xSemaphoreCreateMutex();
  /* Core 0: keep networking off the core running LVGL (loop runs on core 1) */
  xTaskCreatePinnedToCore(net_task, "net", 8192, nullptr, 1, nullptr, 0);
}

NetState net_state() { return state; }

bool net_get_usage(UsageData &out) {
  xSemaphoreTake(data_mutex, portMAX_DELAY);
  bool ok = have_data;
  if (ok) out = latest;
  xSemaphoreGive(data_mutex);
  return ok;
}

bool net_mac_ip(char *out, size_t len) {
  /* mac_ip is written by the core-0 task and read from core 1, so it takes the
   * same mutex as the usage data. */
  xSemaphoreTake(data_mutex, portMAX_DELAY);
  bool ok = mac_ip_valid;
  if (ok) snprintf(out, len, "%s", mac_ip.toString().c_str());
  xSemaphoreGive(data_mutex);
  return ok;
}
