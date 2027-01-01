# Changes

## 1.1.0

New:

- `argussweepctl top` in a terminal is now a live view with the pages of the window: graphs, apps and processes with their
  details, pause, quit, priority and unlock. Its columns can be chosen and sized. Piped, or with `--raw`, it prints once as before.
- The graphs of the window glide instead of stepping once for each reading.
- Graphics memory is shown in its two parts beside the total: "Reserved" (set aside for graphics) and "Shared" (borrowed
  from RAM), on the Graphics page, in the panel of a process, on the Overview and in the live view. The Processes page can
  show both as columns.
- Every column heading of a table says under the pointer what the column counts.
- The column "Open files" is now "Files on drives", which is what it counts. The panel of a process shows that number beside
  "All open, any kind", and its tab "Files" is now "All open".
- The Name column of the process tables can be resized.
- The live view and the printed commands of `argussweepctl` use the units chosen in the window.

Corrected in the window:

- Each line between two columns now changes the column on its left. A dragged line no longer stops halfway or undoes the
  width of another column.
- An app with two menu entries, such as Google Chrome, is shown once.
- An app with one process shows its state, priority and ID, is marked and offers "Continue" when paused, and shows a dash,
  not 0, until it has been measured twice.
- The panel of a process says the same as its row: state, memory, threads, priority, swap and drive totals are taken from
  the same reading.
- Processor cache sizes and the limits of a process follow the memory unit, and large limits are grouped. A network
  connection's speed follows the network speed unit when that is in bytes.
- In a small window: long page titles take two lines, the tables of apps and services stay readable, and the search
  field of a device table moves below its heading.
- A cut text in a table of devices shows whole under the pointer.
- "About" shows a mail address as the contact, and no longer has a "Project website" button.
- The kernel's memory records no longer ask to unlock once unlocked; the question about a service names it as the list does.

Corrected in `argussweepctl`:

- `top` no longer shows 0 for every process when no window is open.
- `top` and the live view no longer show 0% graphics for processes whose use Linux hides.
- Long figures and names of readings no longer run into the value or column beside them.
- It says what is wrong: a list that does not exist or needs the administrator, a command that does not exist, arguments
  that are not used, a part this computer does not have, no answer from the service. An empty value is shown as `-`.
- It fails when its output cannot be written, as on a full disk.

## 1.0.0

First release.

- Overview of the whole computer, and the apps behind each number.
- Apps and processes with processor, memory, drive, network and graphics use, open files, connections, limits and threads; pause,
  quit, force quit, change priority or processor threads.
- Pages for processor, memory, graphics, neural processor, drives, network, Bluetooth, camera and sound, fans, battery, the Linux
  kernel and all connected devices.
- Services of systemd: see, start, stop, restart and continue.
- Details of other users' processes after a password, inside the app.
- `argussweepctl` for the command line, and a D-Bus interface for other programs.
- Nothing runs when the window is closed, and nothing is sent anywhere.
