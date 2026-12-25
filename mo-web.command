#!/bin/sh
# Double-click in Finder to open the live page.
cd "$(dirname "$0")" || exit 1
PATH="/opt/homebrew/bin:/usr/local/bin:$PATH" exec python3 tools/web_live.py
