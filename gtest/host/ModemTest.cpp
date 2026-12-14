#include <gtest/gtest.h>
#include <thread>
#ifdef __has_feature
#if __has_feature(address_sanitizer)
#include <sanitizer/allocator_interface.h>
#define GSM_TRACK_ALLOCATIONS
#endif
#endif
#include "socket/GSMSocketManager.h"
#include "command/LongArrayModemCMD.h"
#include "ModemReplies.h"
#include "command/SocketConnectContextCMD.h"
#include "command/SocketHEXWriteModemCMD.h"
#include "command/IPResolveModemCMD.h"
#include "quectel/QuectelGSMModemManager.h"
#include "IGSMNetworkManager.h"
#include "command/SMSSendModemCMD.h"
#include "command/SocketStreamWriteModemCMD.h"
#include "command/CharModemCMD.h"
#include "command/ByteShortModemCMD.h"
#include "command/ULongModemCMD.h"

namespace {
struct TimerCleanup {
    ~TimerCleanup() { Timer::Loop(); }
};

struct Modem : QuectelGSMModemManager {
    explicit Modem(MockPort &port) : QuectelGSMModemManager(&port, -1) {}
    std::vector<MODEM_RESPONSE_TYPE> types;
    std::vector<std::string> lines;
    int error = 0;
    bool manageBoot = false;
    IBaseGSMHandler *handler = nullptr;
    int boots = 0;
    int failures = 0;
    void OnModemResponse(BaseModemCMD *cmd, char *data, size_t n, MODEM_RESPONSE_TYPE type) override {
        if (manageBoot) return GSMModemManager::OnModemResponse(cmd, data, n, type);
        types.push_back(type);
        lines.emplace_back(data, n);
        if (cmd) error = cmd->cme_error;
    }
    void OnModemStartReboot() override {}
    void OnModemBooted() override { ++boots; }
    void OnModemFailedBoot() override { ++failures; }
    void OnModemFirmwareVersion(char *, size_t) override {}
    bool OnGSMResponse(BaseModemCMD *cmd, char *line, size_t n, MODEM_RESPONSE_TYPE type) override {
        return handler && handler->OnGSMResponse(cmd, line, n, type);
    }
    bool OnGSMEvent(char *, size_t) override { return false; }
};

struct SerialTest : testing::Test {
    // Reclaim timer nodes after the modem and its timers are destroyed.
    TimerCleanup cleanup;
    MockPort port;
    Modem modem{port};
    void feed(const std::string &bytes = "") {
        port.rx += bytes;
        while (port.available()) {
            int before = port.available();
            modem.GSMSerialModem::Loop();
            ASSERT_LT(port.available(), before);
        }
    }
    void exchange(const std::string &wire) {
        modem.Loop();
        ASSERT_EQ(wire + "\r\n", port.tx);
        ASSERT_TRUE(port.respond());
        feed();
        timeOffset += GSM_DATA_COLLISION_DELAY;
        Timer::Loop();
    }
    void boot() {
        modem.manageBoot = true;
        modem.StartModem();
        exchange("AT");
        exchange("AT+IPR=921600");
        exchange("AT");
        exchange("AT+CMEE=1");
        ASSERT_TRUE(modem.IsBooted());
    }
    void SetUp() override { timeOffset = 0; }

};

struct CommandTest : SerialTest, testing::WithParamInterface<Exchange> {};

TEST_P(CommandTest, EchoDataResultAndEvents) {
    const auto &reply = GetParam();
    SCOPED_TRACE(reply.request);
    const std::string wire = reply.request;
    const auto split = wire.find_first_of("=?");
    const auto name = wire.substr(2, split - 2);
    const auto cmd = name.empty() ? nullptr : name.c_str();
    BaseModemCMD *request;
    char phone[] = "+15550100";
    IPAddr ip{{192,0,2,2}};
    char protocol[] = "TCP";
    if (name == "+USOCO") {
        request = new SocketConnectCMD(0, ip, 443, cmd);
    } else if (name == "+CIPOPEN") {
        request = new SocketConnectCMD2(0, protocol, ip, 443, cmd);
    } else if (name == "+QIOPEN") {
        request = new SocketConnectContextCMD(1, 0, protocol, ip, 443, 0, cmd);
    } else if (name == "+CDNSGIP") {
        request = new IPResolveModemCMD("example.test", cmd);
    } else if (name == "+CMGS") {
        request = new SMSSendModemCMD(phone, cmd, 7);
    } else if (*reply.prompt || name == "+USOWR") {
        auto packet = new ByteArray;
        uint8_t bytes[] = {'A','B'};
        ASSERT_TRUE(packet->SetArray(bytes, 2));
        if (name == "+USOWR")
            request = new SocketHEXWriteModemCMD(0, packet, cmd, MODEM_COMMAND_TIMEOUT);
        else
            request = new SocketStreamWriteModemCMD(0, packet, cmd, MODEM_COMMAND_TIMEOUT);
    } else if (name == "+QIRD" || name == "+USORD") {
        request = new ByteShortModemCMD(0, 2, cmd);
    } else if (name == "+IPR") {
        request = new ULongModemCMD(std::stoul(wire.substr(split+1)), cmd);
    } else if (split != std::string::npos && split + 2 == wire.size() && wire[split] == '=' && std::isdigit(wire.back())) {
        request = new ByteModemCMD(wire.back() - '0', cmd);
    } else if (split != std::string::npos && wire[split] == '=') {
        request = new CharModemCMD(wire.c_str()+split+1, cmd);
    } else {
        request = new BaseModemCMD(cmd, MODEM_COMMAND_TIMEOUT, wire.back() == '?');
    }
    ASSERT_TRUE(modem.Send(request));
    ASSERT_EQ(wire + "\r\n", port.tx);
    ASSERT_TRUE(port.respond());
    feed();
    if (*reply.prompt) {
        ASSERT_EQ(modem.types, std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_EXTRA_TRIGGER});
        if (name == "+CMGS") {
            port.write("AB");
            static_cast<SMSSendModemCMD*>(request)->EndStream(&port, false);
        } else {
            static_cast<SocketStreamWriteModemCMD*>(request)->WriteSteamContent(&port);
        }
        ASSERT_TRUE(port.acceptPayload());
        feed();
    }
    size_t i = *reply.prompt ? 1 : 0;
    auto checkLines = [&](std::string text, MODEM_RESPONSE_TYPE type) {
        while (!text.empty()) {
            auto end = text.find("\r\n");
            ASSERT_LT(i, modem.types.size());
            EXPECT_EQ(type, modem.types[i]);
            EXPECT_EQ(text.substr(0,end), modem.lines[i++]);
            if (end == std::string::npos) break;
            text.erase(0,end+2);
        }
    };
    checkLines(reply.data, MODEM_RESPONSE_DATA);
    checkLines(reply.result, MODEM_RESPONSE_OK);
    checkLines(reply.event, MODEM_RESPONSE_EVENT);
    EXPECT_EQ(i, modem.types.size());
    timeOffset += GSM_DATA_COLLISION_DELAY;
    Timer::Loop();
    EXPECT_FALSE(modem.IsBusy());
}

