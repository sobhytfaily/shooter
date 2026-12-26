#!/bin/bash
# Puts the levels server on an Ubuntu machine, or updates it. Run as root from the folder with these files. Touches nothing that is already there:
# no web server settings, no firewall, no packages. See docs/levels/README.md.
set -euo pipefail
cd "$(dirname "$0")"
APP=/opt/urban-assault-levels DATA=/var/lib/urban-assault-levels ENV=/etc/urban-assault-levels.env
[ "$(id -u)" = 0 ] || { echo "run it with sudo"; exit 1; }
python3 -c 'import sys, sqlite3; assert sys.version_info >= (3, 9)' || { echo "needs Python 3.9 or newer"; exit 1; }
if ! systemctl is-active -q urban-assault-levels && ss -ltn | grep -q '127.0.0.1:8377 '; then echo "port 8377 is taken by something else"; exit 1; fi
id levels >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin levels
install -d -m 755 $APP; install -d -m 700 -o levels -g levels $DATA
install -m 644 levels.py quests.py shop.py unlocks.json $APP/
if [ -f rules.json ]; then install -m 644 rules.json $APP/; fi
if [ ! -f $ENV ]; then
  (umask 077; printf 'STEAM_KEY=\nBACKUP_KEY=%s\nLEVELS_DATA=%s\n' "$(python3 -c 'import secrets; print(secrets.token_urlsafe(36))')" $DATA > $ENV)
  echo "Now put the Steam key into $ENV (sudo nano $ENV), then: sudo systemctl restart urban-assault-levels"
fi
install -m 644 urban-assault-levels.service /etc/systemd/system/
systemctl daemon-reload; systemctl enable -q urban-assault-levels; systemctl restart urban-assault-levels
for _ in 1 2 3 4 5; do sleep 1; if python3 -c 'import urllib.request; print(urllib.request.urlopen("http://127.0.0.1:8377/v1/health", timeout=3).read().decode())' 2>/dev/null; then echo "running"; exit 0; fi; done
journalctl -u urban-assault-levels -n 20 --no-pager; exit 1
