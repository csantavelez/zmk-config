#!/usr/bin/env python3
"""Mirror the current model and reasoning effort to the macro pad.

Works from either source, because neither covers both front ends:

  * the statusLine hook, which carries model and effort directly, but only
    runs in the terminal UI -- the desktop app never calls it;
  * any ordinary hook (Stop, SessionStart), which runs everywhere but only
    carries transcript_path, so the values are read back out of the
    transcript's last assistant entry.

Weekly and daily limits are deliberately absent: they are in neither the
statusline payload nor the transcript, and no CLI reports them.

Set CLAUDE_PAD_PORT to pin the device if you have other boards plugged in;
otherwise the first matching port wins.

Every run overwrites a one-line report at $TMPDIR/claude_pad_status.log, so
"is this even running?" is answerable without guessing.
"""

import glob
import json
import os
import sys
import tempfile
import time

PORT_GLOB = "/dev/cu.usbmodem*"  # cu, not tty: tty blocks waiting for carrier
REPORT = os.path.join(tempfile.gettempdir(), "claude_pad_status.log")
TAIL_BYTES = 256 * 1024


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


def pretty_model(model_id):
    """claude-opus-5 -> Opus 5; claude-sonnet-5-5 -> Sonnet 5.5."""
    parts = model_id.split("-")
    if len(parts) < 2 or parts[0] != "claude" or not parts[1].isalpha():
        return model_id
    version = ".".join(p for p in parts[2:] if p.isdigit())
    return (parts[1].capitalize() + " " + version).strip()


def assistant_entries(text):
    for line in text.splitlines():
        try:
            entry = json.loads(line)
        except ValueError:
            continue  # a partial first line when reading only the tail
        if entry.get("type") == "assistant":
            yield entry


def last_assistant(path):
    with open(path, "rb") as fh:
        fh.seek(0, os.SEEK_END)
        size = fh.tell()
        fh.seek(max(0, size - TAIL_BYTES))
        tail = fh.read().decode("utf-8", "replace")

    found = None
    for entry in assistant_entries(tail):
        found = entry
    if found is not None or size <= TAIL_BYTES:
        return found

    # One entry can be larger than the tail we read; fall back to the lot.
    with open(path, encoding="utf-8", errors="replace") as fh:
        for entry in assistant_entries(fh.read()):
            found = entry
    return found


def from_transcript(path):
    if not path or not os.path.exists(path):
        return None, ""
    try:
        entry = last_assistant(path)
    except OSError as err:
        report("cannot read transcript: {}".format(err))
        return None, ""
    if entry is None:
        return None, ""
    model = (entry.get("message") or {}).get("model") or entry.get("requestedModel")
    effort = entry.get("perTurnEffort") or entry.get("effort") or ""
    return (pretty_model(model) if model else None), effort


def main():
    try:
        payload = json.load(sys.stdin)
    except (ValueError, OSError) as err:
        report("bad payload: {}".format(err))
        return 0

    model = (payload.get("model") or {}).get("display_name")
    effort = (payload.get("effort") or {}).get("level") or ""
    if not model:
        model, effort = from_transcript(payload.get("transcript_path"))
    if not model:
        report("no model in payload ({}) or transcript".format(
            payload.get("hook_event_name", "statusLine")))
        return 0

    # statusLine renders stdout as the status line; hooks ignore it.
    print(" ".join(part for part in (model, effort) if part))
    push("{}|{}".format(model, effort))
    return 0


if __name__ == "__main__":
    sys.exit(main())