INSTANTIATE_TEST_SUITE_P(AT, CommandTest, testing::ValuesIn(replies),
    [](const testing::TestParamInfo<Exchange> &info) {
        std::string name;
        for (char c : std::string(info.param.request)) {
            if (c == '=' || c == '?') break;
            if (c != '+') name += c;
        }
        return name + "_" + std::to_string(info.index);
    });

TEST_F(SerialTest, ErrorCodesAndAbort) {
    for (auto item : {std::pair{"ERROR",0}, {"+CME ERROR: 10",10}, {"+CMS ERROR: 500",500}, {"ABORTED",0}}) {
        ASSERT_TRUE(modem.Send(new BaseModemCMD("+CSQ")));
        feed(std::string("AT+CSQ\r\n") + item.first + "\r\n");
        ASSERT_FALSE(modem.types.empty());
        EXPECT_EQ(modem.types.back(), std::string(item.first) == "ABORTED" ? MODEM_RESPONSE_ABORTED : MODEM_RESPONSE_ERROR);
        EXPECT_EQ(item.second, modem.error);
        timeOffset += GSM_DATA_COLLISION_DELAY;
        Timer::Loop();
        EXPECT_FALSE(modem.IsBusy());
    }
}

TEST_F(SerialTest, SilenceTimesOutOnce) {
    ASSERT_TRUE(modem.Send(new BaseModemCMD("+CSQ", 100)));
    timeOffset = 99;
    Timer::Loop();
    EXPECT_TRUE(modem.types.empty());
    ++timeOffset;
    Timer::Loop();
    Timer::Loop();
    EXPECT_EQ(modem.types, std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_TIMEOUT});
    EXPECT_FALSE(modem.IsBusy());
}

