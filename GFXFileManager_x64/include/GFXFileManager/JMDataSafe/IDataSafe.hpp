#pragma once

#include <cstddef>
#include <cstdint>

class IDataSafeCallBack {
public:
    virtual ~IDataSafeCallBack() = default;
    virtual void OnDataSafeEvent(uint32_t eventCode, const void* payload, size_t size) = 0;
};

class IDataSafe {
public:
    virtual ~IDataSafe() = default;

    virtual bool Initialize(IDataSafeCallBack* callback) = 0;
    virtual void Release() = 0;
    virtual bool Connect(const char* serverAddr, uint16_t port, const char* projectName) = 0;
    virtual void Disconnect() = 0;
    virtual bool IsConnected() const noexcept = 0;
    virtual bool SetWorkFolder(const char* projectName, const char* localPath) = 0;
    virtual const char* GetWorkFolder() const noexcept = 0;
    virtual bool SyncFile(const char* remotePath) = 0;
    virtual bool VerifyConnection() = 0;
};
