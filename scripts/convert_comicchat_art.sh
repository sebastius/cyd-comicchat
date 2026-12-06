#!/bin/sh
# Rebuild art/ and src/art_data.cpp from Microsoft's Comic Chat repository.
#
#   git clone https://github.com/microsoft/comic-chat
#   scripts/convert_comicchat_art.sh comic-chat
#
# Art Pack 1 first, then the original set: where both have a character with
# the same name (bolo, cro, denise, lynnea), the original v2.5 version wins.
set -e
REPO=${1:-comic-chat}
HERE=$(cd "$(dirname "$0")/.." && pwd)
V25="$REPO/v2.5-beta-1"
[ -d "$V25/comicart" ] || { echo "no $V25/comicart: give the path of a comic-chat clone" >&2; exit 1; }
python3 "$HERE/tools/avb2png.py" "$V25"/artpack1/*.avb "$V25"/artpack1/*.bgb
python3 "$HERE/tools/avb2png.py" "$V25"/comicart/*.avb "$V25"/comicart/*.bgb
shift || true
python3 "$HERE/tools/import_art.py" "$@"
