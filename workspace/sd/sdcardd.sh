#!/bin/bash
# sdcardd: waits for news of the SD card (sc6820i_sd.c) and brings its files to /private/var/mobile/Media/SDCARD
AT=/private/var/mobile/Media/SDCARD
LOG=/private/var/log/sdcard.log
off() { UMOUNT="$AT" UMFORCE=$1 DYLD_INSERT_LIBRARIES=/usr/lib/sc6820i_um.dylib /bin/date >> $LOG 2>&1; }
out() { if mount | grep -q " on $AT "; then off 1; fi; rmdir "$AT" 2>/dev/null; }
out
exec 3</dev/sdnews
while line=$(dd bs=32 count=1 <&3 2>/dev/null) && [ -n "$line" ]; do     # one reading, one piece of news
    set -- $line
    echo "$(date) $line" >> $LOG
    out
    [ "$1" = in ] || continue
    if [ "$3" != fat ]; then echo "  this kind cannot be read yet" >> $LOG; continue; fi
    dev=sd0s$2
    how=
    # Only looks. A card with real mistakes on it is not written to: its files belong to somebody.
    if ! fsck_msdos -n /dev/r$dev > /private/var/tmp/sdcheck.txt 2>&1; then
        how="-o rdonly"; echo "  has mistakes, only to be read" >> $LOG; tail -5 /private/var/tmp/sdcheck.txt >> $LOG
    fi
    [ -e /private/var/root/sd.readonly ] && how="-o rdonly"
    mkdir -p "$AT"; chown mobile:mobile "$AT"
    if mount_msdos -u 501 -g 501 -m 755 $how /dev/$dev "$AT" >> $LOG 2>&1; then
        echo "  there: $(mount | grep SDCARD)" >> $LOG
    else
        echo "  mounting failed" >> $LOG; rmdir "$AT"
    fi
done
