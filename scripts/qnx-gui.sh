#!/bin/bash
# Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT
# Run the Stabilizer demo in a graphical QNX 8.0 VMware VM.
# Requires VMware Workstation and the "Screen Board Support VMware (vmwgfx)" SDP package.
#
#   scripts/qnx-gui.sh image          build the graphics VM image (mkqnximage --type=vmware --graphics=yes)
#   scripts/qnx-gui.sh start          power on the VM in VMware (opens the VMware window)
#   scripts/qnx-gui.sh run            build, deploy and start the 4-part demo:
#                                     machine | stabilizer  /  command line | explanation
#   scripts/qnx-gui.sh video [NAME] [--boot]
#                                     same, but the command line types scripts/demo/NAME.txt
#                                     by itself (default: tour; or incidents, aircraft, train, car, drone, space)
#   scripts/qnx-gui.sh record [NAME] [--boot]
#                                     same as video, and records the QNX display to an MP4 in
#                                     $MEDIA_DIR/raw (VMware's VNC on 127.0.0.1 + GStreamer + ffmpeg)
#   scripts/qnx-gui.sh resources RAM CPUS   give the VM RAM (e.g. 512M, 1G) and CPUS vCPUs
#   scripts/qnx-gui.sh stress         load the layers, run all 5 scenarios, report QNX CPU/memory
#   scripts/qnx-gui.sh ssh            open a shell on the VM
#   scripts/qnx-gui.sh stop           power off the VM
set -euo pipefail

VM_DIR=${VM_DIR:-$HOME/Projects/qnx-vm-gfx}
APPS="stabilizer-demo stabilizer-term"
SSH_KEY=${SSH_KEY:-$HOME/.ssh/id_ed25519.pub}
QNX_USER=${QNX_USER:-kouroshmaheri}        # real QNX user the command line runs as
QNX_HOSTNAME=${QNX_HOSTNAME:-qnx}
PROJECT_DIR=$(cd "$(dirname "$0")/.." && pwd)
VMX=$VM_DIR/local/vmware_files/vmware.vmx
MEDIA_DIR=${MEDIA_DIR:-$(dirname "$PROJECT_DIR")/stabilizer-media}   # recordings, outside the repo
VNC_PORT=${VNC_PORT:-5907}
SSH_OPTS=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=5 -o BatchMode=yes)

qnx_env() { [ -n "${QNX_HOST:-}" ] || source "$HOME/qnx800/qnxsdp-env.sh" >/dev/null; }

running() { vmrun list 2>/dev/null | grep -qF "$VMX"; }

# The VM gets its address from VMware's NAT DHCP server; look it up by MAC.
vm_ip() {
    local mac lease
    mac=$(grep -i '^ethernet0.address ' "$VMX" | cut -d'"' -f2 | tr 'A-F' 'a-f')
    lease=/etc/vmware/vmnet8/dhcpd/dhcpd.leases
    # newest lease for this MAC (vmnet-dhcpd does not keep the file in time order)
    [ -r "$lease" ] && awk -v mac="$mac" '
        /^lease/ {ip=$2; t=""}
        /^[ \t]*starts/ {t=$3 " " $4}
        tolower($0) ~ mac && t >= best {best=t; found=ip}
        END {if (found) print found}' "$lease"
}

vm_ssh() { ssh "${SSH_OPTS[@]}" "root@$(vm_ip)" "$@"; }

# Build the image once; mkqnximage remembers the options in $VM_DIR/local/options.
# The QNX user gets a random password, saved (mode 600) outside the repository.
cmd_image() {
    qnx_env
    mkdir -p "$VM_DIR" && cd "$VM_DIR"
    local pass_file="$VM_DIR/qnx-user-password.txt" pass
    if [ -f "$pass_file" ]; then
        pass=$(sed -n 's/^password: //p' "$pass_file")
    else
        pass=$(head -c 32 /dev/urandom | base64 | tr -dc 'A-Za-z0-9' | head -c 14)
        (umask 077 && printf 'QNX VM user: %s\npassword: %s\n' "$QNX_USER" "$pass" >"$pass_file")
    fi
    mkqnximage --type=vmware --arch=x86_64 --graphics=yes --ssh-ident="$SSH_KEY" \
        --hostname="$QNX_HOSTNAME" --users="+$QNX_USER/$pass"
}

