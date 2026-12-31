# Run by accuracy.sh. Every value of the service is compared with an independent source read just before and just after
# it; a value outside what those two readings (plus a stated tolerance) allow is reported as DIFFERENT.
import ctypes
import glob
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import threading
import time
import wave

CTL, SCRATCH = sys.argv[1], sys.argv[2]
MIB = 1024 * 1024
WRITE_RATE = 8 * MIB
DOWNLOAD_RATE = 1 * MIB
FILES_REFRESH = 7  # seconds: the service reads open files every fifth time (kOpenFilesRefreshSamples)
DOWNLOAD = "https://deb.debian.org/debian/dists/trixie/main/Contents-amd64.gz"
OK = 0  # reading status

BUS_NAME = b"io.github.jithendiran.Argussweep.Monitor1"

results = []  # (good, area, what, app, other)
skipped = []  # what this computer or this run cannot check, and why


def read(path, default=""):
    """The text of a file without blanks around it, or `default`."""
    try:
        with open(path, errors="replace") as file:
            return file.read().strip()
    except OSError:
        return default


def number(path, scale=1.0):
    """The whole number in a file, times `scale`; None when there is none."""
    text = read(path)
    return int(text) * scale if re.fullmatch(r"-?\d+", text) else None


def run(*command):
    """What a program prints."""
    return subprocess.run(command, capture_output=True, text=True, timeout=30).stdout


def hold_service():
    """Stays a client of the service while this runs: without one it ends, and the next question meets no service."""
    library = ctypes.CDLL("libsystemd.so.0")
    bus = ctypes.c_void_p()
    path = b"/io/github/jithendiran/Argussweep/Monitor1"
    if library.sd_bus_open_user(ctypes.byref(bus)) < 0 or \
            library.sd_bus_call_method(bus, BUS_NAME, path, BUS_NAME, b"Describe", None, None, b"") < 0:
        sys.exit("the service did not answer on the bus")
    return bus  # the connection stays open until this program ends


def devices(*topics):
    """{(device, metric): value} of the readings that have a value, and {device: (kind, name)}."""
    values, names = {}, {}
    for line in run(CTL, "--raw", "devices", *topics).splitlines():
        device, kind, name, metric, status, value = line.split("\t")
        names[device] = (kind, name)
        if int(status) == OK:
            try:
                values[device, metric] = float(value)
            except ValueError:
                values[device, metric] = value
    return values, names


def processes():
    """{process ID: its row} as the service reports them."""
    lines = run(CTL, "--raw", "top").splitlines()
    columns = lines[0].split("\t")
    rows = [dict(zip(columns, line.split("\t"))) for line in lines[1:]]
    return {int(row["pid"]): row for row in rows}


def report(good, area, what, app, other):
    """Remembers one comparison for the end."""
    results.append((good, area, what, app, other))


def within(area, what, app, before, after=None, absolute=0.0, relative=0.0):
    """Compares a value of the app with one or two readings around it, allowing the stated difference. Skips what is not there."""
    if app is None or before is None:
        return
    after = before if after is None else after
    low, high = min(before, after), max(before, after)
    slack = absolute + relative * abs(high)
    report(low - slack <= app <= high + slack, area, what, round(app, 2), round(before, 2) if low == high else (round(before, 2), round(after, 2)))


def same(area, what, app, other):
    """Compares two things that must be equal."""
    report(app == other, area, what, app, other)


def meminfo():
    """/proc/meminfo in bytes."""
    return {line.split(":")[0]: int(line.split()[1]) * 1024 for line in read("/proc/meminfo").splitlines()}


def cpu_times():
    """(all, idle) clock ticks of the whole processor since the start."""
    fields = [int(x) for x in read("/proc/stat").splitlines()[0].split()[1:9]]
    return sum(fields), fields[3] + fields[4]  # all, idle with waiting for drives


def busy_percent(seconds):
    """How busy the processor is during the next `seconds`."""
    total, idle = cpu_times()
    time.sleep(seconds)
    total2, idle2 = cpu_times()
    return 100.0 * (1 - (idle2 - idle) / max(1, total2 - total))


