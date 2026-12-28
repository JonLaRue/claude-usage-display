# ---- Claude usage snapshot for the desk display ----
# Appended to ~/.claude/statusline.sh. Claude Code hands the status line a JSON
# blob on stdin; snapshot the parts the desk display shows, throttled to once
# every 10s, for usage_server.py to serve.
#
# Needs only "$input" (that blob) from the status line above, so this block
# keeps working if that code is rewritten.
#
# Only a session that has done something since its own last snapshot may write.
# With statusLine.refreshInterval set, idle sessions run this too, and would
# otherwise overwrite the active session's numbers with old ones under a fresh
# ts, which also defeats the server's stale check.
SNAP="$HOME/.claude/usage-snapshot.json"
if [ -z "$(find "$SNAP" -newermt '-10 seconds' 2>/dev/null)" ]; then
  # Three lines: session id, activity key, snapshot. `select` yields nothing when
  # rate_limits is absent, so a blob without it cannot blank out a good snapshot.
  SNAP_OUT=$(printf '%s' "$input" | jq -r --argjson ts "$(date +%s)" '
      select(.rate_limits != null)
      | {ts: $ts,
         rate_limits: .rate_limits,
         model: (.model.display_name // ""),
         effort: (.effort.level // ""),
         cwd: (.workspace.current_dir // .cwd // ""),
         ctx_pct: .context_window.used_percentage,
         ctx_tokens: (.context_window.total_input_tokens // 0)} as $snap
      | (.session_id // "none" | gsub("[^A-Za-z0-9-]"; "")),
        ([.cost.total_api_duration_ms, $snap.model, $snap.effort, $snap.cwd] | tojson),
        ($snap | tojson)' 2>/dev/null)
  { read -r SNAP_ID; read -r SNAP_KEY; read -r SNAP_JSON; } <<SNAP_END
$SNAP_OUT
SNAP_END
  SNAP_SEEN="${TMPDIR:-/tmp}/claude-usage-seen-${SNAP_ID}"
  if [ -n "$SNAP_JSON" ] && [ "$(cat "$SNAP_SEEN" 2>/dev/null)" != "$SNAP_KEY" ]; then
    printf '%s\n' "$SNAP_JSON" > "$SNAP.tmp" && mv "$SNAP.tmp" "$SNAP" &&
      printf '%s\n' "$SNAP_KEY" > "$SNAP_SEEN"
  fi
fi
