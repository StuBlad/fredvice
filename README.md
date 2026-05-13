# fredvice

`fredvice` is a Linux build of the recovered Habitat Fred/Reno region editor.
Fred was the Sun workstation-side editor and command front-end. Reno was the
Commodore 64-side editor that Fred loaded into the C64. Together they let
Habitat developers load, inspect, edit, and save regions while Reno rendered
the region on the C64.

The original system used Fastlink, a Sun-to-C64 hardware/software link. That
Fastlink implementation is not present here. This version keeps the original
Fred and Reno code as much as possible, but replaces the host-side Fastlink
transport with a reverse-engineered emulation implemented on top of VICE's text
remote monitor. The replacement was inferred from the original Habitat client
source, the recovered Fred/Griddle tooling, and observed Reno behavior.

Griddle was Habitat's region-description language/tooling. `.gri` files are
Griddle files. This package includes `regions/emptyregion.gri` as a small
sample region.

## Prerequisites

- Linux
- C compiler and `make`
- ncurses development library
- Native VICE with `x64sc`
- A Habitat `B` / object disk image that can be attached in VICE when Reno
  prompts for it

On Debian or Ubuntu-like systems, the build dependencies are typically:

```sh
sudo apt install build-essential libncurses-dev vice
```

## Build

```sh
make
```

Useful checks:

```sh
./reno_probe reno.out
printf 'q' | TERM=xterm ./fredvice -t
printf 'rregions/emptyregion.gri\nq' | TERM=xterm ./fredvice -t
```

Clean build products:

```sh
make clean
```

## Running With VICE

Start VICE first:

```sh
./run-vice.sh
```

Wait until VICE reaches the C64 boot screen. Then start Fred in another
terminal:

```sh
./fredvice
```

The default paths are suitable for this standalone package:

- `GHUDEFINES=data/defines.ghu`
- `CLASSINFO=data/class.dat`
- `RENOOUT=reno.out`

You can still override them explicitly:

```sh
GHUDEFINES=data/defines.ghu \
CLASSINFO=data/class.dat \
RENOOUT=reno.out \
./fredvice
```

Once Fred is running:

1. Press `i` once in Fred.
2. Wait until the Reno client appears on the C64 screen.
3. When Reno asks for the Habitat `B` / object disk, attach that disk in VICE.
4. Press any key in VICE.
5. Wait until the C64 screen turns pink and displays status numbers and the
   Habitat cursor. Reno is fully initialized at that point.
6. Press `r` in Fred and enter `regions/emptyregion.gri` to load the sample
   region.

If the monitor is not on the default endpoint, set one of:

```sh
FREDVICE_MONITOR=127.0.0.1:6510
FREDVICE_HOST=127.0.0.1
FREDVICE_PORT=6510
```

`run-vice.sh` also accepts:

- `VICE=/path/to/x64sc`
- `FREDVICE_STATE_DIR=/path/to/state-dir`
- `FREDVICE_MONITOR=host:port`

Debug the VICE monitor transport with:

```sh
FREDVICE_TRACE=1 ./fredvice
tail -f /tmp/fredvice-trace.log
```

Set `FREDVICE_TRACE_FILE=/path/to/log` to choose a different trace file.

## Command Line Options

These options come from the original Griddle/Fred documentation.

`filename`
: Read object descriptions from a file. This is for Griddle mode only; Fred
  rejects positional input files.

`-R`
: Assign relative ids to generated regions, even when absolute ids are present
  in the input.

`-c filename`
: Read a contents vector file. Griddle only.

`-v filename`
: Write a contents vector file. Griddle only.

`-g filename`
: Output a Griddle-format file. Griddle only.

`-r filename`
: Output a raw-format file. Griddle only.

`-i filename`
: Run Griddle in indirect mode. Griddle only.

`-m number`
: Set the maximum number of objects. Documented for Griddle; this recovered
  Fred build keeps the historical fixed-size arrays.

`-t`
: Run Fred in test mode. Fred does not use the C64/VICE transport, so C64
  visual editing aids are unavailable.

Environment variables:

`GHUDEFINES`
: Path to the Ghu defines file. Default: `data/defines.ghu`.

`CLASSINFO`
: Path to the Muddle-produced `class.dat`. Default: `data/class.dat`.

`FREDPATH`
: Default path Fred uses when reading and writing region files. Default: `./`.
  Fred also reads `$HOME/.fredpaths` when present.

`RENOOUT`
: Path to the Reno C64 binary. Default: `reno.out`.

`FREDVICE_MONITOR`, `FREDVICE_HOST`, `FREDVICE_PORT`
: VICE remote monitor endpoint settings.

`FREDVICE_TRACE`, `FREDVICE_TRACE_FILE`
: Enable and configure monitor transport tracing.

## Fred Interactive Commands

`b`
: Move the current object into the background by clearing the high bit of its
  Y-coordinate.

`B`
: Suppress background display on the C64 until refresh.

`^B`
: Toggle the border display bit on the current trapezoid.

`c`
: Create a new object.

`C`
: Display the contents of the current container object.

`d`
: Display state information for a selected noid and make it current.

`D`
: Drop the current object into the container under the cursor.

`^D`
: Display the current path list.

`e`
: Edit the current object's state fields.

`E`
: Edit trapezoid corners with Reno.

`f`
: Move the current object into the foreground by setting the high bit of its
  Y-coordinate.

`F`
: Cycle a flat/trapezoid among `GROUND`, `WALL`, `SKY`, and `IMPASSABLE`.

`g`
: Save the current region in Griddle format.

`G`
: Render objects with flat-type highlighting until refresh.

`h`
: Show Fred's help screen.

`H`, `J`, `K`, `L`
: Nudge container display offset left, up, down, or right on the C64.

`i`
: Load Reno into the C64.

`I`
: Change how the current object is held by an avatar.

`n`
: Render the region in night mode until refresh.

`o`
: List noids and classes in the region.

`O`
: Flip the current object's orientation bit.

`p`, `P`
: Increment or decrement color/pattern.

`^P`
: Edit Fred's path list.

`q`
: Quit Fred.

`r`
: Read a raw or Griddle region file and display it on the C64.

`s`, `S`
: Set graphic state to zero or increment it.

`t`
: Touch the object under the cursor and make it current.

`T`
: Twin the current object.

`u`
: Undelete the last deleted object, if any.

`w`
: Walk the avatar to the current object location.

`x`
: Delete the current object.

`z`
: Save the current region in raw format.

`+`, `-`
: Increment or decrement the current object noid.

`!`
: Execute a Unix command.

`.`, `,`
: Increment or decrement X by 4 pixels.

`?`, `/`
: Increment or decrement Y by 1.

`>`, `<`
: Increment or decrement Y by 10.

`RETURN`
: Refresh both Fred's terminal screen and the C64 display.

`^Z`
: Pause Fred.

## License

This package is released under the MIT license, matching the surrounding
Habitat source release.