TEST_F(SerialTest, EventBeforeFragmentedEcho) {
    ASSERT_TRUE(modem.Send(new BaseModemCMD("+CSQ")));
    feed("+CREG: 1\r\nAT+C");
    feed("SQ\r\n+CSQ: 20,");
    feed("99\r\nOK\r\n");
    EXPECT_EQ(modem.types, (std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_EVENT, MODEM_RESPONSE_DATA, MODEM_RESPONSE_OK}));
    EXPECT_EQ(modem.lines, (std::vector<std::string>{"+CREG: 1","+CSQ: 20,99","OK"}));
}

TEST_F(SerialTest, FixedLengthPreservesBinaryData) {
    modem.SetExpectFixedLength(4);
    feed(std::string("A\0\r\n",4));
    ASSERT_EQ(modem.types, std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_EXPECT_DATA});
    EXPECT_EQ(modem.lines[0], std::string("A\0\r\n",4));
}

TEST_F(SerialTest, BootChangesSpeedAndPrioritizesForcedCommands) {
    modem.manageBoot = true;
    EXPECT_FALSE(modem.AddCommand(new BaseModemCMD("+CSQ")));
    modem.StartModem();
    exchange("AT");
    exchange("AT+IPR=921600");
    exchange("AT");
    exchange("AT+CMEE=1");
    ASSERT_TRUE(modem.IsBooted());
    EXPECT_EQ(1, modem.boots);
    EXPECT_EQ(0, modem.failures);
    ASSERT_TRUE(modem.AddCommand(new BaseModemCMD("+CSQ")));
    ASSERT_TRUE(modem.ForceCommand(new BaseModemCMD("+CPIN", MODEM_COMMAND_TIMEOUT, true)));
    exchange("AT+CPIN?");
    exchange("AT+CSQ");
}

TEST_F(SerialTest, QuectelSendFailureIsTerminal) {
    ASSERT_TRUE(modem.Send(new CharModemCMD("0,2", "+QISEND")));
    feed("AT+QISEND=0,2\r\nSEND FAIL\r\n");
    EXPECT_EQ(modem.types, std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_ERROR});
    timeOffset += GSM_DATA_COLLISION_DELAY;
    Timer::Loop();
    EXPECT_FALSE(modem.IsBusy());
}

TEST_F(SerialTest, RejectsUnknownWireCommand) {
    port.tx = "AT+UNKNOWN\r\n";
    EXPECT_FALSE(port.respond());
    EXPECT_TRUE(port.rx.empty());
}

