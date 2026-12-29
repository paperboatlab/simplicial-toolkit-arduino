#!/bin/sh
# upload.sh PORT HEX: sends a program to an Uno R3 as the toolkit does. Flash only, never the EEPROM: the
# bootloader of an Uno would write an EEPROM file into flash.
#   AVRDUDE=<avrdude's folder, with bin/ and etc/>
set -eu
: "${AVRDUDE:?the folder of avrdude, with bin/ and etc/ in it}"
exec "$AVRDUDE/bin/avrdude" -C "$AVRDUDE/etc/avrdude.conf" -c arduino -p atmega328p -P "$1" -b 115200 -D -U "flash:w:$2:i"