cmd_start() {
    if ! running; then
        [ -f "$VM_DIR/local/options" ] && [ -f "$VM_DIR/output/ifs.bin" ] || cmd_image
        qnx_env
        cd "$VM_DIR" && mkqnximage --run
    fi
    echo -n "Waiting for QNX"
    for _ in $(seq 90); do
        if [ -n "$(vm_ip)" ] && vm_ssh true 2>/dev/null; then echo " ready (root@$(vm_ip))"; return; fi
        echo -n .; sleep 1
    done
    echo " timed out" >&2; exit 1
}

# Display layout (1280x768): 36px yellow title bar, then 4 quadrants of 640x366.
TERM_GEOM="-x 0 -y 402 -w 640 -h 366"

deploy() {
    qnx_env
    make -C "$PROJECT_DIR" ARCH=x86_64 >/dev/null
    cmd_start
    # Stop the old apps, then unlink the binaries: QNX refuses to overwrite a running executable.
    vm_ssh "for a in $APPS stabilizer-gui stabilizer-scenes; do slay -Q -f \$a; done; for i in 1 2 3 4 5 6 7 8 9 10; do pidin -f n | grep -q -e stabilizer-demo -e stabilizer-term -e stabilizer-gui -e stabilizer-scenes || break; sleep 1; done; rm -rf /tmp/stabilizer /tmp/stabilizer-* /tmp/demo"
    scp -O "${SSH_OPTS[@]}" "$PROJECT_DIR"/build/x86_64/stabilizer "$PROJECT_DIR"/build/x86_64/stabilizer-* "root@$(vm_ip):/tmp/"
    scp -O -r "${SSH_OPTS[@]}" "$PROJECT_DIR"/scripts/demo "root@$(vm_ip):/tmp/demo"
    # Content loaded at runtime from the QNX command line (title bar, notice pages).
    vm_ssh 'rm -rf /data/stabilizer'
    scp -O -r "${SSH_OPTS[@]}" "$PROJECT_DIR"/content "root@$(vm_ip):/data/stabilizer"
    vm_ssh 'chmod 755 /data/stabilizer && chmod 644 /data/stabilizer/*'
}

# $1: extra stabilizer-term arguments, $2: extra stabilizer-demo arguments
launch() {
    vm_ssh "cd /tmp && (./stabilizer-demo ${2:-} >/tmp/stabilizer-demo.log 2>&1 &) && sleep 1 \
        && (./stabilizer-term $TERM_GEOM -u $QNX_USER $1 >/tmp/stabilizer-term.log 2>&1 &) \
        && sleep 1 && for a in $APPS; do pidin -f n | grep -q \$a || { echo \"\$a failed to start\"; exit 1; }; done"
}

cmd_run() {
    deploy
    launch "" && echo "Running 4-part demo; click the command line (bottom-left) and type: stabilizer help"
}

cmd_video() {
    local name=tour boot=0 arg
    for arg in "$@"; do
        case "$arg" in --boot) boot=1 ;; *) name=$arg ;; esac
    done
    [ -f "$PROJECT_DIR/scripts/demo/$name.txt" ] || { echo "no script scripts/demo/$name.txt" >&2; exit 1; }
    if [ "$boot" = 1 ]; then
        echo "Rebooting QNX so the boot is on the recording - start recording the VMware window now"
        cmd_stop
        sleep 3
    fi
    deploy
    # The tour starts bare: command line full screen, title and notice loaded from /data/stabilizer.
    local demo_args=""
    [ "$name" = tour ] && demo_args="-w"
    launch "-r /tmp/demo/$name.txt" "$demo_args" && echo "Presenter script '$name' is typing in the QNX command line"
}

# VMware's own VNC server shows the QNX display; bound to 127.0.0.1 only. Changing it needs the VM off.
vnc_enable() {
    grep -q '^RemoteDisplay.vnc.enabled = "TRUE"' "$VMX" && return
    cmd_stop >/dev/null
    sed -i '/^RemoteDisplay\.vnc/d' "$VMX"
    printf 'RemoteDisplay.vnc.enabled = "TRUE"\nRemoteDisplay.vnc.port = "%s"\nRemoteDisplay.vnc.ip = "127.0.0.1"\n' \
        "$VNC_PORT" >>"$VMX"
}

# Playing time of a presenter script, with the typing speed of stabilizer-term (slow end).
script_seconds() {
    awk '/^#pause/ {t += $2; next} /^#/ || /^$/ {next}
         {t += 0.5 + length($0) * 0.08 + gsub(/ /, " ") * 0.06 + 1.1} END {printf "%d\n", t + 1}' "$1"
}

