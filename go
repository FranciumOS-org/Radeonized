#!/bin/bash
# Shortcut for the Linux live USB: fetch the DP capture scripts onto Extra Storage and run.
set -e
cd "/media/ubuntu/Extra Storage" || { echo "open Extra Storage in Files first"; exit 1; }
for f in amdgpu_dp_trace.sh dp_dump.py; do
    wget -O "$f" "https://raw.githubusercontent.com/FranciumOS-org/Radeonized/main/tools/linux/$f"
done
exec env RBG_FTRACE=0 bash amdgpu_dp_trace.sh normal