TEST_F(SerialTest, UnsolicitedNotificationsStaySeparate) {
    for (const char *event : {"*ATREADY", "+IPCLOSE: 0,1", "+RECEIVE,0,2",
        "+CMT: \"+15550100\"", "+QIURC: \"closed\",0", "+QIND: \"smsfull\"",
        "+CIPEVENT: NETWORK CLOSED UNEXPECTEDLY", "+UUDTMFD: 1", "+UUPSDD: 0",
        "+UUSTS: 1", "+UUSOCO: 0,0", "+UUSOCL: 0", "+UUSORD: 0,2"}) {
        const auto count = modem.types.size();
        feed(std::string(event) + "\r\n");
        ASSERT_EQ(count + 1, modem.types.size());
        EXPECT_EQ(MODEM_RESPONSE_EVENT, modem.types.back());
        EXPECT_EQ(event, modem.lines.back());
    }
}

TEST_F(SerialTest, BootRetriesAfterMissingEcho) {
    modem.manageBoot = true;
    modem.StartModem();
    modem.Loop();
    ASSERT_EQ("AT\r\n", port.tx);
    port.tx.clear();
    timeOffset += MODEM_BOOT_COMMAND_TIMEOUT;
    Timer::Loop();
    exchange("AT");
    EXPECT_EQ(0, modem.failures);
    EXPECT_FALSE(modem.IsBooted());
}

TEST_F(SerialTest, NoResponseDuringBootSignalsFailure) {
    modem.manageBoot = true;
    modem.StartModem();
    modem.Loop();
    timeOffset += GSM_MODEM_INIT_TIMEOUT;
    Timer::Loop();
    EXPECT_EQ(1, modem.failures);
    EXPECT_FALSE(modem.IsBooted());
}

TEST_F(SerialTest, EchoWithoutResultExpiresExactlyOnce) {
    ASSERT_TRUE(modem.Send(new BaseModemCMD("+CSQ", 100)));
    feed("AT+CSQ\r\n");
    timeOffset += 100;
    Timer::Loop();
    timeOffset += 100;
    Timer::Loop();
    EXPECT_FALSE(modem.IsBusy());
    EXPECT_EQ(modem.types, std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_TIMEOUT});
}

TEST_F(SerialTest, EmptyLineCannotDisableTimeout) {
    ASSERT_TRUE(modem.Send(new BaseModemCMD("+CSQ", 100)));
    feed("AT+CSQ\r\n+CSQ: 20,99\r\n\r\n");
    timeOffset += 100;
    Timer::Loop();
    EXPECT_FALSE(modem.IsBusy());
    EXPECT_EQ(modem.types, (std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_DATA, MODEM_RESPONSE_TIMEOUT}));
}

TEST_F(SerialTest, TrafficCannotExtendAbsoluteDeadline) {
    ASSERT_TRUE(modem.Send(new BaseModemCMD("+CSQ", 100)));
    feed("AT+CSQ\r\n");
    for (int i = 0; i < 3; ++i) {
        timeOffset += 60;
        Timer::Loop();
        ASSERT_TRUE(modem.IsBusy());
        feed("+CSQ: 20,99\r\n");
    }
    timeOffset += 20;
    Timer::Loop();
    ASSERT_EQ(4u, modem.types.size());
    EXPECT_EQ(MODEM_RESPONSE_TIMEOUT, modem.types.back());
    EXPECT_FALSE(modem.IsBusy());
}

TEST_F(SerialTest, IncompleteBinaryReadReleasesCommandAndRestoresLineMode) {
    ASSERT_TRUE(modem.Send(new BaseModemCMD("+QIRD", 1000)));
    feed("AT+QIRD\r\n");
    modem.SetExpectFixedLength(4, 50);
    feed("AB");
    timeOffset += 50;
    Timer::Loop();
    ASSERT_EQ(modem.types, std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_TIMEOUT});
    EXPECT_FALSE(modem.IsBusy());
    feed("+CREG: 1\r\n");
    EXPECT_EQ("+CREG: 1", modem.lines.back());
}

