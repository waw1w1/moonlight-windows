#!/bin/sh

# The ImageMagick conversion tool doesn't seem to always generate
# ICO files with background transparency properly. Please validate
# that the output has a transparent background.

convert ../app/res/moonbeam.png -define icon:auto-resize=256,128,64,48,32,16 ../app/moonlight.ico
convert ../app/res/moonbeam.png -resize 64x64 ../app/moonlight_wix.png

echo IMPORTANT: Validate the icon has a transparent background before committing!
