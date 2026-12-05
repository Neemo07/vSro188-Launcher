#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Small Win32-backed file helpers shared by the config codec and the GUI.
// Paths are handled as std::filesystem::path so non-ASCII client folders work.

bool ReadAllBytes(const std::filesystem::path& path, std::vector<uint8_t>& out, std::string& error);
bool WriteAllBytes(const std::filesystem::path& path, std::span<const uint8_t> bytes, std::string& error);

// Copies the current file to <path>.bak before a write.  No-op when the target
// does not exist yet.
bool BackupFile(const std::filesystem::path& path, std::string& error);
std::filesystem::path BackupPath(const std::filesystem::path& path);

// Writes atomically, re-reads the result and restores <path>.bak when the
// verification read does not match.
bool SaveBytesVerified(const std::filesystem::path& path, std::span<const uint8_t> bytes, std::string& error);

bool RestoreFromBackup(const std::filesystem::path& path, std::string& error);
bool RestoreBytesFromBackup(const std::filesystem::path& path, std::vector<uint8_t>& out, std::string& error);

std::string PathToUtf8(const std::filesystem::path& path);
std::filesystem::path PathFromUtf8(const std::string& text);
std::string Utf8FromWide(std::wstring_view text);
std::wstring WideFromUtf8(std::string_view text);
std::string Win32ErrorMessage(unsigned long code);

// Directory holding the running executable.
std::filesystem::path ExecutableDirectory();

// Starts a GUI-subsystem process with no console: attach to the parent console
// when one exists so --dump and friends work from a shell or pipe.
void PrepareConsoleOutput();
bool StdoutUsable();
