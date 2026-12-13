#pragma once
#include "GSMModemManager.h"
#include "GPRSManager.h"
#include "SocketArray.h"
#include "GSMSocket.h"
#include "IGSMSocketManager.h"
#include "command/BaseModemCMD.h"
#include "array/ByteStackArray.h"
#include "common/GSMUtils.h"

constexpr unsigned long SOCKET_CONNECTION_TIMEOUT = 60000000ul;
constexpr unsigned long SOCKET_CMD_TIMEOUT = 10000000ul;

#define GSM_SOCKET_BUFFER_SIZE 256

class SocketArray;

class GSMSocketManager: public IBaseGSMHandler
{
private:
    SocketArray *socketArray = NULL;
    IGSMSocketManager *socketHandler = NULL;
    uint8_t pendingSockTransmission = 255; // 255 = NONE
    bool DestroySocket(uint8_t socketId);
protected:
    GPRSManager *gprsManager = NULL;
    GSMModemManager *gsmManager = NULL;
    friend class GSMSocket;
    
    virtual bool Connect(GSMSocket *socket) = 0;
    virtual bool SetKeepAlive(GSMSocket *socket) = 0;
    virtual bool SetTCPNoDelay(GSMSocket *socket) = 0;
    virtual bool SetSSL(GSMSocket *socket) = 0;
    virtual bool Close(uint8_t socketId) = 0;
    size_t Send(GSMSocket *socket);
    virtual bool SendInternal(GSMSocket *socket, SocketWriteSlot &slot, size_t length) = 0;
    template<class Command>
    bool QueueWrite(uint8_t socketId, SocketWriteSlot &slot, size_t length, const char *name) {
        auto cmd = slot.prepare<Command>(socketId, length, name, SOCKET_CMD_TIMEOUT);
        if (gsmManager->TryEnqueue(cmd, false, false)) return true;
        slot.release(cmd);
        return false;
    }
    size_t SendNextAvailableData();

    void OnSSLConfirm(uint8_t socketId);
    void OnKeepAliveConfirm(uint8_t socketId);
    void OnTCPNoDelayConfirm(uint8_t socketId);
    void OnSocketData(uint8_t socketId, uint8_t *data, size_t len);
    void OnSocketClosed(uint8_t socketId);
    GSMSocket * OnSocketCreated(uint8_t socketId);
    void OnSocketConnection(uint8_t socketId, GSM_SOCKET_ERROR error);

    GSMSocket * GetInitialisingSocket();
    uint8_t GetNextAvailableSocketIndex();

    // Start Socket connection
    virtual bool ConnectSocketInternal(GSMSocket *socket) = 0;

public:
    GSMSocketManager(GSMModemManager *gsmManager, GPRSManager *gprsManager, uint8_t socketsAmount);
    virtual ~GSMSocketManager();
    void SetSocketHandler(IGSMSocketManager *socketHandler);

    //bool OnGSMResponse(BaseModemCMD *request, char * response, size_t respLen, MODEM_RESPONSE_TYPE type) override;
    //bool OnGSMEvent(char * data, size_t dataLen) override;
    // bool OnGSMExpectedData(uint8_t * data, size_t dataLen) override;

    //virtual bool CreateSocket() = 0;
    virtual bool CloseSocket(uint8_t socketId);

    void OnModemReboot();

    GSMSocket * GetSocket(uint8_t socketId);
    void PrintDebug(Print *stream);
    bool IsMaxCreated();

    GSMSocket *ConnectSocket(IPAddr ip, uint16_t port);
    void CloseAll();
};