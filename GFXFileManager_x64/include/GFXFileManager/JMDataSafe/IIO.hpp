#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

// Matches RTTI: _IIO, _IIOFile, _IIOMem (4-slot virtual interface)
struct _IIO {
    virtual ~_IIO() = default;
    virtual size_t Read(void* dst, size_t size) = 0;
    virtual size_t Write(const void* src, size_t size) = 0;
    virtual int64_t Seek(int64_t offset, int origin) = 0;
};

class _IIOFile : public _IIO {
public:
    explicit _IIOFile(FILE* fp = nullptr, bool owns = false) noexcept;
    ~_IIOFile() override;

    bool   Open(const char* path, const char* mode);
    void   Close() noexcept;
    size_t Read(void* dst, size_t size) override;
    size_t Write(const void* src, size_t size) override;
    int64_t Seek(int64_t offset, int origin) override;

private:
    FILE* m_fp{nullptr};
    bool  m_owns{false};
};

class _IIOMem : public _IIO {
public:
    _IIOMem() = default;
    explicit _IIOMem(std::vector<uint8_t> initialData);
    ~_IIOMem() override = default;

    size_t  Read(void* dst, size_t size) override;
    size_t  Write(const void* src, size_t size) override;
    int64_t Seek(int64_t offset, int origin) override;

    [[nodiscard]] const std::vector<uint8_t>& Data() const noexcept { return m_buffer; }
    [[nodiscard]] size_t Position() const noexcept { return m_pos; }

private:
    std::vector<uint8_t> m_buffer;
    size_t               m_pos{0};
};
