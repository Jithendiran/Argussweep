# Base: files, numbers, text, names, rates

## What it does
Everything that comes from Linux goes through these small functions. They set limits, never throw for bad content, and make text from
other programs harmless.

## Sources
- `core/base/file.cpp`: reading files, links and folders
- `core/base/file.h`: its interface
- `core/base/parse.cpp`: words, lines, numbers, sizes, clean text
- `core/base/parse.h`: its interface, with the template `parseNumber()`
- `core/base/rate.h`: `CounterRate`, `forgetMissing()`
- `core/base/unique_fd.h`: `UniqueFd`, owns an open file
- `core/base/pci_names.cpp`: names of PCI devices and AMD graphics
- `core/base/pci_names.h`: its interface
- `core/collectors/common.cpp`: small pieces several readers share
- `core/collectors/common.h`: its interface

`core/base/wifi` is explained in `hardware/network.md`, `core/base/bluetooth` in `hardware/bluetooth.md`.

## Functions
| Function | What it does |
|---|---|
| `readInto()` | reads a file into a buffer that is used again; returns the error number. Opens with O_NONBLOCK, so a pipe cannot stop the program |
| `readFile()` | the same with a new text, or the error |
| `readLine()`, `readUnsigned()`, `readSigned()` | first line without blanks; as a number, or nothing |
| `readLink()`, `linkName()` | target of a link; its last part |
| `forEachEntry()`, `listFolder()` | names in a folder; sorted |
| `parseNumber()`, `parseDecimal()` | the whole text must be a number, else nothing |
| `nextWord()`, `nextLine()` | take a piece off the front of a text |
| `findField()` | value of a line "KEY: value" |
| `parseBytes()` | "123 kB" as bytes |
| `cleanText()` | valid UTF-8, no control characters, no signs that turn the reading direction; cut at a length |
| `unescape()` | "\040" and "\x2d" as characters |
| `pciName()` | from `/usr/share/misc/pci.ids`, else "PCI 1002:15bf" |
| `amdGraphicsName()` | from `/usr/share/libdrm/amdgpu.ids`, by device and revision |
| `CounterRate::update()` | per second, from a counter and a time |

`CounterRate::update()` gives nothing: for the first reading, after more than 15 seconds, or when the counter went back.

Shared by the readers: `readScaled()` (number x scale), `hwmonFolder()` and `hwmonTemperature()` (the measuring chip of a device),
`appendIdentity()` (driver, module, place), `chosenWord()` ("a [b] c" is b), `pressurePercent()`, `percentOf()` (nothing when the
whole is 0), `memoryField()`, `vmstatField()`, `kernelMemory()`.

## Rules
- No file is opened elsewhere without a limit. No bare file number is kept: use `UniqueFd`.
- Text from outside goes through `cleanText()` before it leaves the reader.
- A length that came from outside is compared with what was really read.

## If something is wrong
| What you see | Look at |
|---|---|
| A name ends in the middle | the limit given to `cleanText()` |
| "�" in a name | a sign that is not allowed or not UTF-8: that is meant |
| A rate is missing once | the counter went back or the device was plugged in again |
| "PCI 1234:5678" | the package with `pci.ids` is missing or old |

## Tests
`test_base`: all; `test_hostile`: random and damaged input; `test_collectors`: `graphicsHaveTheNameOnTheBox()`.


Verified: 53c603347470