cmd_record() {
    local name=tour boot=0 arg
    for arg in "$@"; do
        case "$arg" in --boot) boot=1 ;; *) name=$arg ;; esac
    done
    local script="$PROJECT_DIR/scripts/demo/$name.txt"
    [ -f "$script" ] || { echo "no script scripts/demo/$name.txt" >&2; exit 1; }
    for tool in gst-launch-1.0 ffmpeg; do
        command -v $tool >/dev/null || { echo "$tool is needed for recording" >&2; exit 1; }
    done
    vnc_enable
    [ "$boot" = 1 ] && cmd_stop
    mkdir -p "$MEDIA_DIR/raw"
    local out log fifo
    out="$MEDIA_DIR/raw/$name-$(date +%Y%m%d-%H%M%S).mp4"
    log="${out%.mp4}.log"
    fifo=$(mktemp -u) && mkfifo "$fifo"
    ffmpeg -hide_banner -loglevel error -y -f rawvideo -pix_fmt yuv420p -s 1280x768 -r 30 -i "$fifo" \
        -c:v libx264 -preset veryfast -crf 16 -pix_fmt yuv420p "$out" 2>>"$log" &
    local ff=$! stop pidf
    stop=$(mktemp -u) pidf=$(mktemp -u)
    # The recorder connects as soon as the VM's VNC port is up, so a reboot is on the recording.
    # VMware drops VNC clients when QNX changes the display mode (boot console -> Screen), so it
    # reconnects; every frame is scaled to 1280x768 and the pipe to ffmpeg stays open throughout.
    ( exec 3>"$fifo"
      until [ -e "$stop" ]; do
          if ss -ltn | grep -q "127.0.0.1:$VNC_PORT "; then
              gst-launch-1.0 -e -q rfbsrc host=127.0.0.1 port="$VNC_PORT" view-only=true do-timestamp=true \
                  ! videoconvert ! videoscale add-borders=true ! videorate \
                  ! video/x-raw,format=I420,width=1280,height=768,pixel-aspect-ratio=1/1,framerate=30/1 \
                  ! fdsink fd=3 2>>"$log" &
              echo $! >"$pidf"
              wait $! || true
          fi
          sleep 0.3
      done ) &
    local rec=$!
    echo "Recording the QNX display to $out"
    if [ "$boot" = 1 ]; then cmd_video "$name" --boot; else cmd_video "$name"; fi
    local secs
    secs=$(script_seconds "$script")
    echo "Script plays for about ${secs}s; recording until it ends"
    sleep "$secs"
    sleep 4
    touch "$stop"
    kill -INT "$(cat "$pidf")" 2>/dev/null || true
    wait "$rec" || true
    wait "$ff" || true
    rm -f "$stop" "$pidf"
    rm -f "$fifo"
    echo "Saved $out ($(ffmpeg -hide_banner -i "$out" 2>&1 | sed -n 's/.*Duration: \([^,]*\).*/\1/p'))"
}

cmd_resources() {
    local ram=${1:?usage: resources RAM CPUS} cpus=${2:?usage: resources RAM CPUS}
    cmd_stop
    qnx_env
    cd "$VM_DIR" && mkqnximage --ram="$ram" --cpu="$cpus" >/dev/null
    grep -E '^(memsize|numvcpus)' "$VMX"
}

# Run the full load on QNX and report what it costs, measured on QNX itself.
cmd_stress() {
    vm_ssh 'S="on -u '"$QNX_USER"' /tmp/stabilizer"
        $S load >/dev/null && $S start all >/dev/null
        sleep 8
        echo "== QNX during stress: 7 layers loaded + 5 scenarios running"
        $S monitor | sed -n "1,3p"
        hogs -i 1 -s 5 -% 0 2>/dev/null | awk "NR==1 || /idle|stabilizer|screen|drm/" | tail -12
        sleep 10
        $S list'
}

# QNX has no VMware Tools, so "vmrun stop soft" would hang: shut QNX down over SSH instead.
cmd_stop() {
    if ! running; then echo "VM not running"; return; fi
    vm_ssh 'shutdown -b' >/dev/null 2>&1 || true
    for _ in $(seq 15); do running || { echo "VM stopped"; return; }; sleep 1; done
    vmrun stop "$VMX" hard && echo "VM stopped"
}

case "${1:-}" in
    image|start|run|stop) "cmd_$1" ;;
    video) shift; cmd_video "$@" ;;
    record) shift; cmd_record "$@" ;;
    resources) shift; cmd_resources "$@" ;;
    stress) cmd_stress ;;
    ssh) shift; vm_ssh "$@" ;;
    *) sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'; exit 1 ;;
esac