TEST_F(SerialTest, TimeoutRestartsModemWithoutDebugOutput) {
    boot();
    ASSERT_TRUE(modem.AddCommand(new BaseModemCMD("+CSQ", 100)));
    modem.Loop();
    ASSERT_EQ("AT+CSQ\r\n", port.tx);
    port.tx.clear();
    timeOffset += 100;
    Timer::Loop();
    EXPECT_FALSE(modem.IsBooted());
    exchange("AT");
}

TEST_F(SerialTest, FlushDisarmsBothTimers) {
    ASSERT_TRUE(modem.Send(new BaseModemCMD("+CSQ", 100)));
    modem.Flush();
    timeOffset += 300;
    Timer::Loop();
    EXPECT_TRUE(modem.types.empty());
    EXPECT_FALSE(modem.IsBusy());
}

TEST_F(SerialTest, SemicolonDoesNotEnablePrompt) {
    auto cmd = new BaseModemCMD("D123");
    cmd->SetEndSemicolon(true);
    EXPECT_TRUE(cmd->GetEndSemicolon());
    EXPECT_FALSE(cmd->GetHasExtraTrigger());
    ASSERT_TRUE(modem.Send(cmd));
    EXPECT_EQ("ATD123;\r\n", port.tx);
    feed("ATD123;\r\nOK\r\n");
    EXPECT_EQ(modem.types, std::vector<MODEM_RESPONSE_TYPE>{MODEM_RESPONSE_OK});
}

TEST(CommandLifetime, LongArrayCopiesValuesAndReleasesStorage) {
    for (int i = 0; i < 1000; ++i) {
        long values[] = {120000,10000,10000};
        LongArrayModemCMD cmd(values, 3, "+CIPTIMEOUT");
        values[0] = 0;
        Print out;
        cmd.WriteStream(&out);
        ASSERT_EQ("120000,10000,10000", out.tx);
    }
    LongArrayModemCMD empty(nullptr, 0, "+CIPTIMEOUT");
    EXPECT_EQ(nullptr, empty.values);
}

TEST(GSMAddress, RequiresFourDecimalOctets) {
    IPAddr ip;
    ASSERT_TRUE(GetAddr("0.1.254.255", &ip));
    EXPECT_EQ(0, ip.octet[0]);
    EXPECT_EQ(1, ip.octet[1]);
    EXPECT_EQ(254, ip.octet[2]);
    EXPECT_EQ(255, ip.octet[3]);
    EXPECT_FALSE(GetAddr(nullptr, &ip));
    EXPECT_FALSE(GetAddr("1.2.3.4", nullptr));
    for (const char *bad : {"", ".1.2.3", "1.2.3.", "1..2.3", "1.2.3", "1.2.3.4.5",
                            "1.2.3.256", "0000.1.2.3", "1.2.-1.4", "1.2.3.4x"}) {
        ip.dword = 123;
        EXPECT_FALSE(GetAddr(bad, &ip)) << bad;
        EXPECT_EQ(0u, ip.dword);
    }
}

struct Tracked : BaseModemCMD {
    std::atomic<int> &destroyed;
    explicit Tracked(std::atomic<int> &n) : BaseModemCMD("+CSQ"), destroyed(n) {}
    ~Tracked() override { ++destroyed; }
};

TEST_F(SerialTest, ConcurrentProducersRespectCapacityAndOwnership) {
    std::atomic<int> accepted{0}, destroyed{0};
    boot();
    std::vector<std::thread> writers;
    for (int i = 0; i < 4; ++i) {
        writers.emplace_back([&, i] {
            for (int j = 0; j < 100; ++j) {
                auto cmd = new Tracked(destroyed);
                if (i % 2 ? modem.AddCommand(cmd) : modem.ForceCommand(cmd)) ++accepted;
            }
        });
    }
    for (auto &worker : writers) worker.join();
    EXPECT_EQ(OUT_MESSAGE_STACK_SIZE, accepted.load());
    EXPECT_EQ(OUT_MESSAGE_STACK_SIZE, modem.GetCommandStackCount());
    EXPECT_EQ(400 - OUT_MESSAGE_STACK_SIZE, destroyed.load());
    modem.Flush();
    EXPECT_EQ(400, destroyed.load());
}

