#!/usr/bin/env python3
"""Serve Claude Code usage limits as JSON for the desk display.

Data flow: Claude Code invokes ~/.claude/statusline.sh while it runs and passes
a JSON blob on stdin — `rate_limits` (5-hour + weekly used_percentage and
resets_at), plus the current model, reasoning effort and working directory. A
small hook in that script snapshots those to ~/.claude/usage-snapshot.json,
along with how full the context window is. This server reads the snapshot and
answers GET /usage on the LAN.

Stdlib only. Never crashes the request loop: on any error it serves the
last-known-good payload (or zeros) with "stale": true.
"""

import json
import os
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HOME = os.path.expanduser("~")
SNAPSHOT_PATH = os.path.join(HOME, ".claude", "usage-snapshot.json")
PROJECTS_DIR = os.path.join(HOME, ".claude", "projects")
LOCALTIME_PATH = "/etc/localtime"

PORT = 8787
CACHE_SEC = 5           # re-read snapshot / re-scan projects at most this often.
                        # Kept well under the device's POLL_INTERVAL_MS so the
                        # cache is never the thing a poll waits on.
ACTIVE_WINDOW_SEC = 120  # a JSONL touched within this window means "working"
STALE_AFTER_SEC = 30 * 60
LEGACY_CTX_LIMIT = 200_000  # only for snapshots with no ctx_pct; see _ctx_pct()

_cache = {"at": 0.0, "payload": None}


def _read_snapshot():
    with open(SNAPSHOT_PATH, encoding="utf-8") as f:
        return json.load(f)


def _newest_jsonl_mtime():
    """Newest mtime of any transcript under ~/.claude/projects (2 levels deep)."""
    newest = 0.0
    try:
        with os.scandir(PROJECTS_DIR) as projects:
            for proj in projects:
                if not proj.is_dir():
                    continue
                try:
                    with os.scandir(proj.path) as files:
                        for entry in files:
                            if entry.name.endswith(".jsonl"):
                                mtime = entry.stat().st_mtime
                                if mtime > newest:
                                    newest = mtime
                except OSError:
                    continue
    except OSError:
        pass
    return newest


def _posix_tz():
    """The Mac's POSIX TZ string, e.g. "CST6CDT,M3.2.0,M11.1.0".

    Serving this lets the device's clock follow the Mac across timezone
    changes instead of baking a zone into the firmware. TZif v2+ files end
    with the POSIX rule on its own line, which is exactly the format
    configTzTime()/setenv("TZ") wants. Returns "" on anything unexpected;
    the device keeps its compiled-in default in that case.
    """
    try:
        with open(LOCALTIME_PATH, "rb") as f:
            data = f.read()
        if data[:4] != b"TZif" or data[4:5] == b"\x00":
            return ""  # not TZif, or a v1 file with no footer
        return data.rsplit(b"\n", 2)[-2].decode("ascii")
    except (OSError, ValueError, IndexError, UnicodeDecodeError):
        return ""


