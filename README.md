# Claude Code Usage Desk Display

A little desk gadget that shows live Claude Code usage limits — the same numbers as
the `/usage` command — on a 368×448 AMOLED board sitting next to your Mac.

<p align="center">
  <img src="images/desk-display.jpg" alt="The finished gadget on a desk, showing 21% current and 36% weekly usage" width="380">
</p>

Two parts:

- **`companion/`** — a dependency-free Python service on the Mac that captures the
  usage numbers Claude Code reports to its status line and serves them as JSON.
- **`firmware/`** — PlatformIO (Arduino core 3.x + LVGL 8.4) firmware for the AMOLED
  board that polls the companion and renders the dashboard.

## Credit, and how this differs from clawdmeter-plus

This exists because of
**[clawdmeter-plus](https://github.com/sorryhumans/clawdmeter-plus)** by
[@sorryhumans](https://github.com/sorryhumans), which is the project that made me want
one of these on my desk. The usage dashboard here is a deliberate pixel-match of
clawdmeter-plus at its compact 368×448 breakpoint — **the layout constants and the
colour palette are ported from upstream**, and the Clawd mascot artwork is theirs.
If you want the polished, well-supported version of this idea, go there first.

What I built diverges enough to be worth publishing separately, though. Compared with
upstream as of July 2026:

| | clawdmeter-plus | this project |
|---|---|---|
| **Transport** | Bluetooth LE — a host daemon pushes to the device | WiFi — the device polls HTTP over the LAN |
| **Data source** | OAuth token from the macOS Keychain, queried against the Anthropic usage API | Claude Code's own status-line stdin blob, snapshotted to a JSON file |
| **Host service** | Python daemon (`bleak`, `httpx`) | Python, **stdlib only**, ~220 lines |
| **Board** | 2.16″ 480×480 round, plus 1.8″ variants | 1.8″ 368×448, specifically the **V2 / CO5300** revision |
| **Screens** | 2 — usage, and a bento status page | 4 — usage, session, device detail, help |
| **Extras** | onboard audio, voice greetings, weather | none — no speaker code at all |

The three differences that actually matter:

**1. Where the numbers come from.** Upstream authenticates as you and asks Anthropic.
This taps Claude Code locally instead: the CLI passes `rate_limits` on stdin to your
status line script every render, so a hook appended to that script snapshots them to a
file. No token handling, no network calls to Anthropic, nothing to revoke — but it
only knows what your own sessions have reported, which has consequences worth reading
in [How it works](#how-it-works) before you build one.

**2. The board is the V2 revision, and V1 code will not drive it.** Waveshare switched
the ESP32-S3-Touch-AMOLED-1.8 from SH8601 + FT3168 to **CO5300 + CST820** in May 2026
without changing the part number, and plenty of listings still advertise V1. That cost
me several days. The full write-up — register-level detail, a read-only I2C probe
sketch, and the panel quirks — is its own repo:
**[waveshare-amoled-co5300-fix](https://github.com/JonLaRue/waveshare-amoled-co5300-fix)**.
Read that before you buy or flash anything.

**3. The device is found by Bonjour name, not a pinned IP.** A router swap silently
broke the first version of this. The Mac also serves its own POSIX timezone string, so
the on-screen clock follows you across DST and timezone moves without reflashing.

## How it works

Claude Code never exposes rate limits to a file or an API. It *does* pass them on
stdin to your status line script, once per render — so that's where the data is
tapped. The same blob carries the current model, reasoning effort and working
directory, which is where the session view gets its numbers:

```
                        Claude Code
                             │
                             │  hands the status line a JSON blob on
                             │  stdin, once per render
                             ▼
                   ~/.claude/statusline.sh
                             │
                             │  the appended hook snapshots the
                             │  interesting fields, max once per 10s
                             ▼
                ~/.claude/usage-snapshot.json
                             │
                             │  read on demand, cached 5s
                             ▼
              usage_server.py  (launchd, :8787)
                             │
                             │  GET /usage over WiFi, every 20s
                             ▼
                  ╭───────────────────────╮
                  │ ▗▄▄▄▖                 │
                  │ ▐▘ ▘▌         2:37pm  │
                  ├───────────────────────┤
                  │ 21%        ( Current )│
                  │ ████░░░░░░░░░░░░░░░░  │
                  │ Resets 7:10pm         │
                  ├───────────────────────┤
                  │ 36%        ( Weekly  )│
                  │ ███████░░░░░░░░░░░░░  │
                  │ Resets Jul 29, 7pm    │
                  ├───────────────────────┤
                  │     * Frolicking...   │
                  ╰───────────────────────╯
                   ESP32-S3 · 368×448 AMOLED
```

The blob carries `rate_limits`, `model.display_name`, `effort.level` and
`workspace.current_dir`. Context fullness is not in it — the status line derives
that by summing the last `message.usage` in the transcript, and the hook reuses
the number rather than paying for that pass twice per render.

Consequences worth knowing up front:

- **The numbers only update while Claude Code is running.** No sessions today means
  a snapshot that ages; past 30 minutes the payload is flagged `stale`. The status
  line only re-renders on activity, so an idle window writes nothing at all.
- **With several windows open, the board shows whichever one worked last.** They
  all write the same snapshot file, last writer wins, and it carries no session id
  to tell them apart. So the session view tracks the most recently *active* window,
  not the newest one — open a new window on a different model and the name can take
  a while to change over. Fixing that properly means per-session snapshot files;
  I decided the complexity wasn't worth it, so this is a known limitation rather
  than a bug queue item.
- **A change takes ~13s to reach the screen**, worst case ~36s: the hook's 10s write
  throttle, then `CACHE_SEC`, then `POLL_INTERVAL_MS`, then the 1s `ui_tick()`.
- **The companion has to run on the machine you run Claude Code on.** The snapshot
  lands in `~/.claude/` locally and the server reads it locally. Serving from a
  different Mac than you code on does not work as-is.
- **This is first-party Claude Code only.** `rate_limits` on the status line comes
  from the Anthropic-hosted CLI; an API-key or proxy setup won't populate it.

## Hardware

A **Waveshare ESP32-S3-Touch-AMOLED-1.8 V2** (ESP32-S3 N16R8 — 16MB flash, 8MB OPI
PSRAM). V2 uses a CO5300 panel driver and CST820 touch, so anything written for the
V1 board will not drive it — see
[waveshare-amoled-co5300-fix](https://github.com/JonLaRue/waveshare-amoled-co5300-fix)
for how to tell them apart and what changes.

Check the rear sticker for `V2` before you start.

## Setup

Three pieces, two of which live outside this repo. Budget about 30 minutes.

### 1. Status line hook — the data source

Requires `jq`. Append the hook to your Claude Code status line script:

```bash
cat companion/statusline-hook.sh >> ~/.claude/statusline.sh
```

It expects the stdin blob to be in a variable named `input` (`input=$(cat)` near the
top of the script). If you don't have a status line yet, create one that starts that
way and configure it in `~/.claude/settings.json`.

If you re-install later, **replace** the block from the `# ---- Claude usage snapshot`
marker to end-of-file rather than appending a second copy.

Verify — start any Claude Code session, then:

```bash
cat ~/.claude/usage-snapshot.json
```

### 2. Companion service — launchd agent

The plist carries a `__REPO__` placeholder because launchd needs an absolute path.
Substitute it from the repo root:

```bash
sed "s|__REPO__|$(pwd)|" companion/com.claude-usage.plist \
  > ~/Library/LaunchAgents/com.claude-usage.plist
launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/com.claude-usage.plist
curl -s localhost:8787/usage | python3 -m json.tool
```

Moving the repo later silently breaks the agent — `/tmp/claude-usage-companion.log`
is where that surfaces.

`RunAtLoad` + `KeepAlive` mean it starts on its own and is restarted if it dies. But
it's a launch *agent*, so it starts **at login, not at boot** — after a reboot the
Mac sits at the login screen with nothing serving, and the display shows "Mac
unreachable" until you log in. On an always-on Mac, enable auto-login or convert it
to a LaunchDaemon.

**Don't run `usage_server.py` by hand.** The agent already holds port 8787, so a
second copy exits with `Address already in use`. To pick up a code change:

```bash
launchctl kickstart -k gui/$(id -u)/com.claude-usage
```

### 3. Firmware

`firmware/include/config.h` is gitignored and a fresh checkout won't compile without
it:

```bash
cp firmware/include/config.example.h firmware/include/config.h
scutil --get LocalHostName          # → MAC_HOSTNAME, without the .local suffix
```

Fill in your 2.4 GHz SSID and password (the ESP32-S3 has no 5 GHz radio) and the
Bonjour name. Then, from `firmware/`:

```bash
pio run -e amoled -t upload
pio device monitor          # 115200
```

## Everyday commands

```bash
pio run -e amoled                  # build
pio run -e amoled -t upload        # flash
pio device monitor                 # serial, 115200
pio run -e hellotest -t upload     # panel bring-up sketch (src/hello_test/)
pio run -e probe -t upload         # read-only I2C register dump (src/probe/)
pio run -e inputprobe -t upload    # button / touch input inventory (src/input_probe/)
```

There are no automated tests. Verification is: flash, watch the serial line, look at
the screen.

The two buttons flanking the USB-C port are the controls:

- **Above the port** (BOOT) — cycle views: usage dashboard → session (model,
  reasoning effort, context fullness, working directory) → device detail → help. The
  detail and help views scroll by dragging the screen.
- **Below the port** (power key) — cycle brightness 64/128/200/255. The choice
  persists across reboots; the view does not, so a reboot lands on the dashboard.

Hold the lower button and the board powers off — that is the PMIC's own behaviour,
not the firmware's. Neither button is a reset; nothing on this board reboots it. The
screen tap does nothing.

## Troubleshooting

The firmware prints a status line every 5 seconds:

```
[m3] state=2 have_data=1 session=15% weekly=2% battery=-1 heap=8342176
```

| `state` | Meaning | Where to look |
|---|---|---|
| `0` | Connecting to WiFi | SSID/password in `config.h`; confirm the network is 2.4 GHz |
| `1` | WiFi is up, the Mac isn't answering | The Mac side — see below |
| `2` | Everything is working | — |

A `1` is almost never the board. Check, in order:

1. Is the Mac awake and logged in?
2. `curl -s localhost:8787/usage` on the Mac — is the agent running?
3. The `mDNS:` line printed at boot. It reports the resolved address, a fallback,
   or a failure. If the name won't resolve, set `MAC_HOST_FALLBACK` in `config.h`
   to a pinned IP as a stopgap.

`battery=-1` is normal — it means USB power with no battery attached.

The board does not need to be plugged into the Mac. It only talks to it over WiFi,
so any 5V supply works and the Mac just has to be awake with the agent running. One
catch: on a PD-only USB-C charger the board may draw nothing, so use a USB-A brick
with a USB-A→USB-C cable. Don't hold the upper button while plugging in — GPIO0 is a
strapping pin and that boots into USB download mode with a dark screen.

If the numbers are frozen but `state=2`, the pipeline is fine and the *snapshot* is
old: the status line hook only fires while Claude Code is running.

## Firmware architecture

`main.cpp` is deliberately thin: initialise each module, then three LVGL timers (1s UI
refresh, 50ms button poll, 5s serial status) and `lv_timer_handler()` in `loop()`.
Init order matters — `display_init()` starts the shared I2C bus that `touch_init()`
and `power_init()` both depend on, and calls `lv_init()`.

| Module | Responsibility |
|---|---|
| `display` | QSPI + CO5300 + the LVGL display driver. Owns the resolution constants. |
| `net` | WiFi, NTP, and a FreeRTOS task pinned to core 0 (LVGL owns core 1) polling `/usage`. Nothing else touches the network. |
| `ui` | All LVGL widget code — four stacked full-screen views, one visible at a time. |
| `power` | AXP2101 battery percentage. |
| `buttons` | Polled from a 50ms LVGL timer. |
| `touch` / `brightness` | CST820 indev; brightness persisted in NVS. |
| `theme.h` | The only place UI colours are defined. |

Two board-specific things in here are load-bearing and easy to "fix" back into
breakage — both are explained in
[waveshare-amoled-co5300-fix](https://github.com/JonLaRue/waveshare-amoled-co5300-fix):

- **`Serial.setTxTimeoutMs(0)` in `setup()`.** This board is USB-CDC. With no
  application draining the TX buffer, a single `printf` can block for two seconds,
  which lands straight on `lv_timer_handler()` and makes the whole UI stutter.
  Attaching a serial monitor drains the buffer and hides the symptom, so it is
  invisible under exactly the conditions you'd debug it in.
- **`rounder_cb` in `display.cpp`.** The CO5300 misplaces partial writes that start
  on an odd column or row — sheared glyphs and pixel trails. Aligning every LVGL
  update area to an even start and odd end is required, not cosmetic. Upstream
  clawdmeter-plus carries an equivalent rounder.

`ui_tick()` also nudges the root object through 4 pixel offsets every ~3 minutes for
AMOLED burn-in mitigation.

## Licensing

The code is MIT (see `LICENSE`). Three things in the tree are not mine to relicense:

- **`firmware/src/fonts/`** — bitmaps of **Tiempos** and **Styrene**, commercial Klim
  Type Foundry faces not licensed to this project. They ship because substituting open
  faces would break the pixel-exact match with clawdmeter-plus, which is the entire
  point of the design, and upstream publishes the same bitmaps. See
  [`firmware/src/fonts/NOTICE.md`](firmware/src/fonts/NOTICE.md) for the reasoning and
  for the `lv_font_conv` recipe if you'd rather regenerate them from faces you do have
  a licence for. **If you are a rights holder and object, open an issue** — the
  remedy is deleting three files.
- **`firmware/src/icons/clawd_logo.c`** — Clawd mascot artwork from clawdmeter-plus.
- **`firmware/lib/GFX_Library_for_Arduino/`** — the Waveshare fork of
  [Arduino_GFX](https://github.com/moononournation/Arduino_GFX) v1.6.4, vendored with
  two Arduino-core-3.x-incompatible unused SPI bus files removed. Third-party; its own
  licence applies.

## Need a Claude subscription?

This gadget has nothing to show without one — the numbers come from Claude Code's
own status line, so a paid plan is the prerequisite rather than a nice-to-have.

If you're signing up anyway, my referral link gets us both a bonus:
**https://claude.ai/referral/yjT-Eq3GCw**

That's a referral link, stated plainly so you can decide what to do with it. Plain
[claude.ai](https://claude.ai) works exactly as well and nothing in this repo behaves
differently either way.

## Related

- **[waveshare-amoled-co5300-fix](https://github.com/JonLaRue/waveshare-amoled-co5300-fix)**
  — the hardware half: why a V2 board ships with a dark screen under V1 code, and how
  it was diagnosed.
- **[clawdmeter-plus](https://github.com/sorryhumans/clawdmeter-plus)** — the project
  this one is modelled on.
