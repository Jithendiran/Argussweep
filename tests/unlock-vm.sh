#!/bin/bash
# unlock-vm.sh PACKAGE.deb DEBIAN-13-CLOUD-IMAGE.qcow2 POLKIT-DEB-FOLDER
# Checks "Unlock" for real: the installed package, the real systemd limits and the real polkit password question, in a
# throwaway virtual machine (about 45 seconds, no network, no sudo; the image itself is not changed).
# DEBIAN-13-CLOUD-IMAGE: debian-13-genericcloud-amd64.qcow2 from cloud.debian.org. POLKIT-DEB-FOLDER: a folder with the
# packages polkitd, libpolkit-*, libduktape207, sgml-base and xml-core (`apt-get download` fetches them).
# Needs g++, pkg-config, libsystemd-dev and xorriso for the first step, qemu-system-x86, qemu-utils and /dev/kvm for the second.
#   WORK=DIR       where the test disk is made (build/unlock-vm)
#   STEP=prepare   only make the disk; STEP=run only start the machine: for a compiler that lives in a container
set -Eeuo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd -P)
package=$(realpath "$1"); image=$(realpath "$2"); debs=$(realpath "$3")
W=${WORK:-$HERE/../build/unlock-vm}; STEP=${STEP:-all}; mkdir -p "$W"; W=$(realpath "$W")
if [[ $STEP != run ]]; then
rm -rf "$W/seed" "$W/seed.iso"; mkdir "$W/seed"
cp "$HERE"/unlock-vm/{agent.py,run.sh} "$package" "$debs"/{sgml-base,xml-core,libduktape207,libpolkit-agent-1-0,libpolkit-gobject-1-0,polkitd}_*.deb "$W/seed/"
printf 'instance-id: unlock-1\nlocal-hostname: unlock-test\n' > "$W/seed/meta-data"
cat > "$W/seed/user-data" <<CONF
#cloud-config
users:
  - {name: tester, groups: sudo, shell: /bin/bash, lock_passwd: false, passwd: '$(openssl passwd -6 test-only)'}
runcmd:
  - [bash, -c, "mount -L cidata /mnt; bash /mnt/run.sh"]
CONF
read -ra flags < <(pkg-config --cflags --libs libsystemd)
g++ -std=c++20 -O1 "$HERE/unlock-vm/client.cpp" -o "$W/seed/client" "${flags[@]}"
xorrisofs -quiet -V cidata -J -r -o "$W/seed.iso" "$W/seed"
fi
if [[ $STEP == prepare ]]; then exit 0; fi
rm -f "$W/disk.qcow2" "$W/serial.log"
qemu-img create -q -f qcow2 -b "$image" -F qcow2 "$W/disk.qcow2" 8G
timeout 110 qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 1200 -display none -nic user,restrict=on,model=virtio -no-reboot \
    -drive file="$W/disk.qcow2",if=virtio -drive file="$W/seed.iso",media=cdrom,readonly=on -serial file:"$W/serial.log" || true
rm -f "$W/disk.qcow2"
result=$(tr -d '\r' < "$W/serial.log" | sed -n 's/^RESULT //p'); echo "$result"
# expect PATTERN MESSAGE: ends with the message when the result does not contain the pattern.
expect() { grep -Eq -- "$1" <<<"$result" || { echo "FAILED: $2"; exit 1; }; }
expect '^GetProcesses +no-window .*NeedsAdmin' "without the password nothing may be shown"
# The permission belongs to the program that asked, not to everything the person runs.
grep -A3 '^stranger:' <<<"$result" | grep -Eq "^GetProcesses +no-window .*NeedsAdmin" || { echo "FAILED: another program got in: GetProcesses"; exit 1; }
# The hardware readings are for every program of the person at the computer.
grep -A3 '^stranger:' <<<"$result" | grep -Eq "^GetHardware +no-window +ok" || { echo "FAILED: the hardware readings need no password"; exit 1; }
expect '^GetProcessesWithMemoryReads +no-window .*NeedsAdmin' "the reads from RAM need the password"
grep -A5 '^stranger:' <<<"$result" | grep -Eq "^GetProcessesWithMemoryReads +no-window .*NeedsAdmin" || { echo "FAILED: another program got in: GetProcessesWithMemoryReads"; exit 1; }
expect '^GetProcessesWithMemoryReads +no-window +ok' "the reads from RAM after unlocking"
expect '^Unlock +may-ask +ok' "unlocking with the password"
# The kinds of the kernel's memory are behind the password too: refused before, and for another program.
expect '^GetKernelMemory +no-window .*NeedsAdmin' "the kernel's memory list needs the password"
grep -A3 '^stranger:' <<<"$result" | grep -Eq "^GetKernelMemory +no-window .*NeedsAdmin" || { echo "FAILED: another program got the kernel's memory list"; exit 1; }
expect ' 0 still hidden' "every process is readable once unlocked"
expect ' [1-9][0-9]* of root.s have a file open on a drive' "the drives other users' programs use"
# Needs an AMD Zen 4 computer: the machine has the processor of the one it runs on.
if grep -q 'family.*: 25$' /proc/cpuinfo; then expect ' [1-9][0-9]* of root.s have their reads from RAM counted, 0 refused' "the rights to count reads from RAM"; fi
expect ' files of root.s program: [2-9][0-9]* rows' "the open files of a program of root"
expect ' environment of root.s program: [1-9][0-9]* rows' "the variables of a program of root"
[[ $(grep -c '^GetProcessList .* ok' <<<"$result") == 4 ]] || { echo "FAILED: a list that does not exist must be refused"; exit 1; }
expect ' x kernel-cache' "the kernel's memory list"
expect '^ControlProcess +no-window .*NeedsAdmin' "permission to look must not be enough to end a program"
expect "^root's program is gone" "ending a program of root"
expect '^password asked 2 times' "one question for looking, one for ending"
echo "unlock-vm: all passed"
