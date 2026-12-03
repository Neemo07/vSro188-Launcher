#include "Pk2Rebuild.h"

#include "Pk2Archive.h"

#include "BlowFish.h"
#include "GFXFileManager/PK2Format.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string_view>
#include <vector>

namespace pk2tool {
namespace {

namespace fs = std::filesystem;

// PK2 derives the Blowfish key by XORing the ASCII password into this base.
// Same bytes as GFXFileManager_x64/src/CBlowFish.cpp kJoymaxBaseKey, verified
// from GFXFileManager.dll @ 0x83c70.  The launcher's own CBlowFish encrypts
// with the derived key; the GFX class cannot be linked here because it has the
// same class name and a different layout (ODR collision).
constexpr size_t kPk2MaxKeyLen = 56;
constexpr std::array<uint8_t, 10> kPk2BaseKey = {
    0x03, 0xF8, 0xE4, 0x44, 0x88, 0x99, 0x3F, 0x64, 0xFE, 0x35};

size_t DerivePk2Key(std::string_view password,
                    std::array<uint8_t, kPk2MaxKeyLen>& outKey) {
    outKey.fill(0);
    const size_t keyLen = std::min(password.size(), kPk2MaxKeyLen);
    for (size_t index = 0; index < keyLen; ++index) {
        const uint8_t base = index < kPk2BaseKey.size() ? kPk2BaseKey[index] : 0;
        outKey[index] = static_cast<uint8_t>(password[index]) ^ base;
    }
    return keyLen;
}

struct Node {
    std::string name;
    bool isDirectory{false};
    bool populated{false};
    uint32_t size{0};
    uint64_t createTime{0};
    uint64_t modifyTime{0};
    uint64_t dirOffset{0};
    uint64_t fileOffset{0};
    uint32_t dirBlockCount{0};
    Node* parent{nullptr};
    std::vector<std::unique_ptr<Node>> children;
};

uint64_t NowFileTime() {
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

uint64_t ToU64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

char LowerAscii(char ch) {
    return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}

bool EqualsIgnoreCase(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) return false;
    for (size_t i = 0; i < left.size(); ++i) {
        if (LowerAscii(left[i]) != LowerAscii(right[i])) return false;
    }
    return true;
}

bool ValidName(std::string_view name) {
    if (name.empty() || name.size() >= 89) return false;
    for (const unsigned char ch : name) {
        if (ch < 32 || ch == '\\' || ch == '/') return false;
    }
    return true;
}

Node* FindChild(Node& node, std::string_view name) {
    for (auto& child : node.children) {
        if (EqualsIgnoreCase(child->name, name)) return child.get();
    }
    return nullptr;
}

bool EnsureFolder(Node& node, std::string_view name) {
    Node* child = FindChild(node, name);
    if (child) return child->isDirectory;
    auto owned = std::make_unique<Node>();
    child = owned.get();
    child->name = std::string(name);
    child->isDirectory = true;
    child->parent = &node;
    node.children.push_back(std::move(owned));
    return true;
}

bool InsertEntry(Node& root, const ArchiveEntry& entry, std::string& error) {
    const bool isDirectory = entry.type == 1;
    size_t start = 0;
    Node* current = &root;

    while (start <= entry.path.size()) {
        const size_t separator = entry.path.find('\\', start);
        const std::string_view part(entry.path.data() + start,
                                    (separator == std::string::npos ? entry.path.size() : separator) - start);
        if (!ValidName(part)) {
            error = "invalid entry name: " + entry.path;
            return false;
        }

        const bool last = separator == std::string::npos;
        if (last) {
            Node* target = FindChild(*current, part);
            if (!target) {
                auto owned = std::make_unique<Node>();
                target = owned.get();
                target->name = std::string(part);
                target->parent = current;
                current->children.push_back(std::move(owned));
            }
            if (target->populated || (target->isDirectory && !isDirectory)) {
                error = "duplicate or conflicting entry: " + entry.path;
                return false;
            }
            target->isDirectory = isDirectory;
            target->populated = true;
            target->size = entry.size;
            target->createTime = ToU64(entry.creationTime);
            target->modifyTime = ToU64(entry.lastWriteTime);
            return true;
        }

        if (!EnsureFolder(*current, part)) {
            error = "file used as a folder: " + entry.path;
            return false;
        }
        current = FindChild(*current, part);
        start = separator + 1;
    }

    error = "empty entry path";
    return false;
}

void SortTree(Node& node) {
    std::sort(node.children.begin(), node.children.end(),
              [](const std::unique_ptr<Node>& left, const std::unique_ptr<Node>& right) {
                  if (left->isDirectory != right->isDirectory) return left->isDirectory;
                  const std::string leftName = left->name;
                  const std::string rightName = right->name;
                  return std::lexicographical_compare(
                      leftName.begin(), leftName.end(), rightName.begin(), rightName.end(),
                      [](char a, char b) { return LowerAscii(a) < LowerAscii(b); });
              });
    for (auto& child : node.children) {
        if (child->isDirectory) SortTree(*child);
    }
}

void ComputeLayout(Node& node) {
    node.dirBlockCount =
        static_cast<uint32_t>((node.children.size() + 2 + gfx::fm::kPK2EntriesPerBlock - 1) /
                              gfx::fm::kPK2EntriesPerBlock);
    for (auto& child : node.children) {
        if (child->isDirectory) ComputeLayout(*child);
    }
}

void CountTree(const Node& node, RebuildStats& stats) {
    for (const auto& child : node.children) {
        if (child->isDirectory) {
            ++stats.folders;
            CountTree(*child, stats);
        } else {
            ++stats.files;
        }
    }
}

uint64_t Tell(std::ofstream& out) {
    const std::streampos pos = out.tellp();
    return pos < 0 ? 0 : static_cast<uint64_t>(pos);
}

bool ReserveDirectories(std::ofstream& out, Node& node, std::string& error) {
    node.dirOffset = Tell(out);
    const std::array<char, sizeof(gfx::fm::SPK2Block)> blank{};
    for (uint32_t block = 0; block < node.dirBlockCount; ++block) {
        out.write(blank.data(), static_cast<std::streamsize>(blank.size()));
    }
    if (!out) {
        error = "could not reserve directory blocks";
        return false;
    }
    for (auto& child : node.children) {
        if (child->isDirectory && !ReserveDirectories(out, *child, error)) return false;
    }
    return true;
}

bool WritePayloads(std::ofstream& out, Node& node, const std::string& prefix,
                   Pk2Archive& source, RebuildStats& stats, std::string& error) {
    for (auto& child : node.children) {
        const std::string path = prefix.empty() ? child->name : prefix + "\\" + child->name;
        if (child->isDirectory) {
            if (!WritePayloads(out, *child, path, source, stats, error)) return false;
            continue;
        }

        child->fileOffset = Tell(out);
        uint64_t copied = 0;
        if (!source.CopyTo(path, out, copied, error)) return false;
        if (copied != child->size) {
            error = "size mismatch for " + path;
            return false;
        }
        stats.payloadBytes += copied;
    }
    return true;
}

gfx::fm::SPackObj MakeEntry(uint8_t type, const std::string& name, uint64_t position,
                            uint32_t size, uint64_t createTime, uint64_t modifyTime) {
    gfx::fm::SPackObj entry{};
    entry.type = type;
    std::snprintf(entry.name, sizeof(entry.name), "%s", name.c_str());
    entry.position = position;
    entry.size = size;
    entry.createTime = createTime;
    entry.modifyTime = modifyTime;
    return entry;
}

bool WriteDirectories(std::ofstream& out, Node& node, CBlowFish& blowfish, bool encrypt,
                      std::string& error) {
    std::vector<gfx::fm::SPackObj> entries;
    entries.reserve(node.children.size() + 2);
    entries.push_back(MakeEntry(1, ".", node.dirOffset, 0, node.createTime, node.modifyTime));
    const uint64_t parentOffset = node.parent ? node.parent->dirOffset : node.dirOffset;
    entries.push_back(MakeEntry(1, "..", parentOffset, 0, node.createTime, node.modifyTime));

    for (const auto& child : node.children) {
        entries.push_back(child->isDirectory
                              ? MakeEntry(1, child->name, child->dirOffset, 0,
                                          child->createTime, child->modifyTime)
                              : MakeEntry(2, child->name, child->fileOffset, child->size,
                                          child->createTime, child->modifyTime));
    }

    for (uint32_t blockIndex = 0; blockIndex < node.dirBlockCount; ++blockIndex) {
        gfx::fm::SPK2Block block{};
        for (uint32_t slot = 0; slot < gfx::fm::kPK2EntriesPerBlock; ++slot) {
            const size_t index = static_cast<size_t>(blockIndex) * gfx::fm::kPK2EntriesPerBlock + slot;
            if (index < entries.size()) block.entries[slot] = entries[index];
        }
        if (blockIndex + 1 < node.dirBlockCount) {
            block.entries[gfx::fm::kPK2EntriesPerBlock - 1].nextChain =
                node.dirOffset + (static_cast<uint64_t>(blockIndex) + 1) * sizeof(gfx::fm::SPK2Block);
        }

        out.seekp(static_cast<std::streamoff>(node.dirOffset +
                                              static_cast<uint64_t>(blockIndex) * sizeof(gfx::fm::SPK2Block)));
        if (encrypt) {
            std::array<uint8_t, sizeof(gfx::fm::SPK2Block)> encoded{};
            blowfish.Encode(reinterpret_cast<const uint8_t*>(&block), encoded.data(), encoded.size());
            out.write(reinterpret_cast<const char*>(encoded.data()),
                      static_cast<std::streamsize>(encoded.size()));
        } else {
            out.write(reinterpret_cast<const char*>(&block), sizeof(block));
        }
        if (!out) {
            error = "could not write directory block";
            return false;
        }
    }

    for (auto& child : node.children) {
        if (child->isDirectory && !WriteDirectories(out, *child, blowfish, encrypt, error)) {
            return false;
        }
    }
    return true;
}

bool SamePath(const fs::path& left, const fs::path& right) {
    std::error_code ec;
    if (fs::exists(left, ec) && fs::exists(right, ec)) {
        return fs::equivalent(left, right, ec);
    }
    return left.lexically_normal() == right.lexically_normal();
}

} // namespace

bool RebuildArchive(const fs::path& source, const fs::path& output, const std::string& password,
                    RebuildStats& stats, std::string& error) {
    stats = {};
    error.clear();

    if (source.empty() || output.empty()) {
        error = "source and output are required";
        return false;
    }
    if (SamePath(source, output)) {
        error = "output must differ from the source archive";
        return false;
    }
    if (!fs::is_regular_file(source)) {
        error = "source archive not found: " + source.string();
        return false;
    }

    Pk2Archive archive;
    if (!archive.Open(source, error)) return false;

    std::vector<ArchiveEntry> listed;
    if (!archive.List(listed, error)) return false;

    Node root;
    root.name.clear();
    root.isDirectory = true;
    root.createTime = NowFileTime();
    root.modifyTime = root.createTime;
    for (const auto& entry : listed) {
        if (!InsertEntry(root, entry, error)) return false;
    }
    SortTree(root);
    ComputeLayout(root);
    CountTree(root, stats);

    gfx::fm::SPK2Header header{};
    {
        std::ifstream input(source, std::ios::binary);
        input.read(reinterpret_cast<char*>(&header), sizeof(header));
        if (!input) {
            error = "could not read the source header";
            return false;
        }
    }
    if (std::memcmp(header.name, gfx::fm::kPK2Signature,
                    std::strlen(gfx::fm::kPK2Signature)) != 0 ||
        header.version != gfx::fm::kPK2Version) {
        error = "source has an unsupported PK2 header";
        return false;
    }

    const bool encrypt = header.encryption != 0;
    CBlowFish blowfish;
    if (encrypt) {
        std::array<uint8_t, kPk2MaxKeyLen> key{};
        const size_t keyLen = DerivePk2Key(password, key);
        if (keyLen == 0) {
            error = "an archive password is required";
            return false;
        }
        blowfish.Initialize(key.data(), keyLen);

        uint8_t expected[16]{};
        std::memcpy(expected, gfx::fm::kPK2ChecksumSeed, sizeof(expected));
        blowfish.Encode(expected, expected, sizeof(expected));
        if (std::memcmp(expected, header.verify, 3) != 0) {
            error = "invalid archive password";
            return false;
        }
    }

    fs::path temp = output;
    temp += ".tmp";
    {
        std::error_code ec;
        fs::remove(temp, ec);
    }
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "could not create " + temp.string();
        return false;
    }

    const auto fail = [&](std::string message) {
        out.close();
        std::error_code ec;
        fs::remove(temp, ec);
        error = std::move(message);
        return false;
    };

    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!out) return fail("could not write the header");
    if (!ReserveDirectories(out, root, error)) return fail(error);
    if (!WritePayloads(out, root, "", archive, stats, error)) return fail(error);
    if (!WriteDirectories(out, root, blowfish, encrypt, error)) return fail(error);

    out.flush();
    if (!out) return fail("could not flush the rebuilt archive");
    out.close();

    std::error_code ec;
    fs::remove(output, ec);
    fs::rename(temp, output, ec);
    if (ec) {
        fs::remove(temp, ec);
        error = "could not finalize " + output.string();
        return false;
    }

    stats.sourceBytes = fs::file_size(source, ec);
    stats.outputBytes = fs::file_size(output, ec);
    return true;
}

} // namespace pk2tool
