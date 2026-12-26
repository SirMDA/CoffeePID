#!/bin/sh
# Compiles the sketch and transfers it together with the data-folder (LittleFS)
# to a WEMOS D1 mini pro connected via USB.
#
# Usage: ./flash.sh [serial port]
#        ./flash.sh --compile-only
#        ./flash.sh --wifi [host]            transfers via wifi instead of USB, the
#                                            host defaults to coffeepid.local
#        ./flash.sh --backup [serial port]   saves the whole flash of the device
#                                            to a file, takes several minutes
#
# Needs arduino-cli with the esp8266 platform and the libraries
# "Adafruit MAX31865 library" and "ArduinoJson" (version 6).
#
# ATTENTION: Disconnect the internal power supply of the CoffeePID from mains
# before you connect the USB cable!
#
# Updates via wifi need a password. It is created on the first run and saved
# to the file "ota_password.h", which is compiled into the sketch. So the first
# transfer has to be done via USB. Keep this file, without it you need USB again.
# An update via wifi only replaces the sketch and the files of the web interface,
# the settings on the device stay untouched.
#
# The data-folder contains the config.json, so the wifi settings and the
# target temperature on the device are reset to the values of that file.
set -e

cd "$(dirname "$0")"

# 160 MHz cpu frequency, 16 MB flash with 14 MB file system
FQBN="esp8266:esp8266:d1_mini_pro:xtal=160,eesz=16M14M"

# file system layout of the flash size chosen above (see boards.txt of the platform)
FS_START=0x200000
FS_END=0xFFA000
FS_PAGE=256
FS_BLOCK=8192

BUILD_DIR="build"
ESP_DIR="$HOME/Library/Arduino15/packages/esp8266"

find_port() {
  PORT="$1"
  if [ -z "$PORT" ]; then
    PORT=$(ls /dev/cu.usbserial* /dev/cu.wchusbserial* /dev/cu.SLAB_USBtoUART* 2>/dev/null | head -1)
  fi

  if [ -z "$PORT" ]; then
    echo "X no serial port found - is the board connected with a data cable?"
    echo "  available ports:"
    ls /dev/cu.* | sed 's/^/  /'
    exit 1
  fi
}

PYTHON=$(ls "$ESP_DIR"/tools/python3/*/python3 | tail -1)
UPLOAD_PY=$(ls "$ESP_DIR"/hardware/esp8266/*/tools/upload.py | tail -1)

if [ "$1" = "--backup" ]; then
  find_port "$2"

  BACKUP_FILE="backup-$(date +%Y%m%d-%H%M%S).bin"
  echo "* saving the flash of the device to $BACKUP_FILE via $PORT"
  # upload.py can only write, so esptool is called directly for reading
  TOOLS_DIR=$(dirname "$UPLOAD_PY")
  PYTHONPATH="$TOOLS_DIR/pyserial" "$PYTHON" "$TOOLS_DIR/esptool/esptool.py" --chip esp8266 --port "$PORT" --baud 460800 read_flash 0x0 0x1000000 "$BACKUP_FILE"
  echo "* done"
  exit 0
fi

# the password for updates via wifi, see above
if [ ! -f ota_password.h ]; then
  echo "* creating ota_password.h with a new password for updates via wifi"
  ( umask 077; printf '#define OTA_PASSWORD "%s"\n' "$(openssl rand -hex 16)" > ota_password.h )
fi

OTA_PASSWORD=$(sed -n 's/^#define OTA_PASSWORD "\(.*\)"$/\1/p' ota_password.h)

echo "* compiling sketch"
arduino-cli compile -b "$FQBN" --build-path "$BUILD_DIR" .

echo "* creating file system image"
MKLITTLEFS=$(ls "$ESP_DIR"/tools/mklittlefs/*/mklittlefs | tail -1)
"$MKLITTLEFS" -c data -p $FS_PAGE -b $FS_BLOCK -s $((FS_END - FS_START)) "$BUILD_DIR/littlefs.bin" > /dev/null

if [ "$1" = "--compile-only" ]; then
  echo "* done, nothing transferred"
  exit 0
fi

if [ "$1" = "--wifi" ]; then
  HOST="${2:-coffeepid.local}"

  if [ -z "$OTA_PASSWORD" ]; then
    echo "X no password found in ota_password.h"
    exit 1
  fi

  # the machine goes into standby with the first file and restarts after the sketch
  echo "* transferring web interface to $HOST"
  for FILE in $(cd data && find www -name '*.gz' | sort); do
    echo "  $FILE"
    curl --silent --show-error --fail --max-time 60 --output /dev/null \
      --header "X-Update-Password: $OTA_PASSWORD" \
      --form "file=@data/$FILE" "http://$HOST/ajax_upload_file?path=/$FILE"
  done

  echo "* transferring sketch to $HOST"
  "$PYTHON" -I "$(dirname "$UPLOAD_PY")/espota.py" -i "$HOST" -p 8266 --auth="$OTA_PASSWORD" -r -f "$BUILD_DIR/CoffeePID.ino.bin"

  echo "* done - the CoffeePID restarts now"
  exit 0
fi

find_port "$1"

echo "* transferring sketch via $PORT"
arduino-cli upload -b "$FQBN" -p "$PORT" --input-dir "$BUILD_DIR" .

echo "* transferring file system via $PORT"
"$PYTHON" -I "$UPLOAD_PY" --chip esp8266 --port "$PORT" --baud 460800 --before default_reset --after hard_reset write_flash $FS_START "$BUILD_DIR/littlefs.bin"

echo "* done - the CoffeePID restarts now"
