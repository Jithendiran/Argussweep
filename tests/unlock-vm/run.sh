#!/bin/bash
# As root in the throwaway machine: install, then sign the test user in on the real screen (tty1), as polkit wants it.
exec >/dev/ttyS0 2>&1
mkdir -p /opt/t; cp /mnt/* /opt/t; chmod 755 /opt/t/client; chmod 666 /dev/ttyS0
dpkg -i /opt/t/{sgml-base,xml-core}_*.deb /opt/t/libduktape*.deb /opt/t/libpolkit*.deb /opt/t/polkitd_*.deb | tail -2
dpkg --force-depends -i /opt/t/argussweep_*.deb 2>/dev/null | tail -1
systemctl daemon-reload; systemctl reload dbus
echo 2 > /proc/sys/kernel/perf_event_paranoid   # the normal value of Linux; Debian's 3 lets nobody count, see memory-reads.md
nohup sleep 98765 >/dev/null 2>&1 &
mkdir -p /etc/systemd/system/getty@tty1.service.d
printf '[Service]\nExecStart=\nExecStart=-/sbin/agetty --autologin tester --noclear tty1 linux\n' > /etc/systemd/system/getty@tty1.service.d/a.conf
echo '[ -e /tmp/started ] || { touch /tmp/started; loginctl show-session $XDG_SESSION_ID -p Seat -p Active -p Remote | tr "\n" " " >/dev/ttyS0; echo >/dev/ttyS0; python3 /opt/t/agent.py >/tmp/agent.log 2>&1; touch /tmp/done; }' > /home/tester/.profile
chown tester: /home/tester/.profile
systemctl daemon-reload; systemctl restart getty@tty1
for i in $(seq 60); do [ -e /tmp/done ] && break; sleep 1; done
echo "RESULT journal:"; journalctl -u argussweep-helper -o cat | tail -12
echo "FINISHED"; poweroff
