#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
python3 -m pip install -e '.[ ]' -q 2>/dev/null || python3 -m pip install -e . -q
exec python3 -m northless_station.app --host 127.0.0.1 --port 8765