_MONTHS = ("Jan", "Feb", "Mar", "Apr", "May", "Jun",
           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec")


def _fmt_reset(resets_at, now):
    """/usage-style local time: "12:20pm" today, "Jul 22, 8pm" otherwise."""
    lt = time.localtime(resets_at)
    hour12 = lt.tm_hour % 12 or 12
    ampm = "am" if lt.tm_hour < 12 else "pm"
    clock = f"{hour12}:{lt.tm_min:02d}{ampm}" if lt.tm_min else f"{hour12}{ampm}"
    ln = time.localtime(now)
    if (lt.tm_year, lt.tm_yday) == (ln.tm_year, ln.tm_yday):
        return clock
    return f"{_MONTHS[lt.tm_mon - 1]} {lt.tm_mday}, {clock}"


def _short_dir(path):
    """Last two components of a path, e.g. "esp/firmware".

    The device shows this on one line at 368px wide, where a full path does not
    come close to fitting — and the leading components are the least useful part
    of it anyway, so the trimming happens here rather than as a marquee there.
    """
    parts = [p for p in (path or "").split("/") if p]
    if not parts:
        return ""
    return "/".join(parts[-2:])


def _window(rate_limits, name, now):
    """Extract (pct, resets_in_min, resets_str) for one window, clamped sanely."""
    win = rate_limits.get(name) or {}
    pct = win.get("used_percentage")
    resets_at = win.get("resets_at")
    if pct is None:
        return 0, 0, ""
    resets_in_min = 0
    resets_str = ""
    if isinstance(resets_at, (int, float)):
        if now > resets_at:
            # The window reset while Claude Code was idle; the snapshot's
            # percentage no longer applies.
            return 0, 0, ""
        resets_in_min = int((resets_at - now) // 60)
        resets_str = _fmt_reset(resets_at, now)
    return round(pct), resets_in_min, resets_str


def _ctx_pct(snap, ctx_tokens):
    """Context fullness, 0-100, as Claude Code itself reports it.

    Window sizes differ by model, so the percentage comes from the snapshot
    rather than being derived from the token count here. It is null until a
    session's first response and just after /compact. A snapshot written by an
    older copy of statusline-hook.sh has no ctx_pct key at all; those get the
    old fixed-window estimate.
    """
    if "ctx_pct" not in snap:
        pct = ctx_tokens * 100 / LEGACY_CTX_LIMIT
    else:
        pct = snap["ctx_pct"]
        if not isinstance(pct, (int, float)):
            return 0
    return max(0, min(100, round(pct)))


def build_payload():
    now = time.time()
    payload = {
        "session_pct": 0,
        "session_resets_in_min": 0,
        "session_resets_str": "",
        "weekly_pct": 0,
        "weekly_resets_in_min": 0,
        "weekly_resets_str": "",
        "active": False,
        "stale": True,
        "updated_ago_sec": -1,
        "tz": "",
        # Current-session fields. All optional: a snapshot written by an older
        # copy of statusline-hook.sh carries none of them, and the device has to
        # keep working on that payload rather than refusing it.
        "model": "",
        "effort": "",
        "dir": "",
        "ctx_pct": 0,
        "ctx_tokens": 0,
    }
    try:
        snap = _read_snapshot()
        rate_limits = snap.get("rate_limits") or {}
        ts = snap.get("ts") or 0
        s_pct, s_min, s_str = _window(rate_limits, "five_hour", now)
        w_pct, w_min, w_str = _window(rate_limits, "seven_day", now)
        try:
            ctx_tokens = max(0, int(snap.get("ctx_tokens") or 0))
        except (TypeError, ValueError):
            ctx_tokens = 0
        payload.update(
            model=str(snap.get("model") or ""),
            effort=str(snap.get("effort") or ""),
            dir=_short_dir(snap.get("cwd")),
            ctx_tokens=ctx_tokens,
            ctx_pct=_ctx_pct(snap, ctx_tokens),
            session_pct=s_pct,
            session_resets_in_min=s_min,
            session_resets_str=s_str,
            weekly_pct=w_pct,
            weekly_resets_in_min=w_min,
            weekly_resets_str=w_str,
            stale=(now - ts) > STALE_AFTER_SEC,
            updated_ago_sec=int(now - ts),
            rate_limits=rate_limits,  # raw passthrough for future extra bars
        )
    except (OSError, ValueError, TypeError):
        prev = _cache["payload"]
        if prev:
            payload = dict(prev, stale=True)
    payload["active"] = (now - _newest_jsonl_mtime()) < ACTIVE_WINDOW_SEC
    payload["tz"] = _posix_tz()  # outside the try: valid even on a stale payload
    return payload


def get_payload():
    now = time.time()
    if _cache["payload"] is None or (now - _cache["at"]) > CACHE_SEC:
        _cache["payload"] = build_payload()
        _cache["at"] = now
    return _cache["payload"]


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path.split("?")[0] not in ("/", "/usage"):
            self.send_error(404)
            return
        body = json.dumps(get_payload()).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *args):  # keep launchd logs quiet
        pass


def main():
    server = ThreadingHTTPServer(("0.0.0.0", PORT), Handler)
    print(f"claude-usage companion serving on http://0.0.0.0:{PORT}/usage")
    server.serve_forever()


if __name__ == "__main__":
    main()
