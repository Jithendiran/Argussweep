# Answers the text password window of polkit, as a person would.
import os, pty, subprocess, sys, time, select
victim = subprocess.check_output(["pgrep", "-u", "root", "-f", "sleep 98765"], text=True).split()[0]
client = subprocess.Popen(["/opt/t/client", victim], stdout=open("/tmp/client.log", "w"))
pid, fd = pty.fork()
if pid == 0:
    os.execvp("pkttyagent", ["pkttyagent", "--process", str(client.pid)])
asked, seen = 0, b""
while client.poll() is None:
    if select.select([fd], [], [], 0.3)[0]:
        try: seen += os.read(fd, 4096)
        except OSError: break
        if b"assword:" in seen:
            asked += 1; seen = b""; time.sleep(0.3); os.write(fd, b"test-only\n")
client.wait()
with open("/dev/ttyS0", "w") as out:
    out.write(open("/tmp/client.log").read() + f"RESULT password asked {asked} times\n")
