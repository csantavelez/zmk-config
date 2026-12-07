#!/usr/bin/env python3
"""Claude Code statusLine hook: mirror model and effort to the macro pad.

Point settings.json's statusLine.command at this file. It prints the status
line on stdout as usual and pushes the same two fields to the pad over USB
serial, where the firmware renders them on the nice!view.

Weekly and daily limits are deliberately absent: Claude Code does not put
them in the statusline payload, so there is nothing here to forward.

Set CLAUDE_PAD_PORT to pin the device if you have other boards plugged in;
otherwise the first matching port wins.

Every run overwrites a one-line report at $TMPDIR/claude_pad_status.log, so
"is the hook even running?" is answerable without guessing. It overwrites
rather than appends because this runs on every render.
"""

import glob
import json
import os
import sys
import tempfile
import time

PORT_GLOB = "/dev/cu.usbmodem*"  # cu, not tty: tty blocks waiting for carrier
REPORT = os.path.join(tempfile.gettempdir(), "claude_pad_status.log")


def report(message):
    try:
        with open(REPORT, "w") as fh:
            fh.write("{} {}\n".format(time.strftime("%H:%M:%S"), message))
    except OSError:
        pass


def push(text):
    port = os.environ.get("CLAUDE_PAD_PORT")
    candidates = [port] if port else sorted(glob.glob(PORT_GLOB))
    if not candidates:
        report("no port matching " + PORT_GLOB)
        return

    errors = []
    for candidate in candidates:
        try:
            with open(candidate, "w") as fh:
                fh.write(text + "\n")
            report("wrote {!r} to {}".format(text, candidate))
            return
        except OSError as err:
            errors.append("{}: {}".format(candidate, err))
    report("all ports failed: " + "; ".join(errors))


def main():
    try:
        payload = json.load(sys.stdin)
    except (ValueError, OSError) as err:
        report("bad payload: {}".format(err))
        return 0

    model = (payload.get("model") or {}).get("display_name") or "?"
    effort = (payload.get("effort") or {}).get("level") or ""

    print(" ".join(part for part in (model, effort) if part))
    push("{}|{}".format(model, effort))
    return 0


if __name__ == "__main__":
    sys.exit(main())
