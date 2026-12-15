#!/bin/bash
/usr/bin/amixer -c 0 cset numid=3 0
/usr/bin/timeout 1 /usr/bin/aplay -D hw:USB24049365 -f S32_LE -r 48000 -c 10 /dev/zero >/dev/null 2>&1
/usr/bin/amixer -c 0 cset numid=3 1
sleep 2
/usr/bin/jackd -S -R -d alsa -d hw:USB24049365 -r 48000 -p 16 -n 3 &
JACK_PID=$!
sleep 2
/home/rasmus/raummaschine/raummaschine-headless 8080 &
RM_PID=$!
sleep 3
/usr/bin/jack_connect system:capture_1 "Raummaschine Host:in_1"
/usr/bin/jack_connect system:capture_2 "Raummaschine Host:in_2"
/usr/bin/jack_connect "Raummaschine Host:out_1" system:playback_1
/usr/bin/jack_connect "Raummaschine Host:out_2" system:playback_2
wait
kill $RM_PID $JACK_PID 2>/dev/null