def fixed_things():
    """Everything that does not need a load: hardware, sizes, counters, temperatures."""
    before_mem = meminfo()
    # Values that swing from moment to moment are read before and after.
    swinging = [f for pattern in ("/sys/class/hwmon/hwmon*/*_input", "/sys/class/hwmon/hwmon*/*_average", "/sys/class/drm/card*/device/mem_info_*used",
                                  "/sys/class/drm/card*/device/gpu_busy_percent") for f in glob.glob(pattern)]
    early = {path: number(path) for path in swinging}
    both = lambda path, scale=1.0: (early[path] * scale, number(path, scale)) if early.get(path) is not None else (None, None)
    disks_before = {name: read(f"/sys/block/{name}/stat").split() for name in os.listdir("/sys/block")}
    nets_before = {name: {k: number(f"/sys/class/net/{name}/statistics/{k}") for k in ("rx_bytes", "tx_bytes")} for name in os.listdir("/sys/class/net")}
    values, names = devices("cpu", "memory", "storage", "network", "gpu", "sensors", "npu", "kernel")
    mem = meminfo()
    value = lambda device, metric: values.get((device, metric))

    # processor
    cpuinfo = read("/proc/cpuinfo")
    cores = set(zip(re.findall(r"physical id\s*: (\d+)", cpuinfo), re.findall(r"core id\s*: (\d+)", cpuinfo)))
    same("processor", "threads", value("cpu", "cpu.threads"), float(os.cpu_count()))
    same("processor", "cores", value("cpu", "cpu.cores"), float(len(cores)))
    top_speed = number("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", 1000)
    within("processor", "maximum speed (Hz)", value("cpu", "cpu.frequency.max"), top_speed, relative=0.001)
    within("processor", "uptime (s)", value("cpu", "system.uptime"), float(read("/proc/uptime").split()[0]), absolute=5)
    load = value("cpu", "system.load")
    if load:
        within("processor", "load average, 1 min", float(str(load).split()[0]), float(read("/proc/loadavg").split()[0]), absolute=0.5)
    for folder in glob.glob("/sys/class/hwmon/hwmon*"):
        if read(folder + "/name") in ("k10temp", "coretemp"):
            within("processor", "temperature (°C)", value("cpu", "cpu.temperature"), number(folder + "/temp1_input", 0.001), absolute=8)

    # memory and swap
    for metric, key, slack in (("memory.total", "MemTotal", 0), ("memory.available", "MemAvailable", 200 * MIB),
                               ("memory.unused", "MemFree", 200 * MIB), ("memory.dirty", "Dirty", 100 * MIB)):
        within("memory", metric, value("memory", metric), before_mem[key], mem[key], absolute=slack)
    within("memory", "memory.used = total - available", value("memory", "memory.used"),
           before_mem["MemTotal"] - before_mem["MemAvailable"], mem["MemTotal"] - mem["MemAvailable"], absolute=200 * MIB)
    parts = [value("memory", "memory." + p) for p in ("apps", "kernel", "cached", "shared", "unused")]
    if None not in parts:
        within("memory", "the five parts add up to all memory", sum(parts), value("memory", "memory.total"), absolute=1)
    within("memory", "swap.total", value("swap", "swap.total"), mem["SwapTotal"])
    within("memory", "swap.used", value("swap", "swap.used"), before_mem["SwapTotal"] - before_mem["SwapFree"],
           mem["SwapTotal"] - mem["SwapFree"], absolute=50 * MIB)

    # Linux kernel
    within("kernel", "kernel.memory.drivers (without the thread stacks inside it)", value("kernel", "kernel.memory.drivers"),
           before_mem["VmallocUsed"] - before_mem["KernelStack"], mem["VmallocUsed"] - mem["KernelStack"], absolute=20 * MIB)
    for metric, key in (("kernel.memory.freeable", "SReclaimable"), ("kernel.memory.objects", "SUnreclaim"),
                        ("kernel.memory.pagetables", "PageTables"), ("kernel.memory.stacks", "KernelStack"), ("kernel.memory.percpu", "Percpu")):
        within("kernel", metric, value("kernel", metric), before_mem[key], mem[key], absolute=20 * MIB)
    within("kernel", "loaded modules", value("kernel", "kernel.modules"), float(len(read("/proc/modules").splitlines())))
    within("kernel", "open files", value("kernel", "kernel.files"), float(read("/proc/sys/fs/file-nr").split()[0]), relative=0.1)

    # drives and volumes
    for device, (kind, name) in names.items():
        if kind == "disk":
            block = device.split(":", 1)[1]
            within("drives", f"{block} size", value(device, "disk.size"), number(f"/sys/block/{block}/size", 512))
            after = read(f"/sys/block/{block}/stat").split()
            for metric, field in (("disk.read.total", 2), ("disk.write.total", 6)):
                within("drives", f"{block} {metric}", value(device, metric), int(disks_before[block][field]) * 512, int(after[field]) * 512)
            rotational = read(f"/sys/block/{block}/queue/rotational") == "1"
            if not block.startswith("zram"):
                same("drives", f"{block} is a hard disk", value(device, "disk.kind") == "Hard disk", rotational)
            for hwmon in glob.glob(f"/sys/block/{block}/device/hwmon*"):
                within("drives", f"{block} temperature (°C)", value(device, "disk.temperature"), number(hwmon + "/temp1_input", 0.001), absolute=3)
    mounts = {}
    for line in read("/proc/self/mountinfo").splitlines():
        fields = line.split()
        if fields[3] == "/":  # the file system itself, not a folder of it mounted elsewhere
            mounts.setdefault(fields[2], fields[4].replace("\\040", " "))
    for device, (kind, name) in names.items():
        if kind != "volume":
            continue
        point = mounts.get(device.split(":", 1)[1])
        if point is None:
            report(False, "volumes", f"{name}: no mount point found", device, "-")
            continue
        size, used, free, percent = run("df", "-B1", "--output=size,used,avail,pcent", point).splitlines()[1].split()
        within("volumes", f"{point} size", value(device, "volume.total"), float(size))
        within("volumes", f"{point} used", value(device, "volume.used"), float(used), absolute=50 * MIB)
        within("volumes", f"{point} free", value(device, "volume.free"), float(free), absolute=50 * MIB)
        within("volumes", f"{point} used %", value(device, "volume.usage"), float(percent.rstrip("%")), absolute=1)  # df rounds up

    # network adapters
    for device, (kind, name) in names.items():
        if not kind.startswith("net"):
            continue
        adapter = device.split(":", 1)[1]
        base = f"/sys/class/net/{adapter}"
        for metric, key in (("net.receive.total", "rx_bytes"), ("net.send.total", "tx_bytes")):
            within("network", f"{adapter} {metric}", value(device, metric), nets_before[adapter][key], number(f"{base}/statistics/{key}"))
        within("network", f"{adapter} errors", value(device, "net.errors"), sum(number(f"{base}/statistics/{k}") for k in ("rx_errors", "tx_errors")))
        within("network", f"{adapter} dropped", value(device, "net.dropped"), sum(number(f"{base}/statistics/{k}") for k in ("rx_dropped", "tx_dropped")), absolute=20)
        same("network", f"{adapter} connected", value(device, "net.state") == "Connected", read(base + "/operstate") == "up")

    # graphics
    for device, (kind, name) in names.items():
        if kind != "gpu":
            continue
        card = f"/sys/class/drm/{device.split(':', 1)[1]}/device"
        for metric, file, slack in (("gpu.vram.used", "mem_info_vram_used", 64 * MIB), ("gpu.vram.total", "mem_info_vram_total", 0),
                                    ("gpu.shared.used", "mem_info_gtt_used", 200 * MIB), ("gpu.shared.total", "mem_info_gtt_total", 0)):
            path = f"{card}/{file}"
            readings = both(path) if path in early else (number(path), number(path))
            within("graphics", metric, value(device, metric), *readings, absolute=slack)
        within("graphics", "usage % (changes by the moment)", value(device, "gpu.usage"), *both(f"{card}/gpu_busy_percent"), absolute=40)
        for hwmon in glob.glob(card + "/hwmon/hwmon*"):
            within("graphics", "temperature (°C)", value(device, "gpu.temperature"), number(hwmon + "/temp1_input", 0.001), absolute=4)
    for device, (kind, name) in names.items():
        if kind == "npu":
            accel = f"/sys/class/accel/{device.split(':', 1)[1]}/device/power"
            same("neural processor", "asleep", value(device, "npu.state") == "Asleep", read(accel + "/runtime_status") == "suspended")
            within("neural processor", "time awake (s)", value(device, "npu.active_time"), number(accel + "/runtime_active_time", 0.001), absolute=5)

    # sensors: the id ends in the hwmon folder and the channel
    for (device, metric), shown in values.items():
        match = re.search(r":(hwmon\d+):([a-z]+\d+)$", device)
        if not device.startswith("sensor:") or not match or not metric.startswith("sensor."):
            continue
        folder, channel = f"/sys/class/hwmon/{match[1]}", match[2]
        kind = channel.rstrip("0123456789")
        # The same file the app takes: for power the average, where a chip gives both that and the instant value.
        order = ("_average", "_input") if kind == "power" else ("_input", "_average")
        file = next((channel + end for end in order if os.path.exists(f"{folder}/{channel}{end}")), None)
        scale = {"temp": 1e-3, "in": 1e-3, "curr": 1e-3, "power": 1e-6, "fan": 1, "freq": 1}[kind]
        if file:
            slack = {"temp": 8, "power": 10, "in": 0.6, "curr": 1, "fan": 300, "freq": 4e8}[kind]
            within("sensors", f"{read(folder + '/name')} {channel}", shown, *both(f"{folder}/{file}", scale), absolute=slack)


