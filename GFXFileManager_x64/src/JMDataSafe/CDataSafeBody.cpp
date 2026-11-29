#include "GFXFileManager/JMDataSafe/CDataSafeBody.hpp"

#include <cstdlib>
#include <cstring>

CDataSafeBody::CDataSafeBody() {
    if (const char* comp = std::getenv("COMPUTERNAME")) {
        m_computerName = comp;
    } else {
        m_computerName = "unknown";
    }
}

CDataSafeBody::~CDataSafeBody() {
    Release();
}

bool CDataSafeBody::Initialize(IDataSafeCallBack* callback) {
    std::scoped_lock lock(m_mutex);
    m_callback = callback;
    return m_net.Initialize();
}

void CDataSafeBody::Release() {
    std::scoped_lock lock(m_mutex);
    m_net.Shutdown();
    m_callback = nullptr;
}

bool CDataSafeBody::Connect(const char* serverAddr, uint16_t port, const char* projectName) {
    std::scoped_lock lock(m_mutex);
    if (projectName) {
        m_projectName = projectName;
    }
    return m_net.Connect(serverAddr, port);
}

void CDataSafeBody::Disconnect() {
    std::scoped_lock lock(m_mutex);
    m_net.Disconnect();
}

bool CDataSafeBody::IsConnected() const noexcept {
    return m_net.IsConnected();
}

bool CDataSafeBody::SetWorkFolder(const char* projectName, const char* localPath) {
    std::scoped_lock lock(m_mutex);
    if (projectName) m_projectName = projectName;
    if (localPath)   m_workFolder = localPath;
    return !m_workFolder.empty();
}

const char* CDataSafeBody::GetWorkFolder() const noexcept {
    return m_workFolder.c_str();
}

bool CDataSafeBody::SyncFile(const char* remotePath) {
    std::scoped_lock lock(m_mutex);
    if (!m_net.IsConnected() || !remotePath) return false;
    CMsgStreamBuffer msg(0x1001);
    msg.WriteString(m_projectName);
    msg.WriteString(remotePath);
    return m_net.Send(msg.Data(), msg.Size()) > 0;
}

bool CDataSafeBody::VerifyConnection() {
    std::scoped_lock lock(m_mutex);
    if (!m_net.IsConnected()) return false;
    CMsgStreamBuffer msg(0x0001);
    msg.WriteString("VERIFYMSG");
    return m_net.Send(msg.Data(), msg.Size()) > 0;
}
