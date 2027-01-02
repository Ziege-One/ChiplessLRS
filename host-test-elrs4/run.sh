#!/bin/sh
# Checks esp-sdr-main/main/targets/esp32s3/elrs_link.c against an ExpressLRS source tree.
# Usage: run.sh <path to an ExpressLRS checkout, e.g. tag 4.1.0>. Needs cc and c++.
set -eu
if [ $# -ne 1 ] || [ ! -f "$1/src/lib/OTA/OTA.cpp" ]; then
    echo "usage: $0 <ExpressLRS checkout>" >&2
    exit 2
fi
S=$(cd "$1/src" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
C="$HERE/../esp-sdr-main/main/targets/esp32s3"
B=$(mktemp -d)
trap 'rm -rf "$B"' EXIT
# TLMratioEnumToValue is taken from the checkout's common.cpp, which does not build on a host as a whole.
{ echo '#include "common.h"'; awk '/^uint8_t ICACHE_RAM_ATTR TLMratioEnumToValue/,/^}/' "$S/src/common.cpp"; } > "$B/tlm.cpp"
grep -q TLMratioEnumToValue "$B/tlm.cpp" || { echo "TLMratioEnumToValue not found in $S/src/common.cpp" >&2; exit 1; }
INC=""
for d in "$S"/lib/*/; do INC="$INC -I$d"; done
cc -std=c11 -Wall -Wextra -O1 -c "$C/elrs_link.c" -o "$B/elrs_link.o"
# shellcheck disable=SC2086
c++ -std=c++11 -O1 -w -DPROGMEM= -DUNIT_TEST=1 -DTARGET_NATIVE -DRADIO_SX128X=1 -DRADIO_SNR_SCALE=4 \
    -I"$S/include" $INC -I"$C" "$HERE/ref_test.cpp" "$HERE/stubs.cpp" "$B/tlm.cpp" \
    "$S/lib/OTA/OTA.cpp" "$S/lib/CRC/crc.cpp" "$S/lib/FHSS/FHSS.cpp" "$S/lib/FHSS/random.cpp" \
    "$S/lib/StubbornSender/stubborn_sender.cpp" "$S/lib/StubbornReceiver/stubborn_receiver.cpp" "$B/elrs_link.o" -o "$B/ref_test"
"$B/ref_test"