def services():
    """Every service of the system, and of the user when the service can reach them, compared with systemctl."""
    words = {"active": "Running", "inactive": "Stopped", "failed": "Failed", "activating": "Starting",
             "deactivating": "Stopping", "reloading": "Reloading"}
    starts = {"enabled": "Yes", "enabled-runtime": "Until the next start", "disabled": "No", "masked": "Blocked",
              "static": "When another service needs it", "indirect": "When another service needs it",
              "generated": "Yes, made from another file", "alias": "As another service"}

    def listed(scope):
        """{name: (active, detail, description)} of the loaded services."""
        out = {}
        for line in run("systemctl", f"--{scope}", "list-units", "--type=service", "--all", "--no-legend", "--plain", "--full").splitlines():
            name, load, active, detail, *description = line.split(None, 4)
            if load != "not-found":
                out[name] = (active, detail, description[0].strip() if description else "")
        return out

    def memory(scope, names):
        """{name: bytes} of the services that have their memory counted."""
        text = run("systemctl", f"--{scope}", "show", "-p", "Id", "-p", "MemoryCurrent", "--", *names)
        out = {}
        for block in text.split("\n\n"):
            fields = dict(line.split("=", 1) for line in block.splitlines() if "=" in line)
            if fields.get("MemoryCurrent", "").isdigit():
                out[fields["Id"]] = float(fields["MemoryCurrent"])
        return out

    for _ in range(20):
        devices("services")  # the first answers can come before systemd has answered
        time.sleep(0.25)
        before = listed("system")
        values, names = devices("services")
        if ("service:status", "service.state") in values:
            break
    for scope in ("system", "user"):
        prefix = f"service:{scope}:"
        shown = {device[len(prefix):] for device in names if device.startswith(prefix)}
        if scope == "user" and not shown:
            skipped.append("user services: their systemd is not on this private bus")
            continue
        earlier = before if scope == "system" else listed(scope)
        memory_before = memory(scope, sorted(shown))
        values, names = devices("services")
        shown = {device[len(prefix):] for device in names if device.startswith(prefix)}
        later = listed(scope)
        memory_after = memory(scope, sorted(shown))
        steady = {name for name in earlier if later.get(name) == earlier[name]}
        unknown = shown - set(earlier) - set(later)
        report(not (steady - shown) and not unknown, "services", f"{scope}: the {len(steady)} that stayed are listed, and no other",
               len(shown), f"missing {sorted(steady - shown)[:5]}, unknown {sorted(unknown)[:5]}")
        files = dict(line.split()[:2] for line in run("systemctl", f"--{scope}", "list-unit-files", "--type=service",
                                                      "--no-legend", "--plain").splitlines())
        wrong = {"state": [], "detail": [], "description": [], "starts by itself": [], "memory": []}
        for name in sorted(steady & shown):
            active, detail, description = earlier[name]
            value = lambda metric: values.get((prefix + name, metric))
            expected = "Restarting" if detail == "auto-restart" else "Finished" if (active, detail) == ("active", "exited") else words.get(active)
            if value("service.state") not in (expected, "Paused"):
                wrong["state"].append((name, value("service.state"), expected))
            if str(value("service.detail")) != detail:
                wrong["detail"].append((name, value("service.detail"), detail))
            if str(value("service.description")) != description[:256]:
                wrong["description"].append((name, value("service.description"), description))
            file = re.sub(r"@.*(\.service)$", r"@\1", name)
            if file in files and value("service.startup") != starts.get(files[file], files[file]):
                wrong["starts by itself"].append((name, value("service.startup"), files[file]))
            shown_memory, first, second = value("service.memory"), memory_before.get(name), memory_after.get(name)
            if first is None and second is None:
                if shown_memory is not None:
                    wrong["memory"].append((name, shown_memory, None))
            elif first is not None and second is not None:
                if shown_memory is None or not min(first, second) * 0.9 - 2 * MIB <= shown_memory <= max(first, second) * 1.1 + 2 * MIB:
                    wrong["memory"].append((name, shown_memory, second))
        for what, bad in wrong.items():
            report(not bad, "services", f"{scope}: {what} of each", f"{len(bad)} different", bad[:3])


