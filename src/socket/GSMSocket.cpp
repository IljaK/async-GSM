#include "GSMSocket.h"


GSMSocket::GSMSocket(GSMSocketManager * socketManager, IPAddr ip, uint16_t port, bool noTCPDelay, uint32_t keepAliveMS, GSM_SOCKET_SSL sslType):
    destroyTimer(this),
    retryTimer(this)
{
    this->socketManager = socketManager;
    this->ip = ip;
    this->port = port;
    this->noTCPDelay = noTCPDelay;
    this->keepAliveMS = keepAliveMS;
    this->sslType = sslType;

    // TODO: Start timer:
    destroyTimer.StartMicros(SOCKET_CLOSE_CONNECT_FAIL_TIMEOUT);
}
GSMSocket::~GSMSocket() = default;


void GSMSocket::OnSocketCreated(uint8_t socketId)
{
    this->socketId = socketId;
    state = GSM_SOCKET_STATE_CONNECTING;

    if (keepAliveMS > 0) {
        socketManager->SetKeepAlive(this);
    } else if (sslType > GSM_SOCKET_SSL_DISABLE) {
        socketManager->SetSSL(this);
    } else if (noTCPDelay) {
        socketManager->SetTCPNoDelay(this);
    } else {
        socketManager->Connect(this);
    }
}


void GSMSocket::OnSocketConnection(GSM_SOCKET_ERROR error)
{
    this->error = error;
    if (error != GSM_SOCKET_ERROR_NONE) {
        socketManager->Close(socketId);
        state = GSM_SOCKET_STATE_CLOSING_DELAY;
        // Self destruction...
        destroyTimer.StartMicros(SOCKET_CLOSE_CONNECT_FAIL_TIMEOUT);
        return;
    }
    state = GSM_SOCKET_STATE_READY;
    destroyTimer.Stop();
}

void GSMSocket::OnKeepAliveConfirm()
{
    if (sslType > GSM_SOCKET_SSL_DISABLE) {
        socketManager->SetSSL(this);
    } else if (noTCPDelay) {
        socketManager->SetTCPNoDelay(this);
    } else {
        socketManager->Connect(this);
    }
}

void GSMSocket::OnSSLConfirm()
{
    if (noTCPDelay) {
        socketManager->SetTCPNoDelay(this);
    } else {
        socketManager->Connect(this);
    }
}

void GSMSocket::OnTCPNoDelayConfirm()
{
    socketManager->Connect(this);
}

bool GSMSocket::Close()
{
    if (state == GSM_SOCKET_STATE_CLOSING || state == GSM_SOCKET_STATE_CLOSING_DELAY) {
        return false;
    }
    state = GSM_SOCKET_STATE_CLOSING;
    return socketManager->Close(socketId);
}

bool GSMSocket::StartListen(uint16_t port)
{
    return false;
}

bool GSMSocket::SendData(uint8_t *data, size_t len)
{
    if (!IsConnected() || !data || !len || len > txCapacity - txSize) return false;

    const size_t tail = (txHead + txSize) % txCapacity;
    const size_t first = min(len, txCapacity - tail);
    memcpy(txBuffer + tail, data, first);
    if (len > first) memcpy(txBuffer, data + first, len - first);
    txSize += len;
    socketManager->Send(this);
    return true;
}

size_t GSMSocket::PeekPacket(uint8_t *dest, size_t capacity) const
{
    const size_t length = min(capacity, txSize);
    const size_t first = min(length, txCapacity - txHead);
    memcpy(dest, txBuffer + txHead, first);
    if (length > first) memcpy(dest + first, txBuffer, length - first);
    return length;
}

void GSMSocket::ConsumePacket(size_t length)
{
    txHead = (txHead + length) % txCapacity;
    txSize -= length;
}

uint8_t GSMSocket::GetId()
{
    return socketId;
}
IPAddr GSMSocket::GetIp()
{
    return IPAddr(ip);
}
uint16_t GSMSocket::GetPort()
{
    return port;
}
GSM_SOCKET_STATE GSMSocket::GetState()
{
    return state;
}
uint32_t GSMSocket::GetKeepAliveMS()
{
    return keepAliveMS;
}

GSM_SOCKET_SSL GSMSocket::SSLType()
{
    return sslType;
}

bool GSMSocket::IsConnected() {
    return state == GSM_SOCKET_STATE_READY;
}

void GSMSocket::OnTimerComplete(Timer * timer)
{
    if (timer == &retryTimer && IsConnected()) {
        socketManager->Send(this);
    } else if (timer == &destroyTimer) {
        socketManager->DestroySocket(socketId);
    }
}

bool GSMSocket::IsInitialising() {
    return GetId() == GSM_SOCKET_ERROR_ID && GetState() == GSM_SOCKET_STATE_CREATING;
}