TEST_F(SerialTest, ConcurrentEnqueueAndDispatchDoNotLoseAcceptedCommands) {
    boot();
    std::atomic<int> destroyed{0}, accepted{0}, running{2};
    std::atomic<bool> start{false};
    auto produce = [&](bool priority) {
        while (!start.load()) std::this_thread::yield();
        for (int i = 0; i < 500; ++i) {
            auto cmd = new Tracked(destroyed);
            if (priority ? modem.ForceCommand(cmd) : modem.AddCommand(cmd)) ++accepted;
            std::this_thread::yield();
        }
        --running;
    };
    std::thread first(produce, false), second(produce, true);
    int dispatched = 0;
    start = true;
    while (running.load() || modem.GetCommandStackCount()) {
        modem.Loop();
        if (port.tx.empty()) {
            std::this_thread::yield();
            continue;
        }
        EXPECT_EQ("AT+CSQ\r\n", port.tx);
        port.tx.clear();
        feed("AT+CSQ\r\nOK\r\n");
        ++dispatched;
        timeOffset += GSM_DATA_COLLISION_DELAY;
        Timer::Loop();
    }
    first.join();
    second.join();
    EXPECT_GT(dispatched, 0);
    EXPECT_EQ(accepted.load(), dispatched);
    EXPECT_EQ(1000, destroyed.load());
}

// Exercise the real socket queue and AddCommand ownership contract without a network.
struct SocketHarness : GSMSocketManager {
    explicit SocketHarness(Modem &modem, size_t capacity = SocketWriteSlot::defaultCapacity)
        : GSMSocketManager(&modem, nullptr, 1, capacity) {}
    std::vector<std::string> attempts;
    bool record = true;
    bool hex = false;
    bool ConnectSocketInternal(GSMSocket *) override {
        OnSocketCreated(0);
        OnSocketConnection(0, GSM_SOCKET_ERROR_NONE);
        return true;
    }
    bool SendInternal(GSMSocket *socket, SocketWriteSlot &slot, size_t length) override {
        if (record) attempts.emplace_back(reinterpret_cast<char *>(slot.data()), length);
        if (hex) return QueueWrite<SocketHEXWriteModemCMD>(socket->GetId(), slot, length, "+USOWR");
        return QueueWrite<SocketStreamWriteModemCMD>(socket->GetId(), slot, length, "+QISEND");
    }
    void complete() { SendNextAvailableData(); }
    bool Connect(GSMSocket *) override { return true; }
    bool SetKeepAlive(GSMSocket *) override { return true; }
    bool SetTCPNoDelay(GSMSocket *) override { return true; }
    bool SetSSL(GSMSocket *) override { return true; }
    bool Close(uint8_t) override { return true; }
    bool OnGSMResponse(BaseModemCMD *cmd, char *, size_t, MODEM_RESPONSE_TYPE type) override {
        if (type == MODEM_RESPONSE_EXTRA_TRIGGER) {
            static_cast<SocketStreamWriteModemCMD *>(cmd)->WriteSteamContent(gsmManager->GetModemStream());
        }
        if (type == MODEM_RESPONSE_OK) complete();
        return true;
    }
    bool OnGSMEvent(char *, size_t) override { return false; }
};

