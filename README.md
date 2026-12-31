# Paperboat Simplicial Toolkit for Arduino

The toolkit that lets a flow of [Simplicial](https://github.com/paperboatlab/simplicial), an app of
[Paperboat](https://github.com/paperboatlab/paperboat), run on an Arduino Uno: what the board is, and the board's own
C++ that a flow written as a program calls. It has no blocks of its own: Simplicial's pin blocks (PWM output, Analog
input and the others) take their pins from it. Versions before 1.0.0 may change.

**Docs:** how a board's package works, and how to add a board: Simplicial's
[Add a board](https://github.com/paperboatlab/simplicial/blob/main/docs/technical/boards.md).

Arduino® is a trademark of Arduino S.r.l.

## Use it

You need an Arduino Uno R3, Paperboat 0.20.0 or newer and Simplicial 0.19.0 or newer, on Linux (x86_64, glibc 2.38 or
newer, as Fedora, Ubuntu 24.04 and Debian 13 have) or on a Mac with Apple silicon (macOS 14 or newer). The compiler and
the program that sends come with the package: you install nothing else.

```sh
paperboat app install simplicial
paperboat package install arduino
```

The examples each work alone, with their one app and nothing plugged in, and together, as one motor: Pololu's 12 V
gearmotor #4884 with its 34:1 gear. A motor driver on D9 drives it and its encoder is on D2 and D3, with 408 pulses
for each turn of the shaft. To open an example, press Ctrl K (⌘ K on a Mac), type its name and press Enter.

| Example | In | Do this | What happens |
| --- | --- | --- | --- |
| **Blink** | Simplicial | Set **Runs on** to **This computer** and press **Run**. With the Uno: plug it in, choose **Arduino Uno R3** and press **Run** | The light blinks as fast as the slider says |
| **Motor speed** | Simplicial | Set **Runs on** to **This computer** and press **Run** | A small motor in the flow holds 10 rad/s |
| | | With a motor: wire the driver's input to D9, the encoder to D2 and D3 and a knob to A0, choose **Arduino Uno R3** and press **Run** | The knob sets the speed, up to 16 rad/s |
| **Motor rig** | [Articula](https://github.com/paperboatlab/articula) 0.15.0 or newer | In the **Simulate** panel, set pin D9 to 0.6 and press **Simulate** | The shaft turns at 10.8 rad/s, which D2 reads |
| **Motor rig station** | Simplicial | Set **Runs on** to **This computer** and press **Run** | The example opens Motor speed on the rig's motor, which holds 10 rad/s. The run says that D2 comes from the station |
| | Simplicial 0.19.0 or newer | Set **Runs on** to **Emulated Uno R3** and press **Run** | The flow's program runs on an emulated Uno, with no board, and holds the rig's motor at 10 rad/s |

A release has the Motor rig station; it needs neither Articula nor OpenModelica. `tools/try-tables.sh` goes through
this with the released apps, and the tests try Motor speed on an emulated Uno with a modelled motor.

For a flow of your own, choose **Arduino Uno R3** at **Run settings › Target › Runs on**, and press **Run** or
**Upload**. Run keeps the computer following the board; Upload leaves the program on it.

## What a release gives out

The package holds the board's library compiled, `board/libsimplicial_uno.a`, and none of its sources, which are in
`library/`. It holds the same library once more as the ZIP that the Arduino app installs, for a sketch that Simplicial
keeps. `tools/package.sh <folder>` makes a release's files from the commit: the archive the index entry names and,
where Paperboat is, the package's file. CI attaches them to the release of a tag `v<version>`.

## Check

Simplicial's tests build every pin block for this board (`SIMPLICIAL` below is a Simplicial checkout). `<tools>` holds
`avr-gcc/` and `avrdude/`, as Paperboat installs them:

```sh
AVR_GCC=<tools>/avr-gcc SIMPLICIAL="$SIMPLICIAL" tools/library.sh   # the library into board/, built again after a change
cmake -S "$SIMPLICIAL/engine" -B build/engine -G Ninja -DCMAKE_BUILD_TYPE=Release -DPAPERBOAT_BUILD_TESTS=ON
cmake --build build/engine -j4 --target paperboat_pins_tests
export PAPERBOAT_TEST_PINS="knob=A0 turn=A5 dim=D6 a=D2 b=D3 button=D7 lamp=D8 trigger=D12 echo=D4 arm=D10 drive=D9"  # as the emulator has them
PAPERBOAT_TEST_BOARD=$PWD/engine/toolkit/arduino PAPERBOAT_TEST_TOOLS=<tools> \
  PAPERBOAT_TEST_PROGRAMS=$PWD/build/written build/engine/tests/paperboat_pins_tests
```

The programs it leaves in `build/written` run in the emulator, [simavr](https://github.com/buserror/simavr):

```sh
cmake -B build/board -G Ninja -DWRITTEN=$PWD/build/written -DSIMPLICIAL="$SIMPLICIAL" \
  -DAVR_GCC=<avr-gcc's folder> -DSIMAVR=<simavr's sources, built>
cmake --build build/board -j4 && ctest --test-dir build/board
```

## CI

[![ci](https://github.com/paperboatlab/simplicial-toolkit-arduino/actions/workflows/ci.yml/badge.svg?branch=dev)](https://github.com/paperboatlab/simplicial-toolkit-arduino/actions/workflows/ci.yml?query=branch%3Adev)
tries the board's library and the written programs in the emulator, and the install on clean Fedora, Ubuntu and Debian
(`tools/try-clean.sh`; `tools/try-mac.sh` on a Mac). Run by hand, it installs what is published instead, by name.

## Licence

The Paperboat Simplicial Toolkit for Arduino is free for you, your school and your hobby. You may not sell a device that
has a program made with it. You may not use it for work that earns money.

| What | Its licence |
| --- | --- |
| the package, `board/` and `examples/` too, and a program made with it | [Paperboat Simplicial Toolkit for Arduino License](LICENSE): the PolyForm Noncommercial License 1.0.0 with additions |
| `tools/toolchain/`, which builds the compiler and the program that sends | [GPL-3.0-only](tools/toolchain/LICENSE); avr-gcc and avrdude keep their own licences |

A built program holds parts of avr-libc, whose notice (a BSD licence) goes with it when you pass the program on; after
the install it is in `~/.local/share/paperboat/tools/avr-gcc/licenses/avr-libc/LICENSE`.
