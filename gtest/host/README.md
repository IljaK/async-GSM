# async-GSM host tests

Run from the accesspad root with CMake, C++17 and GoogleTest.

```sh
cmake -S lib/async-GSM/gtest/host -B build/gsm-host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/gsm-host
(cd build/gsm-host && ctest --output-on-failure)
build/gsm-host/async-gsm-tests --gtest_filter='*QISEND*'
```

On macOS or Linux, append `-DARDUINO_GTEST_BUILD="$HOME/Git/ilja/arduino-gtest/build"`
to the first command to reuse GoogleTest built by arduino-gtest.
The sibling arduino-helpers library supplies the actual timers and serial parser.

Each row in ModemReplies.h matches an exact request without the trailing CRLF.
The mock echoes the command, optionally requests a payload, then emits data,
the final status and any unsolicited lines. Payload fixtures expect AB and Ctrl-Z.
Unknown requests fail. Add rows for other arguments or modem-specific transcripts.
CMake checks AT+ names in header declarations following the existing constexpr
char convention. It excludes EVENT and RESPONSE constants.

The suite exercises the shared serial layer and Quectel result handling with
synthetic u-blox, SIMCom and Quectel exchanges. Boot tests also run the command
queue and boot state machine. Vendor network and socket state machines and
physical UART timing are outside this suite. The host headers are target-local.

## Regression tests

The target includes the IPv4 parser, socket manager, socket buffer and command
queue. The socket harness substitutes the modem-specific network operations.
Only AddCommand, ForceCommand and GetCommandStackCount are intended for concurrent
producers on ESP32. Drive the UART, sockets, timers and reboot from one modem task.
SendData accepts or rejects the full message. Acceptance means locally buffered.
A rejected packet command is retried after the collision delay while connected.
A command expires on inactivity or after twice its configured timeout, whichever
comes first. Keep calling Timer::Loop() to service both limits.

For a separate sanitizer build, pass one of the following options to CMake
with a new build directory. Run the resulting async-gsm-tests executable.

- `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"`
- `-DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer"`

## Socket transmit storage

Each connected socket contains a 2048-byte ring. A single modem-owned slot holds
one command and up to 128 bytes by default while the UART is busy. The ring advances on
successful enqueue. A full command queue leaves the original bytes intact.
Socket creation still allocates the socket itself. SendData and dispatch reuse
the existing storage. Keep socket operations on the modem task.

The Clang AddressSanitizer build also runs SendDataAndCommandDispatchDoNotAllocate.
It checks allocator hooks against a known allocation before measuring the stream
and HEX paths with the host UART output capacity already reserved.
