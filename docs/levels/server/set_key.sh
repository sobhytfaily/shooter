#!/bin/bash
# Asks for the Steam Web API key without showing it, stores it for the levels server only, and tries it. Run by the owner, on the server.
cd "$(dirname "$0")" || exit 1
read -rsp 'Paste the Steam key and press Enter (it stays invisible): ' K; echo
K="$(printf %s "$K" | tr -d '[:space:]')"
[[ "$K" =~ ^[0-9A-Fa-f]{32}$ ]] || { echo "That is not a Steam key: it has 32 letters and digits. Nothing changed."; exit 1; }
umask 077; { echo "STEAM_KEY=$K"; grep -v '^STEAM_KEY=' levels.env; } > levels.env.new && mv levels.env.new levels.env; unset K
docker compose up -d >/dev/null 2>&1 || { echo "The server did not start again"; exit 1; }
sleep 3
docker exec -i urban-assault-levels python3 - <<'P'
import os, urllib.request, urllib.error, urllib.parse
q = urllib.parse.urlencode({'key': os.environ['STEAM_KEY'], 'appid': 4797420, 'ticket': '00', 'identity': 'urban-assault-levels'})
try: code = urllib.request.urlopen('https://partner.steam-api.com/ISteamUserAuth/AuthenticateUserTicket/v1/?' + q, timeout=15).status
except urllib.error.HTTPError as e: code = e.code
print('Steam accepts the key. All done.' if code in (200, 400) else 'Steam refuses the key (%s). Is the list of addresses in Steamworks right? A new key can take a few minutes.' % code)
P