TEST_F(SerialTest, WriteCapacitySplitsStreamAndHexCommands) {
    boot();
    for (bool hex : {false, true}) {
        for (size_t capacity : {37u, 256u}) {
            SocketHarness manager(modem, capacity);
            manager.hex = hex;
            EXPECT_EQ(capacity, manager.GetWriteCapacity());
            auto socket = manager.ConnectSocket(IPAddr{}, 80);
            ASSERT_NE(nullptr, socket);
            std::vector<uint8_t> bytes(capacity + 3, 'A');
            ASSERT_TRUE(socket->SendData(bytes.data(), bytes.size()));
            for (auto size : {capacity, size_t(3)}) {
                modem.Loop();
                auto expected = std::string(hex ? "AT+USOWR=0," : "AT+QISEND=0,") + std::to_string(size);
                if (hex) {
                    expected += ",\"";
                    for (size_t i = 0; i < size; ++i) expected += "41";
                    expected += "\"";
                }
                EXPECT_EQ(expected + "\r\n", port.tx);
                port.tx.clear();
                modem.Flush();
                manager.complete();
            }
            EXPECT_EQ(2u, manager.attempts.size());
        }
    }
}

TEST_F(SerialTest, CapacityDefaultsAndRingLimit) {
    EXPECT_EQ(128u, SocketHarness(modem).GetWriteCapacity());
    EXPECT_EQ(128u, SocketHarness(modem, 0).GetWriteCapacity());
    EXPECT_EQ(2048u, SocketHarness(modem, 4096).GetWriteCapacity());
}

TEST_F(SerialTest, QueueRejectionPreservesPacketForRetry) {
    boot();
    SocketHarness manager(modem);
    auto socket = manager.ConnectSocket(IPAddr{}, 80);
    ASSERT_NE(nullptr, socket);
    for (int i = 0; i < OUT_MESSAGE_STACK_SIZE; ++i)
        ASSERT_TRUE(modem.AddCommand(new BaseModemCMD("+CSQ")));
    uint8_t bytes[] = {0, 1, 2};
    ASSERT_TRUE(socket->SendData(bytes, sizeof(bytes)));
    ASSERT_EQ(1u, manager.attempts.size());
    modem.Flush();
    timeOffset += GSM_DATA_COLLISION_DELAY;
    Timer::Loop();
    ASSERT_EQ(2u, manager.attempts.size());
    EXPECT_EQ(std::string("\0\1\2", 3), manager.attempts.back());
    EXPECT_EQ(1u, modem.GetCommandStackCount());
    manager.complete();
    EXPECT_EQ(2u, manager.attempts.size());
}

TEST_F(SerialTest, OversizeWriteDoesNotChangeBufferedData) {
    boot();
    SocketHarness manager(modem);
    auto socket = manager.ConnectSocket(IPAddr{}, 80);
    ASSERT_NE(nullptr, socket);
    std::vector<uint8_t> data(2049, 'x');
    EXPECT_FALSE(socket->SendData(data.data(), data.size()));
    EXPECT_TRUE(manager.attempts.empty());
    ASSERT_TRUE(socket->SendData(data.data(), 1));
    ASSERT_TRUE(socket->SendData(data.data(), 2047));
    uint8_t last[] = {'a', 'b'};
    EXPECT_FALSE(socket->SendData(last, 2));
    ASSERT_TRUE(socket->SendData(last + 1, 1));
    for (int i = 0; i < 16; ++i) {
        modem.Flush();
        manager.complete();
    }
    ASSERT_EQ(17u, manager.attempts.size());
    EXPECT_EQ(std::string(127, 'x') + "b", manager.attempts.back());
}

TEST_F(SerialTest, RingWrapPreservesOrderAndRejectsOverflow) {
    boot();
    SocketHarness manager(modem);
    auto socket = manager.ConnectSocket(IPAddr{}, 80);
    ASSERT_NE(nullptr, socket);
    uint8_t prefix[] = {1, 2, 3};
    ASSERT_TRUE(socket->SendData(prefix, sizeof(prefix)));
    std::vector<uint8_t> bytes(2048);
    for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = i % 251;
    ASSERT_TRUE(socket->SendData(bytes.data(), 2046));
    EXPECT_FALSE(socket->SendData(prefix, 3));
    ASSERT_TRUE(socket->SendData(bytes.data() + 2046, 2));
    EXPECT_FALSE(socket->SendData(prefix, 1));
    std::string actual;
    for (size_t i = 0; i < 16; ++i) {
        modem.Flush();
        manager.complete();
        ASSERT_EQ(i + 2, manager.attempts.size());
        actual += manager.attempts.back();
    }
    EXPECT_EQ(std::string(reinterpret_cast<char *>(bytes.data()), bytes.size()), actual);
}

