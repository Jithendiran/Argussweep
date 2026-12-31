// Every hardware reader against a folder of sample files, with and without the hardware.
#include "core/collectors/collectors.h"
#include "core/collectors/interrupts.h"
#include "core/collectors/privileged.h"
#include "core/collectors/link.h"
#include "tests/fixture.h"

#include <cmath>
#include <tuple>

using namespace argussweep;

class TestCollectors : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void nothingThere()
    {
        const Fixture empty;
        for (const auto &collector : makeHardwareCollectors(empty.paths))
            if (collector->topic() != Topic::Network)
                QVERIFY(collector->collect(1).empty());
        QVERIFY(PrivilegedHardware(empty.paths).read(1).empty());
    }
    void processor()
    {
        const Fixture f;
        f.write("proc/cpuinfo", "model name\t: Test CPU\nphysical id\t: 0\ncore id\t: 0\n\nphysical id\t: 0\ncore id\t: 0\n");
        f.write("proc/loadavg", "0.10 0.20 0.30 1/300 1234\n");
        f.write("proc/uptime", "3600.50 100.00\n");
        f.write("proc/pressure/io", "some avg10=12.50 avg60=0 avg300=0 total=0\nfull avg10=1 avg60=0 avg300=0 total=0\n");
        f.write("sys/devices/system/cpu/cpu1/cpufreq/scaling_cur_freq", "4200000\n");
        f.write("sys/class/hwmon/hwmon0/name", "k10temp\n");
        f.write("sys/class/hwmon/hwmon0/temp1_input", "52125\n");
        f.write("proc/stat", "cpu  100 0 100 800 0 0 0 0 0 0\ncpu0 0 0 0 500 0 0 0 0 0 0\ncpu1 100 0 100 300 0 0 0 0 0 0\nintr 1\n");
        const auto cpu = makeCpuCollector(f.paths);
        const auto first = cpu->collect(10);
        QCOMPARE(find(first, "cpu", MetricId::CpuUsage)->status, Status::Waiting);
        QCOMPARE(first.size(), size_t(3));
        QCOMPARE(first[0].name, std::string("Test CPU"));
        f.write("proc/stat", "cpu  150 0 110 830 10 0 0 0 0 0\ncpu0 0 0 0 550 0 0 0 0 0 0\ncpu1 150 0 110 290 0 0 0 0 0 0\nintr 1\n");
        const auto second = cpu->collect(11);
        QCOMPARE(number(find(second, "cpu", MetricId::CpuUsage)), 60.0);
        QCOMPARE(number(find(second, "cpu", MetricId::CpuUserUsage)), 50.0);
        QCOMPARE(number(find(second, "cpu", MetricId::CpuIoWait)), 10.0);
        QCOMPARE(number(find(second, "cpu:0", MetricId::CpuUsage)), 0.0);
        QCOMPARE(number(find(second, "cpu:1", MetricId::CpuUsage)), 100.0);  // idle went back: no value above 100
        QCOMPARE(number(find(second, "cpu", MetricId::CpuTemperature)), 52.125);
        QCOMPARE(number(find(second, "cpu", MetricId::CpuFrequency)), 4.2e9);
        QCOMPARE(number(find(second, "cpu", MetricId::CpuCores)), 1.0);
        QCOMPARE(number(find(second, "cpu", MetricId::CpuSockets)), 1.0);
        QCOMPARE(number(find(second, "cpu", MetricId::PressureIo)), 12.5);
        QCOMPARE(find(second, "cpu", MetricId::PressureCpu)->status, Status::Unsupported);
        QCOMPARE(find(second, "cpu", MetricId::CpuPower)->status, Status::NeedsAdmin);
    }
    void howTheProcessorIsSetUp()
    {
        const Fixture f;
        f.write("proc/cpuinfo", "vendor_id\t: AuthenticAMD\ncpu family\t: 25\nmodel\t\t: 117\nmodel name\t: Test CPU\nstepping\t: 2\nmicrocode\t: 0xa705206\nflags\t\t: fpu svm sse\n\n"
                                "vendor_id\t: Another\n");
        f.write("proc/sys/kernel/arch", "x86_64\n");
        f.write("proc/stat", "cpu  1 0 1 1 0 2 2 0 0 0\ncpu0 1 0 1 1 0 2 2 0 0 0\n");
        f.write("sys/devices/system/cpu/cpu0/cpufreq/scaling_driver", "amd-pstate-epp\n");
        f.write("sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", "powersave\n");
        f.write("sys/devices/system/cpu/cpu0/cpufreq/scaling_min_freq", "400000\n");
        f.write("sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq", "5000000\n");
        const auto cpu = makeCpuCollector(f.paths);
        const auto devices = cpu->collect(1);
        const auto fact = [&](MetricId metric) { return find(devices, "cpu", metric); };
        QCOMPARE(text(fact(MetricId::CpuVendor)), std::string("AMD"));  // of the first thread
        QCOMPARE(text(fact(MetricId::CpuArchitecture)), std::string("x86_64"));
        QCOMPARE(number(fact(MetricId::CpuFamily)), 25.0);
        QCOMPARE(number(fact(MetricId::CpuModelNumber)), 117.0);
        QCOMPARE(number(fact(MetricId::CpuStepping)), 2.0);
        QCOMPARE(text(fact(MetricId::CpuMicrocode)), std::string("0xa705206"));
        QCOMPARE(text(fact(MetricId::CpuVirtualization)), std::string("AMD-V"));
        QCOMPARE(text(fact(MetricId::CpuFrequencyDriver)), std::string("amd-pstate-epp"));
        QCOMPARE(text(fact(MetricId::CpuGovernor)), std::string("powersave"));
        QCOMPARE(number(fact(MetricId::CpuFrequencyLimitLow)), 4e8);
        QCOMPARE(number(fact(MetricId::CpuFrequencyLimitHigh)), 5e9);
        QCOMPARE(fact(MetricId::CpuEnergyPreference)->status, Status::Unsupported);
        QCOMPARE(fact(MetricId::CpuBoost)->status, Status::Unsupported);  // no file: not known, which is not "Off"
        f.write("sys/devices/system/cpu/intel_pstate/no_turbo", "1\n");
        QCOMPARE(text(find(cpu->collect(2), "cpu", MetricId::CpuBoost)), std::string("Off"));
        f.write("sys/devices/system/cpu/cpufreq/boost", "1\n");
        QCOMPARE(text(find(cpu->collect(3), "cpu", MetricId::CpuBoost)), std::string("On"));
    }
    void swapTraffic()
    {
        const Fixture f;
        f.write("proc/meminfo", "MemTotal: 1000 kB\nMemAvailable: 400 kB\nWriteback: 3 kB\nSwapTotal: 100 kB\nSwapFree: 50 kB\n");
        f.write("proc/vmstat", "pswpin 10\npswpout 20\n");
        const auto memory = makeMemoryCollector(f.paths);
        QCOMPARE(find(memory->collect(1), "swap", MetricId::SwapInRate)->status, Status::Waiting);
        f.write("proc/vmstat", "pswpin 12\npswpout 20\n");
        const auto devices = memory->collect(3);
        QCOMPARE(number(find(devices, "swap", MetricId::SwapInRate)), double(::sysconf(_SC_PAGESIZE)));
        QCOMPARE(number(find(devices, "swap", MetricId::SwapOutRate)), 0.0);
        QCOMPARE(number(find(devices, "memory", MetricId::MemoryWriteback)), 3.0 * 1024);
    }
    void interruptSources()
    {
        InterruptSources sources;
        const auto file = [](int timer, int drive, int second) {
            return "            CPU0       CPU2\n   0:    " + std::to_string(second) + "    0  IR-IO-APIC    2-edge      timer\n"
                   "  45:    7    " + std::to_string(drive) + "  IR-PCI-MSIX-0000:02:00.0    1-edge      nvme0q1\n"
                   " LOC:    " + std::to_string(timer) + "    0   Local timer interrupts\n ERR:    0\nnonsense\n";
        };
        QVERIFY(sources.update(file(100, 5, 1), 1).empty());  // the first time there is nothing to compare with
        const auto busy = sources.update(file(130, 15, 1), 3);
        QCOMPARE(busy.size(), size_t(2));  // a source that is silent is not listed
        QCOMPARE(busy[0].id, std::string("interrupt:LOC"));
        QCOMPARE(busy[0].name, std::string("Local timer interrupts"));
        QCOMPARE(number(find(busy, "interrupt:LOC", MetricId::InterruptRate)), 15.0);
        QCOMPARE(number(find(busy, "interrupt:LOC", MetricId::InterruptShare)), 75.0);
        QCOMPARE(text(find(busy, "interrupt:LOC", MetricId::InterruptThread)), std::string("Thread 0"));
        QCOMPARE(busy[1].name, std::string("nvme0q1"));
        QCOMPARE(text(find(busy, "interrupt:45", MetricId::InterruptThread)), std::string("Thread 2"));  // thread 1 is switched off
        QVERIFY(sources.update(file(1, 1, 1), 4).empty());     // counters went back
        QVERIFY(sources.update(file(900, 900, 1), 900).empty());  // a long gap says nothing about now
        QVERIFY(sources.update("", 901).empty());
        const std::string whole = file(1, 2, 3);  // never outside the text, wherever it is cut
        for (std::size_t length = 0; length < whole.size(); ++length)
            QVERIFY(sources.update(whole.substr(0, length), 902 + double(length)).size() <= 3);
    }
    void whichLinuxThisIs()
    {
        const Fixture f;
        f.write("proc/sys/kernel/osrelease", "7.3-test\n");
        f.write("proc/sys/kernel/version", "#1 SMP PREEMPT_DYNAMIC Wed Dec 16\n");
        f.write("proc/sys/kernel/tainted", "4608\n");
        f.write("proc/sys/kernel/dmesg_restrict", "1\n");
        f.write("proc/cmdline", "BOOT_IMAGE=/vmlinuz root=UUID=secret rd.luks.name=secret quiet splash mitigations=auto\n");
        f.write("sys/kernel/mm/transparent_hugepage/enabled", "always [madvise] never\n");
        f.write("sys/kernel/security/lockdown", "[none] integrity confidentiality\n");
        f.write("proc/modules", "snd 155648 3 snd_pcm,snd_timer, Live 0x0\nccm 20480 0 - Live 0x0\nbroken line\n");
        const auto devices = makeSystemCollector(f.paths)->collect(1);
        const auto fact = [&](MetricId metric) { return find(devices, "linux", metric); };
        QCOMPARE(devices.size(), size_t(3));
        QCOMPARE(devices[0].name, std::string("Linux 7.3-test"));
        QCOMPARE(text(fact(MetricId::LinuxPreemption)), std::string("Chosen when Linux starts (PREEMPT_DYNAMIC)"));
        QCOMPARE(text(fact(MetricId::LinuxTaint)), std::string("Warning, module from outside Linux"));
        QCOMPARE(text(fact(MetricId::LinuxLogLimit)), std::string("Administrators only"));
        QCOMPARE(text(fact(MetricId::LinuxHugePages)), std::string("madvise"));
        QCOMPARE(text(fact(MetricId::LinuxLockdown)), std::string("none"));
        QCOMPARE(text(fact(MetricId::LinuxOptions)), std::string("BOOT_IMAGE=… root=… rd.luks.name=… quiet splash mitigations=auto"));
        QCOMPARE(fact(MetricId::LinuxClock)->status, Status::Unsupported);
        QCOMPARE(number(find(devices, "module:snd", MetricId::ModuleBytes)), 155648.0);
        QCOMPARE(number(find(devices, "module:snd", MetricId::ModuleUsers)), 3.0);
        QCOMPARE(text(find(devices, "module:snd", MetricId::ModuleNeededBy)), std::string("snd_pcm, snd_timer"));
        QCOMPARE(text(find(devices, "module:ccm", MetricId::ModuleNeededBy)), std::string());
    }
    void everyKindOfHardwareSaysWhoControlsIt()
    {
        const Fixture f;
        f.write("sys/devices/pci/0000:03:00.0/vendor", "0x10de\n");
        f.write("sys/devices/pci/0000:03:00.0/device", "0x1234\n");
        f.write("sys/bus/pci/drivers/testgpu/x", "");
        f.write("sys/module/test_gpu/x", "");
        f.link("sys/bus/pci/drivers/testgpu/module", "sys/module/test_gpu");
        f.link("sys/devices/pci/0000:03:00.0/driver", "sys/bus/pci/drivers/testgpu");
        f.write("sys/class/drm/card0/x", "");
        f.link("sys/class/drm/card0/device", "sys/devices/pci/0000:03:00.0");
        const auto devices = makeGpuCollector(f.paths)->collect(1);
        QCOMPARE(text(find(devices, "gpu:card0", MetricId::DeviceDriver)), std::string("testgpu"));
        QCOMPARE(text(find(devices, "gpu:card0", MetricId::DeviceModule)), std::string("test_gpu"));
        QCOMPARE(text(find(devices, "gpu:card0", MetricId::DeviceLocation)), std::string("0000:03:00.0"));
    }
    void memory()
    {
        const Fixture f;
        f.write("proc/meminfo", "MemTotal: 1000 kB\nMemAvailable: 400 kB\nCached: 100 kB\nSwapTotal: 0 kB\nSwapFree: 0 kB\n");
        const auto devices = makeMemoryCollector(f.paths)->collect(1);
        QCOMPARE(devices.size(), size_t(1));  // no swap: not shown as "0 of 0"
        QCOMPARE(number(find(devices, "memory", MetricId::MemoryUsage)), 60.0);
        QCOMPARE(number(find(devices, "memory", MetricId::MemoryUsed)), 600.0 * 1024);
        QCOMPARE(find(devices, "memory", MetricId::MemoryDirty)->status, Status::Unsupported);
        QCOMPARE(find(devices, "memory", MetricId::MemoryApps)->status, Status::Unsupported);
    }
    void memoryPartsAddUp()
    {
        const Fixture f;
        f.write("proc/meminfo", "MemTotal: 1000 kB\nMemFree: 200 kB\nMemAvailable: 400 kB\nBuffers: 20 kB\nCached: 180 kB\nShmem: 50 kB\n"
                                "SReclaimable: 60 kB\nSUnreclaim: 30 kB\nKernelStack: 5 kB\nPageTables: 10 kB\nVmallocUsed: 15 kB\nPercpu: 2 kB\n");
        const auto devices = makeMemoryCollector(f.paths)->collect(1);
        const auto part = [&](MetricId metric) { return number(find(devices, "memory", metric)) / 1024; };
        QCOMPARE(part(MetricId::MemoryKernel), 117.0);  // the stacks are inside VmallocUsed: counted once
        QCOMPARE(part(MetricId::MemoryCached), 150.0);  // without RAM drives
        QCOMPARE(part(MetricId::MemoryApps), 483.0);
        QCOMPARE(part(MetricId::MemoryApps) + part(MetricId::MemoryKernel) + part(MetricId::MemoryShared) + part(MetricId::MemoryCached) + part(MetricId::MemoryUnused),
                 1000.0);
    }
    void linuxItself()
    {
        const Fixture f;
        f.write("proc/sys/kernel/osrelease", "7.1-test\n");
        f.write("proc/sys/fs/file-nr", "1200\t0\t99999\n");
        f.write("proc/modules", "a 1 0 - Live 0x0\nb 1 0 - Live 0x0\n");
        f.write("proc/meminfo", "MemTotal: 1000 kB\nSReclaimable: 60 kB\nSUnreclaim: 40 kB\n");
        f.write("proc/stat", "cpu  100 0 100 800 0 0 0 0 0 0\ncpu0 100 0 100 800 0 0 0 0 0 0\nintr 1000 5 5\nctxt 5000\nbtime 1\nprocesses 10\n");
        f.write("proc/vmstat", "pgfault 1000\npgmajfault 5\nallocstall_normal 2\nallocstall_movable 3\noom_kill 1\n");
        const auto linuxItself = makeKernelCollector(f.paths);
        const auto first = linuxItself->collect(1);
        QCOMPARE(first[0].name, std::string("Linux 7.1-test"));
        QCOMPARE(find(first, "kernel", MetricId::KernelUsage)->status, Status::Waiting);
        QCOMPARE(find(first, "kernel", MetricId::KernelInterrupts)->status, Status::Waiting);
        f.write("proc/stat", "cpu  130 0 115 850 0 2 3 0 0 0\ncpu0 130 0 115 850 0 2 3 0 0 0\nintr 3000 5 5\nctxt 9000\nbtime 1\nprocesses 14\n");
        const auto second = linuxItself->collect(3);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelUsage)), 20.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelUsagePrograms)), 15.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelUsageDevices)), 5.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelMemoryShare)), 10.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelInterrupts)), 1000.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelSwitches)), 2000.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelStarts)), 2.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelFaults)), 0.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelStalls)), 5.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelOomKills)), 1.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelOpenFiles)), 1200.0);
        QCOMPARE(number(find(second, "kernel", MetricId::KernelModules)), 2.0);
    }
    void kernelCaches()
    {
        constexpr std::string_view kText = "slabinfo - version: 2.1\n# name <active_objs> <num_objs> <objsize> : tunables : slabdata\n"
                                           "dentry 90 100 192 21 1 : tunables 0 0 0 : slabdata 5 5 0\n"
                                           "ext4_inode_cache 40 50 1096 29 8 : tunables 0 0 0 : slabdata 2 2 0\n"
                                           "strange 1 1 8 1 1 : tunables 0 0 0 : slabdata 1 1 0\n"
                                           "cut 1 2 3 : tunables\nbad x y z w v : tunables 0 0 0 : slabdata a b c\n";
        const auto caches = largestKernelCaches(kText, 4096);
        QCOMPARE(caches.size(), size_t(3));
        QCOMPARE(caches[0].name, std::string("Files on ext4 drives (ext4_inode_cache)"));
        QCOMPARE(number(&caches[0].readings[0]), 2.0 * 8 * 4096);
        QCOMPARE(number(&caches[0].readings[1]), 50.0);
        QCOMPARE(caches[2].name, std::string("strange"));
        QVERIFY(largestKernelCaches("", 4096).empty());
        // Never outside the text, wherever it is cut.
        for (std::size_t length = 0; length < kText.size(); ++length)
            QVERIFY(largestKernelCaches(std::string(kText.substr(0, length)), 4096).size() <= 3);
        std::string many;
        for (int i = 0; i < 40; ++i)
            many += "c" + std::to_string(i) + " 1 1 1 1 1 : tunables 0 0 0 : slabdata 1 " + std::to_string(i) + " 0\n";
        QCOMPARE(largestKernelCaches(many, 1).size(), size_t(12));
        QCOMPARE(largestKernelCaches(many, 1)[0].name, std::string("c39"));
    }
    void graphicsWithoutDriverSupport()
    {
        const Fixture f;
        f.write("pci.ids", "# comment\n10de  NVIDIA\n\t1234  Test GPU\n\t\t1 2  Board\n8086  Intel\n\t1234  Wrong one\n");
        f.write("sys/class/drm/card1/device/vendor", "0x10de\n");
        f.write("sys/class/drm/card1/device/device", "0x1234\n");
        f.write("sys/class/drm/card1-HDMI-A-1/status", "connected\n");
        const auto devices = makeGpuCollector(f.paths)->collect(1);
        QCOMPARE(devices.size(), size_t(1));
        QCOMPARE(devices[0].name, std::string("Test GPU"));
        QCOMPARE(find(devices, "gpu:card1", MetricId::GpuUsage)->status, Status::Unsupported);
    }
    void graphicsHaveTheNameOnTheBox()
    {
        const Fixture f;
        f.write("pci.ids", "1002  AMD\n\t15bf  Phoenix1\n10de  NVIDIA\n\t2484  GA104 [GeForce RTX 3070]\n");
        f.write("amdgpu.ids", "# comment\n1.0.0\n15BF,\tC2,\tAMD Radeon 780M\n15BF,\tC3,\tAMD Radeon 740M\nbroken,\n");
        f.write("sys/class/drm/card0/device/vendor", "0x10de\n");
        f.write("sys/class/drm/card0/device/device", "0x2484\n");
        f.write("sys/class/drm/card1/device/vendor", "0x1002\n");
        f.write("sys/class/drm/card1/device/device", "0x15bf\n");
        const auto name = [&](const char *revision, const char *processor) {
            f.write("sys/class/drm/card1/device/revision", revision);
            f.write("proc/cpuinfo", processor);
            return makeGpuCollector(f.paths)->collect(1)[1].name;
        };
        QCOMPARE(makeGpuCollector(f.paths)->collect(1)[0].name, std::string("GeForce RTX 3070"));
        QCOMPARE(name("0xc2\n", ""), std::string("AMD Radeon 780M"));
        QCOMPARE(name("0x05\n", "model name\t: AMD Ryzen 3 8300G w/ Radeon 740M Graphics\n"), std::string("AMD Radeon 740M"));
        QCOMPARE(name("0x05\n", "model name\t: Something else\n"), std::string("Phoenix1"));  // rather the chip than a guess
    }
    void sleepingGraphicsAreNotWoken()
    {
        const Fixture f;
        f.write("sys/class/drm/card0/device/power/runtime_status", "suspended\n");
        f.write("sys/class/drm/card0/device/gpu_busy_percent", "70\n");  // must not be read
        const auto devices = makeGpuCollector(f.paths)->collect(1);
        QCOMPARE(devices.size(), size_t(1));
        QCOMPARE(number(find(devices, "gpu:card0", MetricId::GpuUsage)), 0.0);
        QCOMPARE(find(devices, "gpu:card0", MetricId::GpuTemperature)->status, Status::Waiting);
    }
    void storage()
    {
        const Fixture f;
        f.write("sys/block/sda/size", "2000\n");
        f.write("sys/block/sda/device/model", "Disk\n");
        f.write("sys/block/sda/queue/rotational", "1\n");
        f.write("sys/block/sda/queue/logical_block_size", "512\n");
        f.write("sys/block/sda/queue/physical_block_size", "4096\n");
        f.write("sys/block/sda/stat", "1 0 100 0 1 0 200 0 0 500 0 0 0 0 0 0 0\n");
        f.write("sys/block/sda/dev", "8:0\n");
        f.write("sys/block/sda/sda1/dev", "8:1\n");
        f.write("sys/block/loop0/size", "10\n");
        f.write("sys/block/sr0/size", "0\n");
        const QByteArray folder = f.folder.path().toUtf8();
        f.write("proc/self/mountinfo", "20 1 8:1 / " + folder + " rw shared:1 - ext4 /dev/sda1 rw\n21 1 8:1 /x /again rw - ext4 /dev/sda1 rw\n"
                                       "22 1 0:50 / /net rw - nfs4 server:/x rw\n");
        // Only for this test: sensors are found through the drive's real folder.
        f.write("sys/block/sda/device/hw/hwmon7/temp1_input", "34000\n");
        f.link("sys/class/hwmon/hwmon7", "sys/block/sda/device/hw/hwmon7");
        f.write("sys/block/sda/device/hw/hwmon7/temp2_input", "41000\n");
        f.write("sys/block/sda/device/vendor", "ATA\n");
        f.write("udev/b8:0", "S:disk\nE:ID_PART_TABLE_TYPE=gpt\n");
        f.write("udev/b8:1", "E:ID_FS_LABEL_ENC=no\nE:ID_FS_LABEL=Photos\n");
        const auto storage = makeStorageCollector(f.paths);
        QCOMPARE(find(storage->collect(1), "disk:sda", MetricId::DiskReadRate)->status, Status::Waiting);
        f.write("sys/block/sda/stat", "1 0 300 0 1 0 200 0 0 1500 0 0 0 0 0 0 0\n");
        const auto devices = storage->collect(3);
        QCOMPARE(devices.size(), size_t(3));  // the drive, its second sensor and one volume
        QCOMPARE(devices[1].name, std::string("Sensor 2"));
        QCOMPARE(number(&devices[1].readings[0]), 41.0);
        QCOMPARE(text(find(devices, "disk:sda", MetricId::DiskNode)), std::string("/dev/sda"));
        QCOMPARE(text(find(devices, "disk:sda", MetricId::DiskPartitionTable)), std::string("gpt"));
        QCOMPARE(find(devices, "disk:sda", MetricId::DiskMaker)->status, Status::Unsupported);  // "ATA" is not a company
        QCOMPARE(text(find(devices, "volume:8:1", MetricId::VolumeLabel)), std::string("Photos"));
        QCOMPARE(text(find(devices, "volume:8:1", MetricId::VolumeDevice)), std::string("/dev/sda1"));
        QCOMPARE(number(find(devices, "disk:sda", MetricId::DiskReadRate)), 200.0 * 512 / 2);
        QCOMPARE(number(find(devices, "disk:sda", MetricId::DiskWriteRate)), 0.0);
        QCOMPARE(number(find(devices, "disk:sda", MetricId::DiskBusy)), 50.0);
        QCOMPARE(number(find(devices, "disk:sda", MetricId::DiskSize)), 2000.0 * 512);
        QCOMPARE(number(find(devices, "disk:sda", MetricId::DiskLogicalBlock)), 512.0);
        QCOMPARE(number(find(devices, "disk:sda", MetricId::DiskPhysicalBlock)), 4096.0);
        QCOMPARE(number(find(devices, "disk:sda", MetricId::DiskTemperature)), 34.0);
        QCOMPARE(text(find(devices, "disk:sda", MetricId::DeviceType)), std::string("harddisk"));
        QCOMPARE(devices[2].parent, std::string("disk:sda"));
        QVERIFY(number(find(devices, "volume:8:1", MetricId::VolumeTotal)) > 0);
    }
    // What a connection can carry, read from sample files.
    void pciExpressSpeeds()
    {
        const Fixture f;
        const auto port = [&](const QByteArray &folder, const char *speed, const char *lanes, const char *top, const char *topLanes) {
            f.write((folder + "/current_link_speed").constData(), speed);
            f.write((folder + "/current_link_width").constData(), lanes);
            f.write((folder + "/max_link_speed").constData(), top);
            f.write((folder + "/max_link_width").constData(), topLanes);
        };
        // A part that could do PCIe 5 in a port that offers PCIe 4.
        port("sys/devices/bridge", "16.0 GT/s PCIe\n", "4\n", "16.0 GT/s PCIe\n", "4\n");
        port("sys/devices/bridge/card", "8.0 GT/s PCIe\n", "4\n", "32.0 GT/s PCIe\n", "4\n");
        const std::string card = f.folder.path().toStdString() + "/sys/devices/bridge/card";
        Links links = pcieLinks(card);
        QCOMPARE(links.now->kind, std::string("PCIe 3.0 ×4"));
        QCOMPARE(std::round(links.now->bytesPerSecond / 1e6), 3938.0);
        QCOMPARE(links.most->kind, std::string("PCIe 4.0 ×4"));
        f.write("sys/devices/bridge/card/current_link_speed", "Unknown\n");
        QVERIFY(!pcieLinks(card).now);
        // A sleeping part is not asked: reading its files would wake it.
        f.write("sys/devices/bridge/card/power/runtime_status", "suspended\n");
        links = pcieLinks(card);
        QVERIFY(links.present && !links.now && !links.most);
        QVERIFY(!pcieLinks(f.folder.path().toStdString() + "/sys/devices").present);
    }
    void driveConnections()
    {
        const Fixture f;
        const std::string root = f.folder.path().toStdString();
        // SATA: the port runs at 3 Gbit/s; the drive can do 6, and so can the controller (bits 20 to 23 are 3).
        f.write("sys/devices/ata2/host1/target/disk/x", "");
        f.link("sys/block/sda/device", "sys/devices/ata2/host1/target/disk");
        f.write("sys/class/ata_link/link2/sata_spd", "3.0 Gbps\n");
        QByteArray identity;
        for (int word = 0; word < 80; ++word)
            identity += word == 76 ? "850e " : "0000 ";
        f.write("sys/class/ata_device/dev2.0/id", identity);
        f.write("sys/class/scsi_host/host1/ahci_host_caps", "ef36ff25\n");
        Links links = driveLinks(root + "/sys", root + "/sys/block/sda");
        QCOMPARE(links.now->kind, std::string("SATA 3 Gbit/s"));
        QCOMPARE(links.now->bytesPerSecond, 300e6);
        QCOMPARE(links.most->bytesPerSecond, 600e6);
        // USB: the speed is that of the device on the bus above the drive.
        f.write("sys/devices/usb2/2-1/busnum", "2\n");
        f.write("sys/devices/usb2/2-1/speed", "480\n");
        f.write("sys/devices/usb2/2-1/2-1:1.0/host9/disk/x", "");
        f.link("sys/block/sdb/device", "sys/devices/usb2/2-1/2-1:1.0/host9/disk");
        links = driveLinks(root + "/sys", root + "/sys/block/sdb");
        QCOMPARE(links.now->kind, std::string("USB 2.0"));
        QCOMPARE(links.now->bytesPerSecond, 60e6);
        QVERIFY(links.present && !links.most);
        // NVMe: the PCI device above its controller.
        f.write("sys/devices/pci/dev/current_link_speed", "16.0 GT/s PCIe\n");
        f.write("sys/devices/pci/dev/current_link_width", "4\n");
        f.write("sys/devices/pci/dev/nvme/nvme0/x", "");
        f.link("sys/devices/pci/dev/nvme/nvme0/device", "sys/devices/pci/dev");
        f.link("sys/block/nvme0n1/device", "sys/devices/pci/dev/nvme/nvme0");
        links = driveLinks(root + "/sys", root + "/sys/block/nvme0n1");
        QCOMPARE(links.now->kind, std::string("PCIe 4.0 ×4"));
        QVERIFY(!driveLinks(root + "/sys", root + "/sys/block/none").present);
    }
    void usbAbilities()
    {
        // A list of abilities as a USB 3 device gives it: a USB 2 entry, then SuperSpeed with 5 Gbit/s.
        const std::string superSpeed("\x05\x0f\x16\x00\x02\x07\x10\x02\x02\x00\x00\x00\x0a\x10\x03\x00\x0e\x00\x01\x0a\xff\x07", 22);
        QCOMPARE(usbAbility(superSpeed, 1).value_or(0), 5e9);
        // SuperSpeedPlus: one speed of 10 Gbit/s for each lane (unit 3: thousand million).
        const std::string plus("\x05\x0f\x15\x00\x01\x10\x10\x0a\x00\x00\x00\x00\x00\x00\x00\x00\x00\x30\x00\x0a\x00", 21);
        QCOMPARE(usbAbility(plus, 2).value_or(0), 20e9);
        QVERIFY(!usbAbility(std::string("\x05\x0f\x0c\x00\x01\x07\x10\x02\x00\x00\x00\x00", 12), 1));  // USB 2 only
        for (std::size_t length = 0; length < superSpeed.size() - 6; ++length)
            QVERIFY(!usbAbility(std::string_view(superSpeed).substr(0, length), 1));
        // The slow half of a USB 3 hub is listed by itself: it has no "most" of its own.
        const Fixture f;
        f.write("sys/dev/speed", "480\n");
        f.write("sys/dev/bos_descriptors", QByteArray::fromStdString(superSpeed));
        const std::string folder = f.folder.path().toStdString() + "/sys/dev";
        QCOMPARE(usbSpeeds(folder).most.value_or(0), 5e9);
        f.write("sys/dev/bDeviceClass", "09\n");
        QVERIFY(!usbSpeeds(folder).most);
    }
    void thunderboltSpeeds()
    {
        const Fixture f;
        f.write("sys/dev/tx_speed", "20.0 Gb/s\n");
        f.write("sys/dev/tx_lanes", "2\n");
        const Links links = thunderboltLinks(f.folder.path().toStdString() + "/sys/dev");
        QCOMPARE(links.now->bytesPerSecond, 5e9);
        QVERIFY(!links.most);
    }
    void memoryBandwidth()
    {
        const auto database = [](const char *secondBank) {
            std::string text = "E:MEMORY_ARRAY_NUM_DEVICES=2\n";
            for (const auto &[slot, bank, speed] : {std::tuple{"0", "P0 CHANNEL A", "5600"}, std::tuple{"1", secondBank, "5200"}}) {
                const std::string start = std::string("E:MEMORY_DEVICE_") + slot + "_";
                text += start + "SIZE=8589934592\n" + start + "BANK_LOCATOR=" + bank + "\n" + start + "DATA_WIDTH=64\n" + start
                        + "SPEED_MTS=6000\n" + start + "CONFIGURED_SPEED_MTS=" + speed + "\n";
            }
            return text;
        };
        const auto two = memoryModules(database("P0 CHANNEL B"));
        QCOMPARE(number(find(two, "memory-hardware", MetricId::MemoryBandwidth)), 2 * 8 * 5200e6);  // the slower module decides
        QCOMPARE(number(find(two, "memory-hardware", MetricId::MemoryBandwidthMax)), 2 * 8 * 6000e6);
        QCOMPARE(text(find(two, "memory-hardware", MetricId::MemoryBandwidthKind)), std::string("2 channels"));
        const auto shared = memoryModules(database("P0 CHANNEL A"));
        QCOMPARE(text(find(shared, "memory-hardware", MetricId::MemoryBandwidthKind)), std::string("1 channel"));
        // A firmware that does not name the channel: nothing is guessed.
        QVERIFY(find(memoryModules(database("BANK 1")), "memory-hardware", MetricId::MemoryBandwidth) == nullptr);
    }
    void network()
    {
        const Fixture f;
        f.write("sys/class/net/eth0/statistics/rx_bytes", "1000\n");
        f.write("sys/class/net/eth0/statistics/tx_bytes", "50\n");
        f.write("sys/class/net/eth0/operstate", "up\n");
        f.write("sys/class/net/eth0/speed", "1000\n");
        f.write("sys/class/net/eth0/device/x", "");
        f.write("sys/bus/pci/drivers/testnet/x", "");
        f.link("sys/class/net/eth0/device/driver", "sys/bus/pci/drivers/testnet");
        f.write("sys/class/net/lo/operstate", "up\n");
        const auto network = makeNetworkCollector(f.paths);
        (void)network->collect(1);
        f.write("sys/class/net/eth0/statistics/rx_bytes", "5000\n");
        const auto devices = network->collect(2);
        QCOMPARE(devices.size(), size_t(1));
        QCOMPARE(number(find(devices, "net:eth0", MetricId::NetReceiveRate)), 4000.0);
        QCOMPARE(number(find(devices, "net:eth0", MetricId::NetLinkSpeed)), 1e9);
        QCOMPARE(metricInfo(MetricId::NetAddress).access, Access::Anyone);
        QCOMPARE(text(find(devices, "net:eth0", MetricId::DeviceType)), std::string("ethernet"));
        QCOMPARE(text(find(devices, "net:eth0", MetricId::DeviceDriver)), std::string("testnet"));
    }
    void whatAUsbDeviceIs()
    {
        const Fixture f;
        // Device class, then class and protocol of each of its functions, as sysfs gives them.
        const auto plug = [&](const QByteArray &name, const char *product, const char *own, std::initializer_list<std::pair<const char *, const char *>> functions) {
            const QByteArray folder = "sys/bus/usb/devices/" + name;
            f.write((folder + "/product").constData(), QByteArray(product) + "\n");
            f.write((folder + "/bDeviceClass").constData(), QByteArray(own) + "\n");
            int number = 0;
            for (const auto &[kind, protocol] : functions) {
                const QByteArray function = folder + "/" + name + ":1." + QByteArray::number(number++);
                f.write((function + "/bInterfaceClass").constData(), QByteArray(kind) + "\n");
                f.write((function + "/bInterfaceSubClass").constData(), "01\n");
                f.write((function + "/bInterfaceProtocol").constData(), QByteArray(protocol) + "\n");
            }
        };
        plug("1-1", "Optical Mouse", "00", {{"03", "02"}});
        plug("1-2", "Gaming mouse", "00", {{"03", "02"}, {"03", "01"}});  // with keys of its own
        plug("1-3", "Keyboard", "00", {{"03", "01"}, {"03", "00"}});
        plug("1-4", "Wireless", "ef", {{"e0", "01"}});
        plug("1-5", "Hub", "09", {{"09", "00"}});
        plug("1-6", "Webcam", "ef", {{"0e", "00"}, {"01", "00"}});
        plug("1-7", "Stick", "00", {{"08", "50"}});
        plug("1-8", "Lights", "00", {{"03", "00"}});
        f.write("sys/bus/usb/devices/1-1/bMaxPower", "100mA\n");
        f.write("sys/bus/usb/devices/1-2/bMaxPower", "much\n");
        const auto devices = makeUsbCollector(f.paths)->collect(1);
        const auto type = [&](const char *id) { return text(find(devices, id, MetricId::DeviceType)); };
        QCOMPARE(type("usb:1-1"), std::string("mouse"));
        QCOMPARE(type("usb:1-2"), std::string("mouse"));
        QCOMPARE(type("usb:1-3"), std::string("keyboard"));
        QCOMPARE(type("usb:1-4"), std::string("bluetooth"));
        QCOMPARE(type("usb:1-5"), std::string("hub"));
        QCOMPARE(type("usb:1-6"), std::string("camera"));
        QCOMPARE(type("usb:1-7"), std::string("usbdrive"));
        QCOMPARE(type("usb:1-8"), std::string("other"));
        // Only what Linux says, in the form it is known to have.
        QCOMPARE(text(find(devices, "usb:1-1", MetricId::UsbMostPower)), std::string("100 mA"));
        QCOMPARE(find(devices, "usb:1-2", MetricId::UsbMostPower)->status, Status::Unsupported);
        QCOMPARE(find(devices, "usb:1-3", MetricId::UsbMostPower)->status, Status::Unsupported);
    }
    void aSensorSaysWhatItMeasures()
    {
        const Fixture f;
        f.write("sys/class/hwmon/hwmon0/name", "k10temp\n");
        f.write("sys/class/hwmon/hwmon0/temp1_input", "50000\n");
        f.write("sys/class/hwmon/hwmon1/name", "something\n");
        f.write("sys/class/hwmon/hwmon1/fan1_input", "900\n");
        const auto devices = makeSensorsCollector(f.paths)->collect(1);
        QCOMPARE(devices.size(), size_t(4));
        QCOMPARE(devices[0].name, std::string("Processor"));
        QCOMPARE(text(&devices[0].readings.back()), std::string("processor"));
        QCOMPARE(devices[0].parent, devices[1].id);
        QCOMPARE(devices[1].kind, std::string("sensor-chip"));
        // What belongs to a part is not among the board's own sensors: the pages keep them apart by this.
        QCOMPARE(devices[0].kind, std::string("part-sensor"));
        QCOMPARE(devices[2].kind, std::string("sensor"));
        QCOMPARE(devices[2].readings.size(), size_t(1));  // unknown: no type, so the plain sensor icon
        QCOMPARE(devices[2].parent, devices[3].id);
    }
    void sensorsAreNamedAndOrdered()
    {
        const Fixture f;
        const auto chip = [&](const char *folder, const char *driver, std::initializer_list<std::pair<const char *, const char *>> files) {
            const QByteArray path = QByteArray("sys/class/hwmon/") + folder + "/";
            f.write((path + "name").constData(), QByteArray(driver) + "\n");
            for (const auto &[file, text] : files)
                f.write((path + file).constData(), QByteArray(text) + "\n");
        };
        chip("hwmon0", "acpitz", {{"temp1_input", "30000"}});
        chip("hwmon1", "nvme", {{"temp1_input", "37000"}, {"temp1_label", "Composite"}, {"temp2_input", "38000"}, {"temp2_label", "Sensor 1"}});
        chip("hwmon2", "nvme", {{"temp1_input", "39000"}, {"temp1_label", "Composite"}});
        chip("hwmon3", "amdgpu", {{"in0_input", "900"}, {"in0_label", "vddgfx"}, {"temp1_input", "40000"}, {"temp1_label", "edge"}});
        chip("hwmon4", "k10temp", {{"temp1_input", "50000"}, {"temp1_label", "Tctl"}});
        QStringList names;
        for (const auto &device : makeSensorsCollector(f.paths)->collect(1))
            if (device.kind != "sensor-chip")
                names.append(QString::fromStdString(device.name));
        QCOMPARE(names.join(u'|'), QString::fromUtf8("Processor|Graphics|Graphics · voltage|NVMe drive 1|NVMe drive 1 · sensor 1|NVMe drive 2|Mainboard"));
    }
    void processorCaches()
    {
        const Fixture f;
        f.write("proc/stat", "cpu  1 0 1 1 0 0 0 0 0 0\ncpu0 1 0 1 1 0 0 0 0 0 0\ncpu1 1 0 1 1 0 0 0 0 0 0\n");
        const auto cache = [&](const char *cpu, const char *index, const char *level, const char *type, const char *size, const char *shared) {
            const QByteArray path = QByteArray("sys/devices/system/cpu/") + cpu + "/cache/" + index + "/";
            f.write((path + "level").constData(), level);
            f.write((path + "type").constData(), type);
            f.write((path + "size").constData(), size);
            f.write((path + "shared_cpu_list").constData(), shared);
        };
        for (const auto &[cpu, own] : {std::pair("cpu0", "0"), std::pair("cpu1", "1")}) {
            cache(cpu, "index0", "1", "Data", "32K", own);
            cache(cpu, "index2", "2", "Unified", "1024K", own);
            cache(cpu, "index3", "3", "Unified", "16384K", "0-1");  // one for both: counted once
        }
        const auto devices = makeCpuCollector(f.paths)->collect(1);
        QCOMPARE(text(find(devices, "cpu", MetricId::CpuCacheL1Data)), std::string("2 × 32 KiB"));
        QCOMPARE(text(find(devices, "cpu", MetricId::CpuCacheL2)), std::string("2 × 1 MiB"));
        QCOMPARE(text(find(devices, "cpu", MetricId::CpuCacheL3)), std::string("16 MiB"));
        QCOMPARE(find(devices, "cpu", MetricId::CpuCacheL1Code)->status, Status::Unsupported);
    }
    void driveHealthVerdicts()
    {
        const auto verdict = [](const DriveSmart &smart) {
            const std::vector<Device> devices{driveHealth("sda", smart)};
            return text(find(devices, "health:sda", MetricId::DiskHealth));
        };
        const auto level = [](const DriveSmart &smart) {
            const std::vector<Device> devices{driveHealth("sda", smart)};
            return number(find(devices, "health:sda", MetricId::DiskHealthLevel));
        };
        DriveSmart smart;
        smart.firmware = "M6CR056";
        const Device waiting = driveHealth("sda", smart);
        QCOMPARE(waiting.parent, std::string("disk:sda"));
        QCOMPARE(waiting.readings.front().status, Status::Waiting);
        QCOMPARE(waiting.readings.size(), size_t(2));
        smart.read = true;
        smart.reallocated = 0;
        smart.cableErrors = 3;  // the cable, not the drive
        QCOMPARE(verdict(smart), std::string("Good"));
        QCOMPARE(level(smart), 0.0);
        // Each step is worse than the one before and wins over it.
        smart.badSectors = 8;
        QCOMPARE(verdict(smart), std::string("Watch: it has bad sectors. Keep a backup."));
        smart.attributesFailing = 1;
        QCOMPARE(verdict(smart), std::string("Watch: a value is past its limit. Keep a backup."));
        smart.lifeLeft = 20;
        QCOMPARE(verdict(smart), std::string("Watch: 20 % of its life is left. Keep a backup."));
        smart.warnings = {"temperature"};
        QCOMPARE(verdict(smart), std::string("Watch: the drive is too hot. Keep a backup."));
        smart.reallocated = 1;
        QCOMPARE(verdict(smart), std::string("Watch: 1 bad sector was replaced. Keep a backup."));
        smart.pending = 8;
        QCOMPARE(verdict(smart), std::string("Watch: 8 sectors cannot be read. Keep a backup."));
        smart.uncorrectable = 833;
        QCOMPARE(verdict(smart), std::string("Watch: 833 reads could not be corrected. Keep a backup."));
        QCOMPARE(level(smart), 1.0);
        smart.lifeLeft = 9;
        QCOMPARE(verdict(smart), std::string("Back up now: little of its life is left"));
        smart.warnings = {"spare", "temperature"};
        QCOMPARE(verdict(smart), std::string("Back up now: the drive warns: spare, temperature"));
        smart.failing = true;
        QCOMPARE(verdict(smart), std::string("Back up now: the drive says it is failing"));
        QCOMPARE(level(smart), 2.0);
    }
    void theTableOfASataDrive()
    {
        DriveSmart smart;
        const auto line = [&](unsigned id, double value, int score) {
            smart.values.push_back({id, "line " + std::to_string(id), DriveValue::Unit::Count, value, score, {}});
        };
        line(5, 0, 100);
        line(12, 4541, 96);
        line(187, 833, 1);
        line(197, 2, 100);
        line(199, 1, 100);
        line(202, 0, 97);
        DriveSmart other = smart;
        countAtaValues("ST1000DM010", other);
        QCOMPARE(other.uncorrectable.value_or(0), std::uint64_t(833));
        QCOMPARE(other.pending.value_or(0), std::uint64_t(2));
        QCOMPARE(other.cableErrors.value_or(0), std::uint64_t(1));
        QCOMPARE(other.powerCycles.value_or(0), std::uint64_t(4541));
        QVERIFY(!other.lifeLeft);  // on this make, line 202 is something else
        countAtaValues("CT1000BX500SSD1", smart);
        QCOMPARE(smart.lifeLeft.value_or(0), 97.0);

        QVERIFY(driveValues("sda", smart).empty());  // not read yet
        smart.read = true;
        const std::vector<Device> lines = driveValues("sda", smart);
        QCOMPARE(lines.size(), size_t(6));
        QCOMPARE(lines.front().id, std::string("health:sda:5"));
        QCOMPARE(lines.front().parent, std::string("health:sda"));
        QCOMPARE(lines.front().kind, std::string("drive-value"));
        QCOMPARE(number(find(lines, "health:sda:187", MetricId::DiskRawCount)), 833.0);
        QCOMPARE(number(find(lines, "health:sda:187", MetricId::DiskRawScore)), 1.0);
    }
    void connectedDevices()
    {
        const Fixture f;
        f.write("sys/class/drm/card0-HDMI-A-1/status", "connected\n");
        f.write("sys/class/drm/card0-DP-1/status", "disconnected\n");
        QByteArray edid(128, '\0');
        edid.replace(0, 8, QByteArray("\0\xff\xff\xff\xff\xff\xff\0", 8));
        edid[57] = char(0xfc);
        edid.replace(59, 13, "Desk Screen \n");
        f.write("sys/class/drm/card0-HDMI-A-1/edid", edid);
        f.write("sys/bus/pci/devices/0000:01:00.0/vendor", "0x1002\n");
        f.write("sys/bus/pci/devices/0000:01:00.0/device", "0x1234\n");
        f.write("sys/bus/thunderbolt/devices/0-0/device_name", "Host router\n");
        f.write("sys/bus/thunderbolt/devices/0-1/device_name", "Desk Dock\n");
        f.write("sys/class/dmi/id/board_name", "Test Board\n");
        f.write("sys/class/dmi/id/bios_version", "F12\n");
        f.write("sys/class/input/input2/id/bustype", "0018\n");
        f.write("sys/class/input/input2/name", "Touchpad\n");
        f.write("sys/class/input/input3/id/bustype", "0003\n");
        f.write("sys/class/input/input3/name", "USB Mouse\n");
        f.write("sys/class/input/input4/id/bustype", "0019\n");
        f.write("sys/class/input/input4/name", "Power Button\n");
        f.write("sys/class/input/input5/id/bustype", "0019\n");
        f.write("sys/class/input/input5/name", "Power Button\n");
        const auto devices = makeConnectedCollector(f.paths)->collect(1);
        QCOMPARE(devices.size(), size_t(7));  // the two power buttons are one line
        QCOMPARE(devices[4].kind, std::string("control"));
        QCOMPARE(devices[0].name, std::string("Desk Screen"));
        QCOMPARE(text(find(devices, "display:card0-HDMI-A-1", MetricId::DisplayConnector)), std::string("HDMI-A-1"));
        QCOMPARE(devices[1].kind, std::string("pci"));
        QCOMPARE(devices[2].name, std::string("Desk Dock"));
        QCOMPARE(devices[3].name, std::string("Touchpad"));
        QCOMPARE(devices[5].name, std::string("Test Board"));
        QCOMPARE(text(find(devices, "platform:firmware", MetricId::FirmwareVersion)), std::string("F12"));
    }
    void battery()
    {
        const Fixture f;
        f.write("sys/class/power_supply/BAT0/type", "Battery\n");
        f.write("sys/class/power_supply/BAT0/capacity", "82\n");
        f.write("sys/class/power_supply/BAT0/status", "Charging\n");
        f.write("sys/class/power_supply/BAT0/charge_full", "4500\n");
        f.write("sys/class/power_supply/BAT0/charge_full_design", "5000\n");
        f.write("sys/class/power_supply/BAT0/current_now", "2000000\n");
        f.write("sys/class/power_supply/BAT0/voltage_now", "12000000\n");
        f.write("sys/class/power_supply/AC/type", "Mains\n");
        const auto devices = makePowerCollector(f.paths)->collect(1);
        QCOMPARE(devices.size(), size_t(1));
        QCOMPARE(number(find(devices, "battery:BAT0", MetricId::BatteryHealth)), 90.0);
        QCOMPARE(number(find(devices, "battery:BAT0", MetricId::BatteryPower)), 24.0);
        QCOMPARE(number(find(devices, "battery:BAT0", MetricId::BatteryVoltage)), 12.0);
    }
    void packagePower()
    {
        const Fixture f;
        f.write("sys/class/powercap/intel-rapl:0/name", "package-0\n");
        f.write("sys/class/powercap/intel-rapl:0/energy_uj", "1000000\n");
        f.write("sys/class/powercap/intel-rapl:0:0/name", "core\n");
        PrivilegedHardware hardware(f.paths);
        QCOMPARE(hardware.read(1)[0].readings[0].status, Status::Waiting);
        f.write("sys/class/powercap/intel-rapl:0/energy_uj", "49000000\n");
        const auto devices = hardware.read(3);
        QCOMPARE(devices.size(), size_t(1));
        QCOMPARE(number(&devices[0].readings[0]), 24.0);
        // Asked again within a second: the same answer, however much the counter moved.
        f.write("sys/class/powercap/intel-rapl:0/energy_uj", "99000000\n");
        QCOMPARE(number(&hardware.read(3.5)[0].readings[0]), 24.0);
    }
    void memoryFromUdev()
    {
        const Fixture f;
        f.write("proc/meminfo", "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        f.write("udev/+dmi:id", "E:MEMORY_ARRAY_NUM_DEVICES=4\nE:MEMORY_DEVICE_0_PRESENT=0\n"
                                "E:MEMORY_DEVICE_1_SIZE=17179869184\nE:MEMORY_DEVICE_1_TYPE=DDR5\n"
                                "E:MEMORY_DEVICE_1_TYPE_DETAIL=Synchronous Unbuffered (Unregistered)\n"
                                "E:MEMORY_DEVICE_1_SPEED_MTS=6000\nE:MEMORY_DEVICE_1_CONFIGURED_SPEED_MTS=5600\n"
                                "E:MEMORY_DEVICE_1_FORM_FACTOR=DIMM\nE:MEMORY_DEVICE_1_MEMORY_TECHNOLOGY=DRAM\n");
        const auto devices = makeMemoryCollector(f.paths)->collect(1);
        const auto field = [&](MetricId metric) { return find(devices, "memory-hardware", metric); };
        QCOMPARE(number(field(MetricId::MemorySlotsUsed)), 1.0);
        QCOMPARE(number(field(MetricId::MemorySlotsTotal)), 4.0);
        QCOMPARE(text(field(MetricId::ModuleSpeed)), std::string("5600 MT/s"));
        QCOMPARE(text(field(MetricId::ModuleRatedSpeed)), std::string("6000 MT/s"));
        QCOMPARE(text(field(MetricId::ModuleType)), std::string("DDR5"));
        QCOMPARE(text(field(MetricId::ModuleForm)), std::string("DIMM"));
        QCOMPARE(text(field(MetricId::ModuleTechnology)), std::string("DRAM"));
        QCOMPARE(text(field(MetricId::ModuleDetail)), std::string("Synchronous Unbuffered (Unregistered)"));
    }
    void samplerReadsOnlyWhatIsWanted()
    {
        const Fixture f;
        f.write("proc/meminfo", "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
        Sampler sampler(f.paths, makeHardwareCollectors(f.paths), 1);
        TopicSet topics;
        topics.add(Topic::Memory);
        sampler.sample(topics);
        QCOMPARE(sampler.devices(Topic::Memory).size(), size_t(1));
        QCOMPARE(sampler.timing(Topic::Cpu).samples, std::uint64_t(0));
        sampler.sample({});
        QVERIFY(sampler.devices(Topic::Memory).empty());  // nothing old stays behind
    }
};
QTEST_APPLESS_MAIN(TestCollectors)
#include "test_collectors.moc"
