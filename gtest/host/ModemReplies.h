#pragma once
#include "Arduino.h"
#include <ostream>

// One exchange per wire format. Data precedes the final result, URCs follow it.
struct Exchange {
    const char *request;
    const char *data = "";
    const char *event = "";
    const char *prompt = "";
    const char *result = "OK";
};

inline void PrintTo(const Exchange &reply, std::ostream *out) {
    *out << reply.request;
}

inline constexpr Exchange replies[] = {
    {"AT"}, {"ATH"}, {"ATI", "Mock modem"},
    {"AT+IPR=115200"}, {"AT+IPR=921600"}, {"AT+CMEE=1"}, {"AT+CMEE=2"},
    {"AT+GMI","u-blox"}, {"AT+CGMI","Quectel"},
    {"AT+GMM","SARA-U201"}, {"AT+CGMM","EC25"},
    {"AT+GMR","23.60"}, {"AT+CGMR","EC25EFAR06A01M4G"},
    {"AT+CPIN?", "+CPIN: READY"}, {"AT+CPIN=\"1234\""},
    {"AT+CREG=1"}, {"AT+CREG?", "+CREG: 1,1"},
    {"AT+COPS?", "+COPS: 0,0,\"TestNet\",7"}, {"AT+COPS=0"}, {"AT+COPS=2"},
    {"AT+CSQ", "+CSQ: 20,99"}, {"AT+CTZU=1"},
    {"AT+CCLK?", "+CCLK: \"26/12/13,12:34:56+08\""},
    {"AT+CMGF=1"}, {"AT+CNMI=2,2,0,0,0"},
    {"AT+CMGS=\"+15550100\"", "+CMGS: 7", "", "> "},
    {"AT+CPBW=1,\"+15550100\",145,\"Test\""},
    {"AT+CLCC", "+CLCC: 1,1,4,0,0,\"+15550100\",145"},
    {"AT+CVHU=0"}, {"AT+CHUP"},
    {"AT+CGATT?", "+CGATT: 1"}, {"AT+CGATT=1"},
    {"AT+CGDCONT=1,\"IP\",\"internet\""},
    {"AT+CGAUTH=1,0"}, {"AT+CGACT=1,1"}, {"AT+CGACT=0,1"},
    {"AT+CGPADDR=1", "+CGPADDR: 1,192.0.2.1"},

    // u-blox
    {"AT+UREG=1"}, {"AT+UREG?", "+UREG: 1,1"}, {"AT+UTEMP?", "+UTEMP: 25"},
    {"AT+USTS=1"}, {"AT+UCALLSTAT=1"}, {"AT+UDTMFD=1,2"},
    {"AT+UGPIOC=16,2"}, {"AT+UDCONF=1,1"}, {"AT+UDYNDNS=0"},
    {"AT+UPSD=0,1,\"internet\""}, {"AT+UPSD=0,2,\"user\""},
    {"AT+UPSD=0,3,\"pass\""}, {"AT+UPSD=0,7,\"0.0.0.0\""},
    {"AT+UPSDA=0,3"}, {"AT+UPSDA=0,4"},
    {"AT+UPSND=0,0", "+UPSND: 0,0,\"192.0.2.1\""},
    {"AT+UPSND=0,8", "+UPSND: 0,8,1"},
    {"AT+UDNSRN=0,\"example.test\"", "+UDNSRN: \"192.0.2.2\""},
    {"AT+USOCR=6", "+USOCR: 0"}, {"AT+USOSEC=0,1"},
    {"AT+USOSO=0,6,1,1"}, {"AT+USOSO=0,6,2,30000"}, {"AT+USOSEC=0,1,0"},
    {"AT+USOCO=0,\"192.0.2.2\",443"},
    {"AT+USOWR=0,2,\"4142\"", "+USOWR: 0,2"},
    {"AT+USORD=0,2", "+USORD: 0,2,\"4142\""}, {"AT+USOCL=0"},

    // SIMCom
    {"AT+CNSMOD=1"}, {"AT+CNSMOD?", "+CNSMOD: 0,8"}, {"AT+CPMUTEMP", "+CPMUTEMP: 25"},
    {"AT+CMTE=1"}, {"AT+CMTE?", "+CMTE: 0,25"}, {"AT+CIPCCFG=10,0,0,1,1,0,500"},
    {"AT+CIPTIMEOUT=120000,10000,10000"},
    {"AT+NETOPEN?", "+NETOPEN: 1"}, {"AT+NETOPEN", "", "+NETOPEN: 0"},
    {"AT+CDNSGIP=\"example.test\"", "", "+CDNSGIP: 1,\"example.test\",\"192.0.2.2\""},
    {"AT+CIPOPEN=0,\"TCP\",\"192.0.2.2\",443", "", "+CIPOPEN: 0,0"},
    {"AT+CIPSEND=0,2", "", "+CIPSEND: 0,2,2", ">"},
    {"AT+CIPRXGET=1"}, {"AT+CIPRXGET=2,0,2", "+CIPRXGET: 2,0,2,0\r\nAB"},
    {"AT+CIPCLOSE=0", "", "+CIPCLOSE: 0,0"},

    // Quectel
    {"AT+QNWINFO", "+QNWINFO: \"FDD LTE\",\"00101\",\"LTE BAND 3\",1300"},
    {"AT+QTEMP", "+QTEMP: \"cpu\",\"25\""},
    {"AT+QURCCFG=\"urcport\",\"uart1\""}, {"AT+QINDCFG=\"csq\",1"},
    {"AT+QINDCFG=\"smsincoming\",1"}, {"AT+QINDCFG=\"act\",1"},
    {"AT+QINDCFG=\"ccinfo\",1"}, {"AT+QINDCFG=\"all\",1"},
    {"AT+QICSGP=1,1,\"internet\",\"\",\"\",0"},
    {"AT+QIACT=1"}, {"AT+QIACT?", "+QIACT: 1,1,1,\"192.0.2.1\""},
    {"AT+QIDEACT=1"},
    {"AT+QIDNSGIP=1,\"example.test\"", "", "+QIURC: \"dnsgip\",0,1,60\r\n+QIURC: \"dnsgip\",\"192.0.2.2\""},
    {"AT+QIOPEN=1,0,\"TCP\",\"192.0.2.2\",443,0,0", "", "+QIOPEN: 0,0"},
    {"AT+QISEND=0,2", "", "", ">", "SEND OK"},
    {"AT+QIRD=0,2", "+QIRD: 2\r\nAB"}, {"AT+QICLOSE=0"}
};

struct MockPort : HardwareSerial {
    const Exchange *pending = nullptr;

    void finish(const Exchange &reply) {
        if (*reply.data) rx += std::string(reply.data) + "\r\n";
        rx += std::string(reply.result) + "\r\n";
        if (*reply.event) rx += std::string(reply.event) + "\r\n";
    }

    bool respond() {
        if (pending) return false;
        for (const auto &reply : replies) {
            if (tx != std::string(reply.request) + "\r\n") continue;
            rx += tx;
            tx.clear();
            if (*reply.prompt) {
                pending = &reply;
                rx += reply.prompt;
            } else finish(reply);
            return true;
        }
        return false;
    }

    bool acceptPayload() {
        if (!pending) return false;
        if (tx != "AB\x1a") return false;
        tx.clear();
        finish(*pending);
        pending = nullptr;
        return true;
    }
};
