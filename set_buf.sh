#!/bin/bash
SZ="$1"
case "$SZ" in
  8|16|32|64|128|256|512|1024) ;;
  *) exit 1 ;;
esac
sed -i -E "s/(-p[[:space:]]+)[0-9]+/\1$SZ/" /home/rasmus/raummaschine/run.sh
SVC=$(systemctl list-units --type=service --all | grep -oE "[a-zA-Z0-9_-]*raummaschine[a-zA-Z0-9_-]*\.service" | head -n 1)
sleep 0.3
if [ -n "$SVC" ]; then
  sudo /bin/systemctl restart "$SVC"
fi
