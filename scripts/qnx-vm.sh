#!/bin/bash
# Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT
# Manage a QNX 8.0 x86_64 QEMU VM for testing Stabilizer.
# Uses QEMU user-mode networking (no brctl/bridge needed), SSH forwarded to localhost:$SSH_PORT.
#
#   scripts/qnx-vm.sh image    build the VM image (mkqnximage)
#   scripts/qnx-vm.sh start    boot the VM in the background
#   scripts/qnx-vm.sh deploy   copy build/x86_64/stabilizer-* to /tmp on the VM
#   scripts/qnx-vm.sh run      deploy, then run all 7 layers
#   scripts/qnx-vm.sh ssh      open a shell on the VM
#   scripts/qnx-vm.sh console  follow the VM serial console log
#   scripts/qnx-vm.sh stop     shut the VM down
set -euo pipefail

VM_DIR=${VM_DIR:-$HOME/Projects/qnx-vm}
SSH_PORT=${SSH_PORT:-2222}
SSH_KEY=${SSH_KEY:-$HOME/.ssh/id_ed25519.pub}
QEMU=${QEMU:-$(command -v qemu-system-x86_64 || echo /usr/libexec/qemu-kvm)}
PROJECT_DIR=$(cd "$(dirname "$0")/.." && pwd)
SSH_OPTS=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=5)

running() { [ -f "$VM_DIR/output/qemu.pid" ] && kill -0 "$(cat "$VM_DIR/output/qemu.pid")" 2>/dev/null; }

vm_ssh() { ssh "${SSH_OPTS[@]}" -p "$SSH_PORT" root@127.0.0.1 "$@"; }

cmd_image() {
    [ -n "${QNX_HOST:-}" ] || source "$HOME/qnx800/qnxsdp-env.sh" >/dev/null
    mkdir -p "$VM_DIR" && cd "$VM_DIR"
    mkqnximage --type=qemu --arch=x86_64 --ssh-ident="$SSH_KEY"
}

cmd_start() {
    if running; then echo "VM already running"; return; fi
    [ -f "$VM_DIR/output/ifs.bin" ] || cmd_image
    cd "$VM_DIR"
    local kvm=()
    [ -w /dev/kvm ] && kvm=(-enable-kvm -cpu host)
    "$QEMU" -machine pc -smp 2 "${kvm[@]}" -m 1G \
        -drive file=output/disk-qemu,format=raw,if=ide \
        -netdev user,id=net0,hostfwd=tcp:127.0.0.1:"$SSH_PORT"-:22 \
        -device virtio-net-pci,netdev=net0 \
        -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
        -kernel output/ifs.bin -display none -monitor none \
        -serial file:output/qemu.out -pidfile output/qemu.pid -daemonize
    echo -n "Booting QNX"
    for _ in $(seq 60); do
        if vm_ssh -o BatchMode=yes true 2>/dev/null; then echo " ready (ssh -p $SSH_PORT root@127.0.0.1)"; return; fi
        echo -n .; sleep 1
    done
    echo " timed out; see $VM_DIR/output/qemu.out" >&2; exit 1
}

cmd_deploy() {
    running || cmd_start
    scp -O "${SSH_OPTS[@]}" -P "$SSH_PORT" "$PROJECT_DIR"/build/x86_64/stabilizer-* root@127.0.0.1:/tmp/
}

cmd_run() {
    cmd_deploy
    vm_ssh 'uname -a; cd /tmp && for b in stabilizer-*; do ./$b; done'
}

cmd_stop() {
    if running; then kill "$(cat "$VM_DIR/output/qemu.pid")" && echo "VM stopped"; else echo "VM not running"; fi
}

case "${1:-}" in
    image|start|deploy|run|stop) "cmd_$1" ;;
    ssh) shift; vm_ssh "$@" ;;
    console) tail -f "$VM_DIR/output/qemu.out" ;;
    *) sed -n '2,11p' "$0" | sed 's/^# \{0,1\}//'; exit 1 ;;
esac
