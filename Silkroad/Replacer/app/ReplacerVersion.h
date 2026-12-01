#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace replacer {

class IReplacerUi;

// Native sub_403980 writes a 1024-byte SV.T entry:
//   [u32 cipher length][Blowfish ciphertext][zero padding]
// The cipher is keyed with the first 8 bytes of "SILKROADVERSION".
inline constexpr std::size_t kVersionEntryBytes = 1024;

bool BuildClientVersionBlob(std::uint16_t version,
                            std::array<std::uint8_t, kVersionEntryBytes>& blob);

// Loads <clientDir>\GFXFileManager.dll, opens <clientDir>\Media.pk2 through
// GFXDllCreateObject(mode 1, version 0x1007) with password "169841", then
// rewrites SV.T. Returns false after showing the native message when the DLL or
// archive cannot be opened; a Create/Write failure is left to the caller's
// "Failed to write updated version." message, exactly like sub_403980.
bool WriteClientVersion(const std::string& clientDir, std::uint16_t version, IReplacerUi& ui);

// Writes a staged patch file into <clientDir>\<archiveName> under innerPath
// through GFXFileManager.dll (same mode/password as the SV.T writer). The
// archive is created when missing? No: the caller only selects an archive that
// already exists next to the client. Returns false after showing the archive
// message when the DLL, the archive or the entry cannot be written.
bool ImportFileIntoArchive(const std::string& clientDir, const std::string& archiveName,
                           const std::string& innerPath, const std::string& sourcePath,
                           IReplacerUi& ui);

} // namespace replacer