TEST_F(SerialTest, StreamSlotSurvivesInputReuseAndDefersNextPacketUntilReleased) {
    boot();
    SocketHarness manager(modem);
    modem.handler = &manager;
    auto socket = manager.ConnectSocket(IPAddr{}, 80);
    ASSERT_NE(nullptr, socket);
    uint8_t bytes[] = {'A','B'};
    ASSERT_TRUE(socket->SendData(bytes, 2));
    bytes[0] = 'Z';
    ASSERT_TRUE(socket->SendData(bytes, 2));
    for (auto expected : {"AB", "ZB"}) {
        modem.Loop();
        ASSERT_EQ("AT+QISEND=0,2\r\n", port.tx);
        port.tx.clear();
        feed("AT+QISEND=0,2\r\n>");
        EXPECT_EQ(std::string(expected) + "\x1a", port.tx);
        port.tx.clear();
        feed("SEND OK\r\n");
        timeOffset += GSM_DATA_COLLISION_DELAY;
        Timer::Loop();
    }
    EXPECT_EQ(0u, modem.GetCommandStackCount());
}

TEST_F(SerialTest, QueuedHexPayloadOutlivesSocket) {
    boot();
    SocketHarness manager(modem);
    manager.hex = true;
    auto socket = manager.ConnectSocket(IPAddr{}, 80);
    ASSERT_NE(nullptr, socket);
    uint8_t bytes[] = {0, 0xAB, 0xFF};
    ASSERT_TRUE(socket->SendData(bytes, 3));
    manager.OnModemReboot();
    ASSERT_EQ(nullptr, manager.GetSocket(0));
    modem.Loop();
    EXPECT_EQ("AT+USOWR=0,3,\"00ABFF\"\r\n", port.tx);
    modem.Flush();
}

#ifdef GSM_TRACK_ALLOCATIONS
static std::atomic<size_t> allocationCount{0};
static const int hooks = __sanitizer_install_malloc_and_free_hooks(
    [](const volatile void *, size_t) { allocationCount.fetch_add(1, std::memory_order_relaxed); },
    [](const volatile void *) {});

TEST_F(SerialTest, SendDataAndCommandDispatchDoNotAllocate) {
    ASSERT_GT(hooks, 0);
    boot();
    SocketHarness manager(modem, 256);
    manager.record = false;
    auto socket = manager.ConnectSocket(IPAddr{}, 80);
    ASSERT_NE(nullptr, socket);
    modem.handler = &manager;
    const auto calibration = allocationCount.load();
    port.tx.reserve(1024);
    ASSERT_GT(allocationCount.load(), calibration);
    uint8_t bytes[256] = {};
    for (bool hex : {false, true}) {
        manager.hex = hex;
        std::string prompt = "AT+QISEND=0,256\r\n>";
        const auto before = allocationCount.load();
        bool sent = socket->SendData(bytes, sizeof(bytes));
        modem.Loop();
        if (!hex) {
            port.rx.swap(prompt);
            modem.Loop(); // echo
            modem.Loop(); // prompt and binary payload
        }
        const auto count = allocationCount.load() - before;
        ASSERT_TRUE(sent);
        EXPECT_EQ(0u, count);
        EXPECT_GT(port.tx.size(), sizeof(bytes));
        modem.Flush();
        manager.complete();
        port.tx.clear();
    }
}
#endif
} // namespace
