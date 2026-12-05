#include "platform.h"
#include "Socket.h"
#include <process.h>

//const_char_pointer g_sInAddr;

static ::u32 __stdcall ThreadProc(void *lpParameter)
{
    CSocket *pSocket;

    pSocket = (CSocket *)lpParameter;
    pSocket->Run();

    return 0;
}

CSocket::CSocket(int nType)
{
    m_nType = nType;  //socket type
    m_Socket = INVALID_SOCKET;
    memset(&m_RemoteAddr, 0, sizeof(m_RemoteAddr));
    m_bActive = false;
    m_hThread = NULL;
}

CSocket::~CSocket()
{
    Close();
}

int CSocket::GetType(void)
{
    return m_nType;  //socket type
}

void CSocket::Open(SOCKET socket, ISocketListener *pListener, struct sockaddr_in *pRemoteAddr)
{
    ::u32 id;

    Close();

    m_Socket = socket;  //socket
    m_pListener = pListener;  //listener

    if (pRemoteAddr != NULL) {
        m_RemoteAddr = *pRemoteAddr;  //remote address
    }

    if (m_Socket != INVALID_SOCKET) {
        if (m_nType == SOCK_STREAM) {
            int nNoDelay = 1;
            setsockopt(m_Socket, IPPROTO_TCP, TCP_NODELAY, (const char *)&nNoDelay, sizeof(nNoDelay));
            int nBufSize = 1024 * 1024;
            setsockopt(m_Socket, SOL_SOCKET, SO_RCVBUF, (const char *)&nBufSize, sizeof(nBufSize));
            setsockopt(m_Socket, SOL_SOCKET, SO_SNDBUF, (const char *)&nBufSize, sizeof(nBufSize));
        }
        m_bActive = true;
        m_hThread = (HANDLE)_beginthreadex(NULL, 0, ThreadProc, this, 0, &id);  //begin thread
    }
}

void CSocket::Close(void)
{
    if (m_Socket != INVALID_SOCKET) {
        closesocket(m_Socket);
        m_Socket = INVALID_SOCKET;
    }

    if (m_hThread != NULL) {
        WaitForSingleObject(m_hThread, INFINITE);
        CloseHandle(m_hThread);
        m_hThread = NULL;
    }
}

static bool RecvAll(SOCKET sock, void * pBuffer, int nBytes)
{
    ::u8 * pOut = (::u8 *)pBuffer;
    int nRemaining = nBytes;

    while (nRemaining > 0) {
        int nRead = recv(sock, (::i8 *)pOut, nRemaining, 0);
        if (nRead <= 0) {
            return false;
        }
        pOut += nRead;
        nRemaining -= nRead;
    }

    return true;
}

static bool SendAll(SOCKET sock, const void * pBuffer, int nBytes)
{
    const ::u8 * pIn = (const ::u8 *)pBuffer;
    int nRemaining = nBytes;

    while (nRemaining > 0) {
        int nSent = send(sock, (const_char_pointer)pIn, nRemaining, 0);
        if (nSent <= 0) {
            return false;
        }
        pIn += nSent;
        nRemaining -= nSent;
    }

    return true;
}

void CSocket::Send(void)
{
    if (m_Socket == INVALID_SOCKET)
        return;

    if (m_nType == SOCK_STREAM) {
        SendAll(m_Socket, m_SocketStream.GetOutput(), (int)m_SocketStream.GetOutputSize());
    } else if (m_nType == SOCK_DGRAM) {
        sendto(m_Socket, (const_char_pointer )m_SocketStream.GetOutput(), m_SocketStream.GetOutputSize(), 0, (struct sockaddr *)&m_RemoteAddr, sizeof(struct sockaddr));
    }

    m_SocketStream.Reset();  //clear output buffer
}

bool CSocket::Active(void)
{
    return m_bActive;  //thread is active or not
}

::i8 *CSocket::GetRemoteAddress(void)
{
    return inet_ntoa(m_RemoteAddr.sin_addr);
}

int CSocket::GetRemotePort(void)
{
    return htons(m_RemoteAddr.sin_port);
}

IInputStream *CSocket::GetInputStream(void)
{
    return &m_SocketStream;
}

IOutputStream *CSocket::GetOutputStream(void)
{
    return &m_SocketStream;
}

void CSocket::Run(void)
{
    int nSize, nBytes;

    nSize = sizeof(m_RemoteAddr);

    for (;;) {
        if (m_nType == SOCK_STREAM) {
            // RFC 5531 Section 11: Record Marking Standard over TCP.
            // Reassemble one or more fragments into m_SocketStream's input buffer,
            // reserving the first 4 bytes for the synthesized record-marking header
            // expected by CRPCServer::Process.
            ::u8 * pBuf = m_SocketStream.GetInput();
            ::u32 nMaxBuf = m_SocketStream.GetBufferSize();
            ::u32 nTotalPayload = 0;
            bool bLastFragment = false;
            bool bOk = true;

            while (!bLastFragment) {
                ::u8 hdrBytes[4];
                if (!RecvAll(m_Socket, hdrBytes, 4)) {
                    bOk = false;
                    break;
                }

                ::u32 fragmentHeader =
                    ((::u32)hdrBytes[0] << 24) |
                    ((::u32)hdrBytes[1] << 16) |
                    ((::u32)hdrBytes[2] << 8) |
                    ((::u32)hdrBytes[3]);

                bLastFragment = (fragmentHeader & 0x80000000u) != 0;
                ::u32 nFragLen = fragmentHeader & 0x7FFFFFFFu;

                if (nFragLen > nMaxBuf - 4 - nTotalPayload) {
                    // Record exceeds buffer capacity; drop connection safely
                    bOk = false;
                    break;
                }

                if (nFragLen > 0) {
                    if (!RecvAll(m_Socket, pBuf + 4 + nTotalPayload, (int)nFragLen)) {
                        bOk = false;
                        break;
                    }
                    nTotalPayload += nFragLen;
                }
            }

            if (bOk && nTotalPayload > 0) {
                ::u32 synthHeader = 0x80000000u | nTotalPayload;
                pBuf[0] = (::u8)((synthHeader >> 24) & 0xFF);
                pBuf[1] = (::u8)((synthHeader >> 16) & 0xFF);
                pBuf[2] = (::u8)((synthHeader >> 8) & 0xFF);
                pBuf[3] = (::u8)(synthHeader & 0xFF);
                nBytes = (int)(4 + nTotalPayload);
            } else {
                nBytes = 0;
            }
        } else if (m_nType == SOCK_DGRAM) {
            nBytes = recvfrom(m_Socket, (::i8 *)m_SocketStream.GetInput(), m_SocketStream.GetBufferSize(), 0, (struct sockaddr *)&m_RemoteAddr, &nSize);
        } else {
            nBytes = 0;
        }


        if (nBytes > 0) {
            m_SocketStream.SetInputSize(nBytes);  //bytes received

            if (m_pListener != NULL) {
                m_pListener->SocketReceived(this);  //notify listener
            }
        } else {
            break;
        }
    }

    m_bActive = false;
}
