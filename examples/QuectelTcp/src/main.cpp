#include <Arduino.h>
#include <quectel/QuectelGSMManager.h>

// Edit these values for your board, SIM and plain TCP echo server.
constexpr int8_t modemRx = 16;
constexpr int8_t modemTx = 17;
constexpr int8_t modemReset = -1;
constexpr char simPin[] = "";  // Assumes the SIM does not require a PIN.
char apn[] = "internet";
char login[] = "";
char password[] = "";
constexpr char host[] = "echo.example.invalid";
constexpr uint16_t port = 7000;

// The Quectel driver builds the PDP and authentication strings in fixed buffers.
static_assert(sizeof(apn) + 9 <= 64, "APN too long");
static_assert(sizeof(apn) + sizeof(login) + sizeof(password) + 12 <= 128,
              "APN credentials too long");

class TcpExample final : public QuectelGSMManager,
                         public IGSMNetworkManager,
                         public IGPRSHandler,
                         public IGSMSocketManager {
public:
    TcpExample() : QuectelGSMManager(&Serial2, modemReset, 115200UL) {
        gsmManager.SetGSMListener(this);
        gprsManager.SetAPNHandler(this);
        socketManager.SetSocketHandler(this);
    }

    void ResetSerial(uint32_t baud, uint32_t config, int8_t, int8_t, bool invert) override {
        GSMSerialModem::ResetSerial(baud, config, modemRx, modemTx, invert);
    }

    void OnModemStartReboot() override { Serial.println("Starting modem"); }
    void OnModemFailedBoot() override { Serial.println("Modem boot failed"); }
    void OnModemFirmwareVersion(char *text, size_t len) override {
        Serial.write(reinterpret_cast<uint8_t *>(text), len);
        Serial.println();
    }
    void OnModemBooted() override {
        Serial.println("Modem ready");
        gsmManager.Connect(simPin);
    }
    void OnGSMSimUnlocked() override { Serial.println("SIM ready"); }
    void OnGSMFailed(GSM_FAIL_STATE reason) override {
        Serial.print("Network failure code ");
        Serial.println(static_cast<int>(reason));
    }
    void OnGSMConnected() override {
        Serial.println("Network registered");
        if (!gprsManager.Connect(apn, login, password)) {
            Serial.println("Could not start data session");
        }
    }
    void OnGPRSActivated() override {
        Serial.println("Data session active");
        if (!gprsManager.ResolveHostName(host)) Serial.println("DNS request rejected");
    }
    void OnGPRSDeactivated() override { Serial.println("Data session ended"); }
    void OnHostNameResolve(const char *, IPAddr ip, bool success) override {
        if (!success) {
            Serial.println("DNS lookup failed");
            return;
        }
        if (!socketManager.ConnectSocket(ip, port)) Serial.println("TCP request rejected");
    }
    void OnSocketConnected(GSMSocket *socket) override {
        Serial.println("TCP connected");
        uint8_t message[] = {'p', 'i', 'n', 'g', '\n'};
        if (!socket->SendData(message, sizeof(message))) Serial.println("Send rejected");
    }
    void OnSocketData(GSMSocket *, uint8_t *bytes, size_t len) override {
        Serial.write(bytes, len);
    }
    void OnSocketClose(GSMSocket *) override { Serial.println("TCP closed"); }
    void OnSocketStartListen(GSMSocket *) override {}

    // Required listener methods unused by this example.
    void OnGSMStatus(GSM_REG_STATE) override {}
    void OnGSMQuality(uint8_t, uint8_t) override {}
    void OnGSMNetworkType(GSM_NETWORK_TYPE) override {}
    void OnGSMThreshold(GSM_THRESHOLD_STATE) override {}
    bool OnSMSSendStream(Print *, char *, uint16_t) override { return false; }
    void OnSMSSendStreamError(char *, uint16_t) override {}
    void OnSMSReceive(IncomingSMSInfo *, char *, size_t) override {}
};

TcpExample &modem() {
    static TcpExample instance;
    return instance;
}

void setup() {
    Serial.begin(115200);
    modem().StartModem();
}

void loop() {
    Timer::Loop();
    modem().Loop();
    yield();
}