def connected():
    """USB, PCI, screens, built-in controls and batteries, compared with lsusb, lspci, the input list and power supplies."""
    values, names = devices("usb", "connected", "power")
    of_kind = lambda kind: {device.split(":", 1)[1] for device, (k, _) in names.items() if k == kind}

    if shutil.which("lsusb"):
        # lsusb -t draws a tree: the indentation gives the chain of ports, which is the device's place.
        tree, ports, bus = {}, [], 0
        for line in run("lsusb", "-t").splitlines():
            root = re.match(r"/:\s+Bus (\d+)\.", line)
            child = re.match(r"( +)\|__ Port (\d+): Dev \d+, If (\d+), .*?Driver=([^,/]*)(?:/\d+p)?, ([\d.]+)M", line)
            if root:
                bus, ports = int(root[1]), []
            elif child:
                ports = ports[:len(child[1]) // 4 - 1] + [str(int(child[2]))]
                if child[3] == "0":
                    tree[f"{bus}-{'.'.join(ports)}"] = (float(child[5]) * 1e6, child[4])
        same("usb", "the devices, by their place", sorted(of_kind("usb")), sorted(tree))
        for place, (speed, driver) in sorted(tree.items()):
            same("usb", f"{place} speed (bit/s)", values.get((f"usb:{place}", "usb.speed")), speed)
            if driver not in ("", "[none]"):
                same("usb", f"{place} driver", values.get((f"usb:{place}", "device.driver")), driver)
    else:
        skipped.append("USB: lsusb is not installed")

    if shutil.which("lspci"):
        records = {}
        for block in run("lspci", "-Dvmmk").split("\n\n"):
            fields = dict(line.split(":\t", 1) for line in block.splitlines() if ":\t" in line)
            if fields and not glob.glob(f"/sys/bus/pci/devices/{fields['Slot']}/accel/*"):
                records[fields["Slot"]] = fields
        same("pci", "the devices, by their address", sorted(of_kind("pci")), sorted(records))
        wrong_names, wrong_drivers = [], []
        for slot, fields in records.items():
            name = names.get(f"pci:{slot}", ("", ""))[1]
            if name != fields["Device"] and not fields["Device"].startswith("Device "):
                wrong_names.append((slot, name, fields["Device"]))
            if values.get((f"pci:{slot}", "device.driver")) != fields.get("Driver"):
                wrong_drivers.append((slot, values.get((f"pci:{slot}", "device.driver")), fields.get("Driver")))
        report(not wrong_names, "pci", f"the name of each of {len(records)}", f"{len(wrong_names)} different", wrong_names[:3])
        report(not wrong_drivers, "pci", "the driver of each", f"{len(wrong_drivers)} different", wrong_drivers[:3])
    else:
        skipped.append("PCI: lspci is not installed")

    # Built-in controls and inputs that are neither USB (3), Bluetooth (5) nor made by a program (6).
    inputs = set()
    for block in read("/proc/bus/input/devices").split("\n\n"):
        bus = re.search(r"^I: Bus=([0-9a-f]{4})", block, re.M)
        name = re.search(r'^N: Name="(.*)"', block, re.M)
        if bus and name and name[1] and int(bus[1], 16) not in (0, 3, 5, 6):
            inputs.add(name[1])
    same("connected", "built-in controls and inputs",
         sorted({name for _, (kind, name) in names.items() if kind in ("control", "input")}), sorted(inputs))

    screens = [f.split("/")[-2] for f in glob.glob("/sys/class/drm/card*-*/status") if read(f) == "connected"]
    same("connected", "screens", sorted(of_kind("display")), sorted(screens))
    for screen in screens:
        same("connected", f"{screen} preferred resolution", values.get((f"display:{screen}", "display.mode")),
             (read(f"/sys/class/drm/{screen}/modes").splitlines() or [None])[0])

    batteries = [f.split("/")[-2] for f in glob.glob("/sys/class/power_supply/*/type") if read(f) == "Battery"]
    same("battery", "the batteries", sorted(of_kind("battery") | of_kind("battery-device")), sorted(batteries))
    for battery in batteries:
        level = number(f"/sys/class/power_supply/{battery}/capacity")
        within("battery", f"{battery} charge %", values.get((f"battery:{battery}", "battery.charge")), level, absolute=1)

    energy = "/sys/class/powercap/intel-rapl:0/energy_uj"
    if os.path.exists(energy) and not os.access(energy, os.R_OK):
        values, _ = devices("cpu")
        same("processor", "power is left out, as only the administrator may read it", values.get(("cpu", "cpu.power")), None)
        skipped.append("processor power: only the administrator may read the counter")


def sound_and_camera():
    """Sound devices, cameras and who plays, compared with PipeWire's own list; then a silent sound of our own."""
    if not shutil.which("pw-dump"):
        skipped.append("sound and camera: pw-dump is not installed")
        return
    kinds = {"Audio/Sink": "audio-output", "Audio/Source": "audio-input", "Audio/Duplex": "audio-output", "Video/Source": "camera",
             "Stream/Output/Audio": "audio-playing", "Stream/Input/Audio": "audio-recording", "Stream/Input/Video": "camera-user"}
    states = {"running": "In use", "idle": "Ready", "suspended": "Not in use", "creating": "Starting", "error": "Error"}

    def compare(when):
        """Compares every device and stream once; returns what the app shows."""
        for _ in range(5):
            devices("media")  # the first answers can come before PipeWire has sent its list
            time.sleep(0.4)
        nodes = {}
        for item in json.loads(run("pw-dump") or "[]"):
            info = item.get("info") or {}
            kind = kinds.get((info.get("props") or {}).get("media.class"))
            if item.get("type") == "PipeWire:Interface:Node" and kind:
                nodes[f"media:{item['id']}"] = (kind, states.get(info.get("state"), "Unknown"))
        values, names = devices("media")
        shown = {device: (kind, values.get((device, "media.state"))) for device, (kind, _) in names.items() if device != "media:status"}
        same("sound", f"{when}: every device and stream, with its state", sorted(shown.items()), sorted(nodes.items()))
        return values, shown

    compare("at rest")
    if not glob.glob("/dev/video*"):
        skipped.append("camera: this computer has none")
    silence = os.path.join(SCRATCH, "silence.wav")
    with wave.open(silence, "wb") as file:
        file.setparams((2, 2, 48000, 0, "NONE", "none"))
        file.writeframes(bytes(4 * 48000 * 15))
    for name in ("pw-play", "paplay"):
        if not shutil.which(name):
            skipped.append(f"playing a sound with {name}: it is not installed")
            continue
        player = subprocess.Popen([name, silence])
        try:
            time.sleep(1)
            values, shown = compare(f"while {name} plays silence")
            ours = [device for device, (kind, _) in shown.items()
                    if kind == "audio-playing" and values.get((device, "media.pid")) == float(player.pid)]
            report(len(ours) == 1, "sound", f"{name} is shown as a program that plays", len(ours), 1)
            targets = [device for device, (kind, _) in shown.items()
                       if kind in ("audio-output", "audio-input", "camera") and (device, "media.device") in values]
            report(not targets, "sound", "no speaker or microphone is shown as connected to a program", targets, [])
        finally:
            player.kill()
            player.wait()


def bluetooth():
    """The adapter compared with bluetoothctl and hciconfig."""
    if not shutil.which("bluetoothctl") or not glob.glob("/sys/class/bluetooth/hci*"):
        skipped.append("Bluetooth: no adapter, or bluetoothctl is not installed")
        return
    counters = lambda: {key: float(found[1]) for key in ("RX", "TX")
                        if (found := re.search(rf"{key} bytes:(\d+)", run("hciconfig", "hci0")))} if shutil.which("hciconfig") else {}
    for _ in range(5):
        devices("bluetooth")
        time.sleep(0.4)
    first = counters()
    values, names = devices("bluetooth")
    second = counters()
    adapter = lambda metric: values.get(("bluetooth-adapter:hci0", metric))
    shown = dict(line.strip().split(": ", 1) for line in run("bluetoothctl", "show").splitlines() if ": " in line)
    same("bluetooth", "power", adapter("bluetooth.power"), "On" if shown.get("Powered") == "yes" else "Off")
    for what in ("Discoverable", "Pairable"):
        same("bluetooth", what.lower(), adapter(f"bluetooth.{what.lower()}"), "Yes" if shown.get(what) == "yes" else "No")
    for what, word in (("paired", "Paired"), ("connected", "Connected")):
        count = len(re.findall(r"^Device ", run("bluetoothctl", "devices", word), re.M))
        same("bluetooth", f"{what} devices", adapter(f"bluetooth.{what}"), float(count))
    for key, metric in (("RX", "bluetooth.receive.total"), ("TX", "bluetooth.send.total")):
        within("bluetooth", metric, adapter(metric), first.get(key), second.get(key))


def drive_health():
    """Each drive's health compared with what UDisks2 itself answers, and the verdict with the drive's error counts."""
    def ask(*arguments):
        """What busctl answers, as data; None when the call fails."""
        text = run("busctl", "--system", "--json=short", *arguments)
        return json.loads(text)["data"] if text else None

    for _ in range(8):
        values, names = devices("health")
        if any(kind == "drive-health" for kind, _ in names.values()):
            break
        time.sleep(0.5)
    for device, (kind, name) in names.items():
        block = device.split(":", 1)[1]
        if kind != "drive-health" or not os.path.exists(f"/sys/block/{block}"):
            continue
        drive = ask("get-property", "org.freedesktop.UDisks2", f"/org/freedesktop/UDisks2/block_devices/{block}",
                    "org.freedesktop.UDisks2.Block", "Drive")
        value = lambda metric: values.get((device, metric))
        nvme = block.startswith("nvme")
        interface = "org.freedesktop.UDisks2.NVMe.Controller" if nvme else "org.freedesktop.UDisks2.Drive.Ata"
        answer = ask("call", "org.freedesktop.UDisks2", drive, interface, "SmartGetAttributes", "a{sv}", "0") if drive else None
        if not answer:
            skipped.append(f"health of {block}: UDisks2 gives no values")
            continue
        warnings = []
        if nvme:
            raw = {key: item["data"] for key, item in answer[0].items()}
            expected = {"disk.media_errors": raw.get("media_errors"), "disk.unsafe_shutdowns": raw.get("unsafe_shutdowns"),
                        "disk.power_cycles": raw.get("power_cycles"), "disk.spare": raw.get("avail_spare"),
                        "disk.life_left": max(0, 100 - raw["percent_used"]) if "percent_used" in raw else None,
                        "disk.life.written": raw.get("total_data_written"), "disk.life.read": raw.get("total_data_read")}
            warnings.append(raw.get("media_errors", 0))
        else:
            raw = {item[0]: item[6] for item in answer[0]}  # attribute number: its value in its own unit
            expected = {metric: raw.get(number_) for number_, metric in
                        ((5, "disk.reallocated"), (12, "disk.power_cycles"), (187, "disk.uncorrectable"),
                         (197, "disk.pending"), (198, "disk.unreadable"), (199, "disk.cable_errors"))}
            warnings += [raw.get(number_, 0) for number_ in (5, 187, 197, 198)]
        for metric, other in expected.items():
            if other is not None:
                within("drive health", f"{block} {metric}", value(metric), float(other), relative=0.001 if "life." in metric else 0)
        if any(warnings):
            report(value("disk.health") != "Good", "drive health", f"{block}: a drive with errors is not called good",
                   value("disk.health"), f"error counts {warnings}")


def busy_and_waiting():
    """With more busy programs than the processor has threads: how much they wait, and how fast the threads run."""
    speeds = lambda: [int(read(f)) * 1000 for f in glob.glob("/sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq")]
    pressure = lambda: float(re.search(r"some avg10=([\d.]+)", read("/proc/pressure/cpu"))[1])
    if not os.path.exists("/proc/pressure/cpu"):
        skipped.append("waiting for the processor: this Linux does not measure it")
        return
    busy = [subprocess.Popen([sys.executable, "-I", "-c", "while True: pass"]) for _ in range(2 * os.cpu_count())]
    try:
        time.sleep(12)
        devices("cpu")
        time.sleep(1.5)
        before_pressure, before_speed = pressure(), speeds()
        values, names = devices("cpu")
        after_pressure, after_speed = pressure(), speeds()
    finally:
        for child in busy:
            child.kill()
            child.wait()
    within("processor", "slowed by the processor % (under load)", values.get(("cpu", "system.pressure.cpu")),
           before_pressure, after_pressure, absolute=8)
    threads = [value for (device, metric), value in values.items() if metric == "cpu.frequency" and device != "cpu"]
    if threads and before_speed:
        same("processor", "speed is that of the fastest thread", values.get(("cpu", "cpu.frequency")), max(threads))
        within("processor", "speed under load (Hz)", values.get(("cpu", "cpu.frequency")), max(before_speed), max(after_speed), absolute=4e8)


def status_of(pid):
    """/proc/PID/status, and a function that gives one of its sizes in bytes."""
    fields = dict(line.split(":\t", 1) for line in read(f"/proc/{pid}/status").splitlines() if ":\t" in line)
    kib = lambda key: int(fields[key].split()[0]) * 1024 if key in fields else 0
    return fields, kib


def uses_of(row):
    """{device: (first, second, count)} as the service reports them for one process."""
    parts = dict(part.split("=", 1) for part in row["uses"].split(";") if part)
    return {device: tuple(float(x) for x in values.split(",")) for device, values in parts.items()}


def files_per_volume(pid):
    """Open files of one of our own processes per drive volume, or None when Linux does not show them."""
    out = {}
    try:
        for name in os.listdir(f"/proc/{pid}/fd"):
            path = f"/proc/{pid}/fd/{name}"
            try:
                link = os.readlink(path)
                if not link.startswith("/") or link.startswith("/dev/"):
                    continue
                device = os.stat(path).st_dev
            except OSError:
                continue
            if os.major(device):
                key = f"volume:{os.major(device)}:{os.minor(device)}"
                out[key] = out.get(key, 0) + 1
    except OSError:
        return None
    return out


def every_process():
    """Compares every process with ps and /proc."""
    def ps():
        """{process ID: (parent, user, threads, nice, memory)} as ps reports them."""
        out = {}
        for line in run("ps", "-eo", "pid=,ppid=,uid=,nlwp=,ni=,rss=").splitlines():
            pid, parent, user, threads, nice, rss = line.split()
            out[int(pid)] = (int(parent), int(user), int(threads), nice, int(rss) * 1024)
        return out
    before = ps()
    shown = processes()
    after = ps()
    lasting = [p for p in before if p in after and p in shown]
    missing = [p for p in before if p in after and p not in shown]
    report(not missing, "processes", f"all {len(lasting)} that lasted are listed", len(lasting), f"missing {missing[:5]}")
    wrong = {"parent": [], "user": [], "threads": [], "memory": [], "swap": []}
    for pid in lasting:
        row, (parent, user, threads, _, rss) = shown[pid], before[pid]
        rss2, threads2 = after[pid][4], after[pid][2]
        if int(row["parent"]) not in (parent, after[pid][0]):
            wrong["parent"].append(pid)
        if int(row["user"]) not in (user, after[pid][1]):
            wrong["user"].append(pid)
        if not min(threads, threads2) - 2 <= int(row["threads"]) <= max(threads, threads2) + 2:
            wrong["threads"].append(pid)
        if not min(rss, rss2) * 0.9 - 2 * MIB <= int(row["memory"]) <= max(rss, rss2) * 1.1 + 2 * MIB:
            wrong["memory"].append(pid)
        swap = status_of(pid)[1]("VmSwap")
        if abs(int(row["swap"]) - swap) > 8 * MIB:
            wrong["swap"].append(pid)
    for key, pids in wrong.items():
        allowed = len(lasting) // 100 if key in ("memory", "threads") else 0  # they change between the two readings
        report(len(pids) <= allowed, "processes", f"{key} of each, compared with ps and /proc", f"{len(pids)} different", pids[:5])

    ours = [pid for pid in lasting if int(shown[pid]["user"]) == os.getuid()]
    def compare_files(pids):
        """(programs whose open files held still, those of them the app counts differently)."""
        first = {pid: files_per_volume(pid) for pid in pids}
        shown_again = processes()
        # Programs open and close files all the time: only those that held still are compared.
        held = [pid for pid in pids if first[pid] and first[pid] == files_per_volume(pid) and pid in shown_again]
        return held, [pid for pid in held
                      if {d: int(u[2]) for d, u in uses_of(shown_again[pid]).items() if d.startswith("volume:")} != first[pid]]

    still, other = compare_files(ours)
    # Open files are read every few seconds only, and a program may open one for a blink of an eye (the desktop its
    # wallpaper) just then: such a count must be right a moment later. A real fault stays wrong every time.
    for _ in range(3):
        if other:
            time.sleep(FILES_REFRESH)
            other = compare_files(other)[1]
    report(not other, "drives", f"open files per drive of {len(still)} programs, compared with /proc", f"{len(other)} different", other[:5])


def under_load():
    """Starts programs whose use is known and compares them three times."""
    busy = subprocess.Popen([sys.executable, "-I", "-c", "while True: pass"])
    holder = subprocess.Popen([sys.executable, "-I", "-c", f"import time; x = bytearray({200 * MIB}); x[::4096] = b'1' * len(x[::4096]); time.sleep(120)"])
    target = os.path.join(SCRATCH, "written")
    writer = subprocess.Popen([sys.executable, "-I", "-c", f"""
import os, time
block = os.urandom({WRITE_RATE} // 10)
f = os.open({target!r}, os.O_WRONLY | os.O_CREAT, 0o600)
start = time.monotonic()
for i in range(10 * 40):
    os.write(f, block)
    os.fdatasync(f)
    time.sleep(max(0, start + (i + 1) / 10 - time.monotonic()))
"""])
    download = None
    if shutil.which("curl"):
        download = subprocess.Popen(["curl", "-sS", "--limit-rate", str(DOWNLOAD_RATE), "-o", "/dev/null", DOWNLOAD])
    try:
        time.sleep(3)
        for _ in range(3):
            one_round(busy.pid, holder.pid, writer.pid, download)
    finally:
        for child in (busy, holder, writer, download):
            if child is not None:
                child.kill()
                child.wait()


def one_round(busy, holder, writer, download):
    """Compares the programs of under_load(), and the download, once."""
    adapter = next((line.split()[0] for line in read("/proc/net/route").splitlines()[1:] if line.split()[1] == "00000000"), None)
    received = lambda: number(f"/sys/class/net/{adapter}/statistics/rx_bytes") if adapter else None

    def socket_bytes():
        """What the download has brought to the adapter so far, from what ss reports."""
        if download is None:
            return None
        line = next((line for line in run("ss", "-tinpOH").splitlines() if f"pid={download.pid}," in line), "")
        match = re.search(r"bytes_received:(\d+)", line)
        packets = re.search(r"segs_in:(\d+)", line)
        # Every packet has headers: Ethernet 14, TCP 20, IPv4 20 or IPv6 40, and 12 for the time stamps ("ts").
        header = 14 + 20 + (40 if "[" in line.split()[3] and "::ffff:" not in line else 20) + (12 if " ts " in line else 0) if match else 0
        return int(match[1]) + (int(packets[1]) if packets else 0) * header if match else None

    # A slowed-down download comes in bursts, and the app shows the last second: so Linux is asked all the time.
    seen, done = [], threading.Event()

    def watch():
        """Notes the bytes of the download many times a second."""
        while not done.is_set():
            count = socket_bytes()
            if count is not None:
                seen.append((time.monotonic(), count))
            time.sleep(0.05)

    watcher = threading.Thread(target=watch)
    watcher.start()
    time.sleep(2.5)  # the value the app has now is about the time before the question
    start, rx1, stat1 = time.monotonic(), received(), cpu_times()
    try:
        shown = processes()
        values, _ = devices("cpu", "network", "storage")
    finally:
        done.set()
        watcher.join()
    seconds, rx2, stat2 = time.monotonic() - start, received(), cpu_times()
    # The app counts over one second. A slightly shorter time inside it has at most as many bytes, a longer one around it at
    # least as many: so bytes are compared. (Dividing each by its own time would make the same burst look faster.)
    speeds = [late[1] - early[1] for early in seen for late in seen if 0.85 <= late[0] - early[0] <= 1.2]

    one_thread = 100.0 / os.cpu_count()
    if busy in shown:
        within("under load", "a program using one whole thread: processor %", float(shown[busy]["cpu"]), one_thread, absolute=one_thread * 0.15)
    total = 100.0 * (1 - (stat2[1] - stat1[1]) / max(1, stat2[0] - stat1[0]))
    within("under load", "whole processor % (against /proc/stat)", values.get(("cpu", "cpu.usage")), total, absolute=8)
    if holder in shown:
        within("under load", "a program holding 200 MiB: memory", float(shown[holder]["memory"]), status_of(holder)[1]("VmRSS"), relative=0.03)
    if writer in shown:
        volume = os.stat(os.path.join(SCRATCH, "written")).st_dev
        held = uses_of(shown[writer]).get(f"volume:{os.major(volume)}:{os.minor(volume)}", (0, 0, 0))[2]
        within("under load", "the same program: a file open on the drive it writes to", held, 1.0)
        within("under load", "a program writing 8 MiB/s: write speed (B/s)", float(shown[writer]["write"]), WRITE_RATE, relative=0.3)
        written = int(re.search(r"^write_bytes: (\d+)", read(f"/proc/{writer}/io"), re.M)[1])
        within("under load", "the same program: written in all", float(shown[writer]["writeTotal"]), written, absolute=2 * WRITE_RATE * seconds)
    if download is not None and download.poll() is None and speeds:
        row = shown.get(download.pid)
        if row:
            within("under load", "a slow download: its connections", float(row["connections"]), 1.0)
            own = uses_of(row).get(f"net:{adapter}", (0, 0, 0))
            report(own[2] == 1 and abs(own[0] - float(row["receive"])) < 1, "under load", f"the same download: on the adapter {adapter}, not another",
                   f"{own[0]:.0f} B/s, {own[2]:.0f} connection", float(row["receive"]))
            speed = float(row["receive"])
            report(0.9 * min(speeds) - 2000 <= speed <= 1.1 * max(speeds) + 2000, "under load", "the same download: speed over one second (B/s, by ss)",
                   f"{speed:.0f}", f"{min(speeds):.0f} to {max(speeds):.0f}")
        if adapter:
            within("under load", f"{adapter}: download speed includes it (B/s)", values.get((f"net:{adapter}", "net.receive.rate")),
                   (rx2 - rx1) / seconds, relative=0.6, absolute=300_000)
    else:
        print("note: no download could be made, so network speed was not checked", file=sys.stderr)


client = hold_service()
fixed_things()
every_process()
under_load()
services()
connected()
sound_and_camera()
bluetooth()
drive_health()
busy_and_waiting()

different = [r for r in results if not r[0]]
for good, area, what, app, other in results:
    print(f"{'ok' if good else 'DIFFERENT':9} {area:16} {what}  app={app}  linux={other}")
for what in skipped:
    print(f"not checked: {what}")
print(f"\n{len(results)} values compared, {len(different)} different")
sys.exit(1 if different else 0)
