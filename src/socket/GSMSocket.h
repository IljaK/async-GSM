#pragma once
#include <stdio.h>
#include <stdint.h>
#include "GSMSocketManager.h"
#include "common/GSMUtils.h"
#include "GSMSocketTypes.h"

class GSMSocketManager;

class GSMSocket: public ITimerCallback {
private:
    GSM_SOCKET_ERROR error = GSM_SOCKET_ERROR_NONE;
    Timer destroyTimer;
    Timer retryTimer;
    static constexpr size_t txCapacity = 2048;
    uint8_t txBuffer[txCapacity];
    size_t txHead = 0;
    size_t txSize = 0;

    size_t PeekPacket(uint8_t *dest, size_t capacity) const;
    void ConsumePacket(size_t length);

    uint8_t socketId = GSM_SOCKET_ERROR_ID;
    GSM_SOCKET_STATE state = GSM_SOCKET_STATE_CREATING;
    uint32_t keepAliveMS = 0;
    bool noTCPDelay = false;
    GSM_SOCKET_SSL sslType = GSM_SOCKET_SSL_DISABLE;

    IPAddr ip;
    uint16_t port = 0;

    GSMSocketManager * socketManager = NULL;

protected:
    void OnKeepAliveConfirm();
    void OnSSLConfirm();
    void OnSocketCreated(uint8_t socketId);
    void OnSocketConnection(GSM_SOCKET_ERROR error);
    void OnTCPNoDelayConfirm();

    friend class GSMSocketManager;
public:
    GSMSocket(GSMSocketManager * socketManager, IPAddr ip, uint16_t port, bool noTCPDelay = true, uint32_t keepAliveMS = 300000ul, GSM_SOCKET_SSL sslType = GSM_SOCKET_SSL_DISABLE);
    virtual ~GSMSocket();

	void OnTimerComplete(Timer * timer) override;

    uint8_t GetId();
    IPAddr GetIp();
    uint16_t GetPort();
    GSM_SOCKET_STATE GetState();

    // TODO: ?
    // uint16_t GetAvailable();
    // uint8_t *GetData();

    GSM_SOCKET_SSL SSLType();

    bool Close();

    bool StartListen(uint16_t port);
    // True means the entire message was buffered, not acknowledged by the modem.
    bool SendData(uint8_t *data, size_t len);
    bool IsConnected();
    bool IsInitialising();

    uint32_t GetKeepAliveMS();
};
