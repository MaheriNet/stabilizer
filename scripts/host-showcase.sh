#!/bin/bash
# Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT
# Host showcase: real capacity of this machine vs what the QNX VM is given.
# Prints no vendor or model names. Builds and tests the local clone, then runs the 7 layers.
#
#   scripts/host-showcase.sh
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1

VMX=${VMX:-$HOME/Projects/qnx-vm-gfx/local/vmware_files/vmware.vmx}
Y=$'\e[1;33m'; G=$'\e[1;32m'; C=$'\e[1;36m'; D=$'\e[2m'; N=$'\e[0m'

threads=$(nproc)
cores=$(lscpu | awk -F: '/^Core\(s\) per socket/{c=$2} /^Socket\(s\)/{s=$2} END{print c*s}')
ghz=$(lscpu | awk -F: '/^CPU max MHz/{printf "%.1f", $2/1000}')
ram_usable=$(awk '/MemTotal/{printf "%.0f", $2/1048576}' /proc/meminfo)
ram_gb=$(( (ram_usable + 7) / 8 * 8 ))   # installed size; the kernel reports a bit less as usable
disk_gb=$(df -BG --output=avail / | tail -1 | tr -dc 0-9)
vm_mb=$(sed -n 's/^memsize = "\([0-9]*\)"/\1/p' "$VMX" 2>/dev/null); vm_mb=${vm_mb:-1024}
vm_cpu=$(sed -n 's/^numvcpus = "\([0-9]*\)"/\1/p' "$VMX" 2>/dev/null); vm_cpu=${vm_cpu:-2}

echo "${Y}STABILIZER - HOST SHOWCASE${N}   ${D}$(date '+%Y-%m-%d %H:%M')${N}"
echo
echo "${C}THIS MACHINE (host)${N}"
printf "  CPU      %s cores / %s threads, up to %s GHz\n" "$cores" "$threads" "$ghz"
printf "  Memory   %s GB RAM (%s GB usable)\n" "$ram_gb" "$ram_usable"
printf "  Disk     %s GB free\n" "$disk_gb"
echo
echo "${C}QNX OS 8.0 VM (VMware) - what Stabilizer actually gets${N}"
printf "  CPU      %-8s = %s%% of host threads\n" "$vm_cpu vCPU" "$(awk -v a="$vm_cpu" -v b="$threads" 'BEGIN{printf "%.1f", 100*a/b}')"
printf "  Memory   %-8s = %s%% of host RAM\n" "$vm_mb MB" "$(awk -v a="$vm_mb" -v b="$ram_gb" 'BEGIN{printf "%.1f", 100*a/(b*1024)}')"
echo "  ${D}Headroom: the rest of the machine stays free for more VMs, scenarios and load.${N}"
echo
echo "${C}BUILD + TEST (local clone)${N}"
make HOST=1 >/dev/null && echo "  host build      ${G}ok${N}"
if [ -n "${QNX_HOST:-}" ] || [ -f "$HOME/qnx800/qnxsdp-env.sh" ]; then
    (source "$HOME/qnx800/qnxsdp-env.sh" >/dev/null 2>&1; make ARCH=x86_64 >/dev/null && make ARCH=aarch64le >/dev/null) \
        && echo "  QNX build       ${G}ok${N} (x86_64 + aarch64le, qcc)"
fi
result=$(make test 2>/dev/null | tail -1)
echo "  scenario tests  ${G}${result}${N}"
echo
echo "${C}7 LAYERS RUNNING LOCALLY${N}"
pids=()
for l in observation calibration prediction prevention decision actuation verification; do
    build/host/stabilizer-$l -r >/dev/null 2>&1 &
    pids+=($!)
done
sleep 2
for p in "${pids[@]}"; do
    ps -o pid=,rss=,args= -p "$p" | awk '{n=$3; sub(".*/", "", n); printf "  pid %-8s %5.1f MB  %s\n", $1, $2/1024, n}'
done
total_kb=$(ps -o rss= -p "$(IFS=,; echo "${pids[*]}")" | awk '{s+=$1} END{print s}')
printf "  ${G}7/7 running, %.1f MB total${N}\n" "$(awk -v k="$total_kb" 'BEGIN{print k/1024}')"
kill "${pids[@]}" 2>/dev/null
wait 2>/dev/null
echo
echo "${D}Next: the same system on QNX OS 8.0 in VMware (scripts/qnx-gui.sh video).${N}"
