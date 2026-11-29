#pragma once

#include "GFXFileManager/JMDataSafe/IDataSafe.hpp"
#include "GFXFileManager/JMDataSafe/INetEngine.hpp"
#include "GFXFileManager/JMDataSafe/MsgStreamBuffer.hpp"

#include <mutex>
#include <string>

class CDataSafeBody : public IDataSafe {
public:
    CDataSafeBody();
    ~CDataSafeBody() override;

    bool        Initialize(IDataSafeCallBack* callback) override;
    void        Release() override;
    bool        Connect(const char* serverAddr, uint16_t port, const char* projectName) override;
    void        Disconnect() override;
    bool        IsConnected() const noexcept override;
    bool        SetWorkFolder(const char* projectName, const char* localPath) override;
    const char* GetWorkFolder() const noexcept override;
    bool        SyncFile(const char* remotePath) override;
    bool        VerifyConnection() override;

private:
    IDataSafeCallBack* m_callback{nullptr};
    INetEngine         m_net;
    std::string        m_projectName;
    std::string        m_workFolder;
    std::string        m_computerName;
    mutable std::mutex m_mutex;
};
