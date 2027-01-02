# Drive it from Claude

FlightDeck comes with an MCP server, `flightdeck-mcp`. Add it to Claude Code
once:

```sh
claude mcp add --scope user flightdeck -- flightdeck-mcp
```

Then ask, for example, "open these two logs in FlightDeck and tell me why the
second one overshoots". Claude can open recordings, move the cursor, select a
segment, compare runs, read signals as numbers, take screenshots, record the
live source and export CSV. It starts FlightDeck if it is not running, and you
see everything it does in the window.

- It cannot send anything to the vehicle, and it never overwrites a file.
- Only your own user can connect, through a socket in `$XDG_RUNTIME_DIR`.
- With several windows open, the first one is driven.

If you built FlightDeck yourself, use `linux/flightdeck_mcp.py` in place of
`flightdeck-mcp`, with `flightdeck` on your `PATH`.
