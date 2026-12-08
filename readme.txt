Minix 1

Andy Tanenbaum first released MINIX 1 in 1987 as an appendix to the book, Operating Systems: Design and Implementation

AVR Uno target
-------------
The AVR build adapts original MINIX kernel sources, but is not the complete
MINIX system: the original memory manager, filesystem server, and process
userland do not fit on an ATmega328P. The Uno shell provides a small set of
built-in applets over a flash-backed, read-only system tree.

The writable /tmp filesystem reserves 11 KB of program flash (87 fixed
128-byte entries). Files have names up to 11 characters and hold up to 112
bytes; directories also consume entries. Run "mkfs --yes" to erase and format
the reserved partition. rm, mv, cp, touch, mkdir, rmdir, vi, and df operate
there; system files remain read-only. The vi applet is a small modal editor:
it supports basic movement, insert/delete, and :w, :q, :q!, and :wq commands.
This is not upstream BusyBox.

The flash writer occupies a custom 1 KB boot section. Build an ISP image with
"make avr-image". Installing it requires an ISP programmer and matching
ATmega328P boot-section/reset fuses; it replaces the normal serial bootloader.
Chip-erasing firmware updates also erase the filesystem. Flash writes rewrite
one page at a time and are not journaled, so power loss during an update can
corrupt that entry.

The QEMU build boots the kernel and exercises shell dispatch, but its AVR model
does not emulate the SPM flash-write instructions. Flash writes return an I/O
error in QEMU; formatting and persistent file operations must be tested on the
actual board.
