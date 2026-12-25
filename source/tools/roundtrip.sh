#!/bin/sh
#
#       Disassemble every cartridge, reassemble it, and check the result is identical.
#
set -e
BIN=../../build/tools
TMP=$(mktemp -d)
for cart in ../../disks/carts/*.cvc; do
    name=$(basename $cart .cvc)
    $BIN/cvdis $cart -o $TMP/$name.asm
    $BIN/cvasm $TMP/$name.asm -o $TMP/$name.cvc -q
    if cmp -s $cart $TMP/$name.cvc; then echo "  $name : identical"; else echo "  $name : DIFFERENT"; FAIL=1; fi
done
rm -rf $TMP
[ -z "$FAIL" ]
