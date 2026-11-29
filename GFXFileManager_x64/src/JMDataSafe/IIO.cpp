#include "GFXFileManager/JMDataSafe/IIO.hpp"

#include <algorithm>
#include <cstring>

_IIOFile::_IIOFile(FILE* fp, bool owns) noexcept : m_fp(fp), m_owns(owns) {}

_IIOFile::~_IIOFile() {
    Close();
}

bool _IIOFile::Open(const char* path, const char* mode) {
    Close();
    if (!path || !mode) return false;
    m_fp = std::fopen(path, mode);
    m_owns = (m_fp != nullptr);
    return m_owns;
}

void _IIOFile::Close() noexcept {
    if (m_fp && m_owns) {
        std::fclose(m_fp);
    }
    m_fp = nullptr;
    m_owns = false;
}

size_t _IIOFile::Read(void* dst, size_t size) {
    if (!m_fp || !dst || size == 0) return 0;
    return std::fread(dst, 1, size, m_fp);
}

size_t _IIOFile::Write(const void* src, size_t size) {
    if (!m_fp || !src || size == 0) return 0;
    return std::fwrite(src, 1, size, m_fp);
}

int64_t _IIOFile::Seek(int64_t offset, int origin) {
    if (!m_fp) return -1;
#ifdef _WIN32
    if (_fseeki64(m_fp, offset, origin) != 0) return -1;
    return _ftelli64(m_fp);
#else
    if (fseeko(m_fp, static_cast<off_t>(offset), origin) != 0) return -1;
    return static_cast<int64_t>(ftello(m_fp));
#endif
}

_IIOMem::_IIOMem(std::vector<uint8_t> initialData) : m_buffer(std::move(initialData)), m_pos(0) {}

size_t _IIOMem::Read(void* dst, size_t size) {
    if (!dst || size == 0 || m_pos >= m_buffer.size()) return 0;
    const size_t avail = std::min(size, m_buffer.size() - m_pos);
    std::memcpy(dst, m_buffer.data() + m_pos, avail);
    m_pos += avail;
    return avail;
}

size_t _IIOMem::Write(const void* src, size_t size) {
    if (!src || size == 0) return 0;
    if (m_pos + size > m_buffer.size()) {
        m_buffer.resize(m_pos + size);
    }
    std::memcpy(m_buffer.data() + m_pos, src, size);
    m_pos += size;
    return size;
}

int64_t _IIOMem::Seek(int64_t offset, int origin) {
    int64_t next = 0;
    if (origin == SEEK_SET)      next = offset;
    else if (origin == SEEK_CUR) next = static_cast<int64_t>(m_pos) + offset;
    else if (origin == SEEK_END) next = static_cast<int64_t>(m_buffer.size()) + offset;
    else return -1;

    if (next < 0) next = 0;
    m_pos = static_cast<size_t>(next);
    return next;
}
