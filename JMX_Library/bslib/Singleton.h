#pragma once

// Native File: JMX_Library/bslib/Singleton.h
// RTTI Tags:
//   CSingletonT<CMapLoader>  (VA: 0x00EE6690)
//   CSingletonT<CFileSystem> (VA: 0x00EE6FE4)
//   CSingletonT<CSystem>     (VA: 0x00EE7040; instance registration pattern at VA: 0x004BFCD0)

template <typename T>
class CSingletonT {
public:
    CSingletonT() noexcept {
        ms_pSingleton = static_cast<T*>(this);
    }

    ~CSingletonT() noexcept {
        if (ms_pSingleton == static_cast<T*>(this)) {
            ms_pSingleton = nullptr;
        }
    }

    CSingletonT(const CSingletonT&)            = delete;
    CSingletonT& operator=(const CSingletonT&) = delete;

    [[nodiscard]] static T* GetSingleton() noexcept { return ms_pSingleton; }
    [[nodiscard]] static T& GetSingletonRef() noexcept { return *ms_pSingleton; }

protected:
    inline static T* ms_pSingleton{nullptr};
};
