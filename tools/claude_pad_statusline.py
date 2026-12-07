#!/usr/bin/env python3
"""Claude Code statusLine hook: mirror model and effort to the macro pad.

Point settings.json's statusLine.command at this file. It prints the status
line on stdout as usual and pushes the same two fields to the pad over USB
serial, where the firmware renders them on the nice!view.

Weekly and daily limits are deliberately absent: Claude Code does not put
them in the statusline payload, so there is nothing here to forward.

Set CLAUDE_PAD_PORT to pin the device if you have other boards plugged in;
otherwise the first matching port wins.
"""

import glob
import json
import os
import sys

PORT_GLOB = "/dev/cu.usbmodem*"  # cu, not tty: tty blocks waiting for carrier


def push(text):
    port = os.environ.get("CLAUDE_PAD_PORT")
    candidates = [port] if port else sorted(glob.glob(PORT_GLOB))
    for candidate in candidates:
        try:
            with open(candidate, "w") as fh:
                fh.write(text + "\n")
            return
        except OSError:
            continue


def main():
    try:
        payload = json.load(sys.stdin)
    except (ValueError, OSError):
        return 0

    model = (payload.get("model") or {}).get("display_name") or "?"
    effort = (payload.get("effort") or {}).get("level") or ""

    print(" ".join(part for part in (model, effort) if part))
    push("{}|{}".format(model, effort))
    return 0


if __name__ == "__main__":
    sys.exit(main())
