# ---- Claude usage snapshot for the desk display ----
# Appended to ~/.claude/statusline.sh. Claude Code hands the status line a JSON
# blob on stdin; snapshot the parts the desk display shows, throttled to once
# every 10s, for usage_server.py to serve.
#
# Everything except the context size is re-read from "$input" here rather than
# borrowed from the status line above, so this block keeps working if that code
# is rewritten. Context is the exception: the status line has already walked the
# whole transcript with `jq -s` to compute CTX_TOKENS, that is by far the most
# expensive thing it does, and doing it a second time per render would be felt.
SNAP="$HOME/.claude/usage-snapshot.json"
if [ -z "$(find "$SNAP" -newermt '-10 seconds' 2>/dev/null)" ]; then
  # Guard the borrowed variable: it feeds --argjson, which rejects an empty or
  # non-numeric value outright.
  CTX_SNAP=${CTX_TOKENS:-0}
  case "$CTX_SNAP" in '' | *[!0-9]*) CTX_SNAP=0 ;; esac

  # `select` drops the write entirely when rate_limits is absent, so a blob
  # without it cannot blank out a good snapshot.
  SNAP_JSON=$(echo "$input" | jq -c \
    --argjson ts "$(date +%s)" \
    --argjson ctx "$CTX_SNAP" '
      select(.rate_limits != null)
      | {ts: $ts,
         rate_limits: .rate_limits,
         model: (.model.display_name // ""),
         effort: (.effort.level // ""),
         cwd: (.workspace.current_dir // .cwd // ""),
         ctx_tokens: $ctx}' 2>/dev/null)
  if [ -n "$SNAP_JSON" ]; then
    printf '%s\n' "$SNAP_JSON" > "$SNAP.tmp" && mv "$SNAP.tmp" "$SNAP"
  fi
fi
