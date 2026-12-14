# async-GSM

An Arduino C++ library for controlling cellular modems over a hardware UART.
It queues AT commands, handles unsolicited modem notifications and reports
network registration, data sessions, DNS results and TCP traffic through callbacks.

Start with the [ESP32 and Quectel TCP example](examples/QuectelTcp/src/main.cpp).
It registers on the cellular network, resolves a hostname, connects to a plain
TCP echo server and sends `ping\n`.

## Choose a driver

| Modem family | Header | Application base class |
| --- | --- | --- |
| Quectel EC25 | `quectel/QuectelGSMManager.h` | `QuectelGSMManager` |
| SIMCom A7670 | `simcom/SimComGSMManager.h` | `SimComGSMManager` |
| u-blox SARA | `ublox/UbloxGSMManager.h` | `UbloxGSMManager` |

Choose the driver that matches your modem's AT command set. Each manager
takes a `HardwareSerial *`, a reset GPIO and an optional target baud rate.
The drivers start at 115200 baud, 8N1, and default to a target of 921600 baud.
The example keeps both rates at 115200. It uses a separate UART for the console.

## Build the example

Install PlatformIO and place [arduino-helpers](https://github.com/IljaK/arduino-helpers)
next to this repository. It supplies the timer scheduler, serial parser and
container classes. If both libraries are already in your project's `lib/`
directory, skip the clone commands and enter `lib/async-GSM`.

```sh
git clone https://github.com/IljaK/arduino-helpers.git
git clone https://github.com/IljaK/async-GSM.git
cd async-GSM
pio run -d examples/QuectelTcp
```

The example's [platformio.ini](examples/QuectelTcp/platformio.ini) targets
`esp32dev` and uses the directory containing both libraries as its library
directory. To use the library in an existing PlatformIO project, keep the same
two directories under `lib/` and copy the example code into your application.

### Configure the board and SIM

Edit [main.cpp](examples/QuectelTcp/src/main.cpp) before uploading.

| Setting | Example value | What to change |
| --- | --- | --- |
| `modemRx`, `modemTx` | 16, 17 | ESP32 RX connects to modem TX. ESP32 TX connects to modem RX. Check your board's UART mapping. |
| `modemReset` | `-1` | Disables hardware reset. Use a positive GPIO only if it drives the module's reset input with the expected polarity. |
| `simPin` | `""` | The example assumes an unlocked SIM. If a PIN is required, supply the correct PIN before starting the modem. |
| `apn`, `login`, `password` | `"internet"`, `""`, `""` | Use your carrier's settings. Pass empty strings for unused Quectel credentials. The driver concatenates these values into AT commands. |
| `host`, `port` | `echo.example.invalid`, 7000 | Replace the placeholder with a reachable plain TCP echo service. The default hostname deliberately fails DNS resolution. |

Power up the modem according to your board's instructions. The example assumes
the modem is already powered and AT command echo is enabled. The serial parser
uses the echoed command to identify the start of its response. Keep real
credentials out of version control.

```sh
pio run -d examples/QuectelTcp -t upload
pio device monitor -b 115200
```

With a working echo server, the serial monitor should show these milestones.

```text
Starting modem
Modem ready
SIM ready
Network registered
Data session active
TCP connected
ping
```

The example makes a single connection attempt. It logs failures and leaves
reconnection policy to the application. It sends plain TCP traffic without TLS.

## Integrate the library

Derive your application class from the selected driver. The class provides
protected members named `gsmManager`, `gprsManager`, `socketManager` and
`callManager`. The [complete example](examples/QuectelTcp/src/main.cpp)
implements the required virtual methods and registers three listeners in its
constructor.

```cpp
gsmManager.SetGSMListener(this);       // IGSMNetworkManager
gprsManager.SetAPNHandler(this);       // IGPRSHandler
socketManager.SetSocketHandler(this);  // IGSMSocketManager
```

Keep the modem and listeners alive while callbacks can occur. The example
overrides `ResetSerial()` to restore the custom ESP32 pins whenever the driver
reopens the UART. Start the modem once and service both loops frequently.

```cpp
void setup() {
    Serial.begin(115200);
    modem().StartModem();
}

void loop() {
    Timer::Loop();
    modem().Loop();
    yield();
}
```

Here `modem()` returns the application instance defined in the example.
Call `Timer::Loop()` once per application iteration, even with multiple modems.
Long delays or waiting for a callback inside another callback will stall progress.
Hardware reset and UART reconfiguration can include short blocking delays.

### Connection sequence

| Callback | Application action |
| --- | --- |
| `OnModemBooted()` | Call `gsmManager.Connect(simPin)`. Keep the PIN string alive throughout registration. |
| `OnGSMSimUnlocked()` | The SIM is ready. Wait for network registration. |
| `OnGSMConnected()` | Start packet data with `gprsManager.Connect(apn, login, password)`. |
| `OnGPRSActivated()` | Call `gprsManager.ResolveHostName(host)` or connect directly to a known IPv4 address. |
| `OnHostNameResolve(name, ip, success)` | Check `success`, then call `socketManager.ConnectSocket(ip, port)`. |
| `OnSocketConnected(socket)` | The socket can now accept data through `SendData()`. |
| `OnSocketData(socket, data, len)` | Process exactly `len` bytes. Copy them if you need them after the callback. |
| `OnSocketClose(socket)` | Discard stored references to this socket. Schedule a retry if needed. |

For a known address, skip DNS and use the IPv4 parser in
[common/GSMUtils.h](src/common/GSMUtils.h).

```cpp
IPAddr ip;
if (GetAddr("192.0.2.10", &ip)) {
    GSMSocket *socket = socketManager.ConnectSocket(ip, 7000);
    if (!socket) Serial.println("TCP request rejected");
}
```

Replace the documentation address with your server's IP. A returned pointer
can refer to an existing socket or a connection in progress. Check
`IsConnected()` or wait for the connection callback. The socket manager owns
the socket. Call `socket->Close()` to request closure. Never delete it yourself.

### Sending and receiving data

```cpp
uint8_t message[] = {'p', 'i', 'n', 'g', '\n'};
if (!socket->SendData(message, sizeof(message))) {
    // Keep the entire message and retry later if the socket is still connected.
}
```

- `true` means the library copied the entire message. The caller can immediately
  reuse the input buffer. Remote delivery still requires application-level confirmation.
- `false` means no bytes were accepted. Check the connection, input length and
  available buffer space. Split messages larger than 2048 bytes before sending.
- Each socket reserves a 2048-byte ring. Each modem owns one reusable command
  slot with a default payload capacity of 128 bytes. Socket creation allocates memory.
  Normal socket writes reuse these buffers. A full command queue leaves the
  bytes in the ring for a later retry.
- TCP is a byte stream. One receive callback may contain part of a message or
  several messages. Use a delimiter or a length field to reconstruct frames.
  Binary payloads can contain zero bytes, so avoid `strlen(data)`.

### Socket write capacity

Pass the maximum payload per AT command in bytes as the fourth argument to
the modem manager constructor. For example, use the following initializer
in a derived Quectel class to send up to 256 bytes per command.

```cpp
TcpExample() : QuectelGSMManager(&Serial2, modemReset, 115200UL, 256) {
    // Register the listeners here.
}
```

The same argument is available on SIMCom and u-blox managers. Choose a value
supported by your modem. The limit counts raw bytes before HEX encoding.
Zero selects 128 bytes. Requests above the 2048-byte ring size are capped.
Values above 128 reserve a larger buffer once at setup. If allocation fails,
the existing capacity remains available. Check `socketManager.GetWriteCapacity()`
for the effective value. A short final packet uses its actual length.

### Commands, timers and tasks

Use `RequestFirmwareVersion()` after boot to receive version text in
`OnModemFirmwareVersion(char *text, size_t len)`. Use `gsmManager.GetGSMStats()`
for the network statistics maintained by the driver.

For custom commands, use [BaseModemCMD](src/command/BaseModemCMD.h) or a
[typed command](src/command). Supply the command name without the `AT` prefix
or line ending. The queue holds 12 commands. `AddCommand()` appends and
`ForceCommand()` inserts at the front. Neither interrupts an active command.
Both take ownership of the command object even when they return `false`.
Use a persistent command name because the base class stores its pointer.

When overriding `OnGSMResponse()`, `OnGSMEvent()` or `OnTimerComplete()`,
forward unhandled cases to the selected driver. Its handlers advance the
network and socket state machines. Command timeouts are in microseconds.
The inactivity timer restarts as responses arrive. A separate deadline limits
the total wait to twice the configured command timeout.

On ESP32, producer tasks can call `AddCommand()`, `ForceCommand()` and
`GetCommandStackCount()`. Run modem and timer loops, socket operations,
flushing and reboot logic from one owner task.

### SMS and call events

The [network listener](src/IGSMNetworkManager.h) receives SMS notifications.
To send an SMS, call `gsmManager.InitSendSMS(phone)`. A zero result indicates
a rejected request. When `OnSMSSendStream()` runs, write the body to the
provided `Print` stream and return `true` to submit or `false` to cancel.
The library sends the terminating control character.

For call state and DTMF callbacks, implement
[IGSMCallManager](src/GSMCallManager.h) and register it with
`callManager.SetCallStateHandler(this)`. Coverage varies by modem driver.

## Troubleshooting

| Symptom | First checks |
| --- | --- |
| No `Modem ready` | Check power, UART pins, initial baud rate and command echo. Inspect `OnModemFailedBoot()`. |
| SIM ready but no registration | Check `OnGSMFailed()`, `OnGSMStatus()`, signal quality and SIM service. |
| Registration succeeds but data activation fails | Check the APN and credentials. Inspect `OnGPRSDeactivated()`. |
| DNS fails | Replace the placeholder hostname and verify that the data session is active. |
| TCP connects but no reply arrives | Check the server protocol, port, expected framing and the return value of `SendData()`. |
| Commands stop progressing | Check that both loops run regularly and callbacks return promptly. Inspect `GetCommandStackCount()`. |

For local diagnostics, call `modem().SetDebugPrint(&Serial)` before
`StartModem()` and keep the debug UART separate from the modem UART.
AT traces can expose PINs, credentials and message bodies. Disable tracing
before deployment and redact logs before sharing them.

## Host tests

The [GoogleTest suite](gtest/host/README.md) runs with a mock UART and a
simulated clock. From the repository root, with CMake, a C++17 compiler,
GoogleTest and the sibling `arduino-helpers` checkout installed, run

```sh
cmake -S gtest/host -B build/gsm-host
cmake --build build/gsm-host
(cd build/gsm-host && ctest --output-on-failure)
```

See [ModemReplies.h](gtest/host/ModemReplies.h) for request and response
fixtures. Hardware testing is still needed for modem firmware behavior,
network registration and UART timing.

## License

See [LICENSE](LICENSE) for the GNU Lesser General Public License, version 2.1.
