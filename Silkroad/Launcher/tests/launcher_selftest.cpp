// Launcher self-test: verifies the SV.T version blob decodes with the same
// Blowfish schedule used by sub_446650 / sub_446BE0 and that the division
// channels collapse into gateway candidates like sub_438330.
#include "Managers.h"
#include "PatchResume.h"
#include "Dialogs.h"
#include "BSClientApp.h"

#include "AssetBytes.h"
#include "BlowFish.h"
#include "ClientProcess.h"
#include "ConfigModel.h"
#include "DIB.h"
#include "LauncherControls.h"
#include "FileSystem.h"
#include "FileTransMgr.h"
#include "LaunchFrame.h"
#include "Replacer.h"
#include "third_party/zlib-1.1.4/zlib.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <list>
#include <process.h>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> ReadAllBytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>());
}

int CheckPatchResume() {
    // DNINF.dat: u32 version, then byte 2 [u32 id][u32 size][byte packed]
    // [name][localPath][path][8-byte FILETIME] per file, byte 3 to close.
    launcher::SPatchResumeEntry first;
    first.fileId     = 7;
    first.sizeBytes  = 0x11223344;
    first.packedFlag = 1;
    first.fileName   = "sv.t";
    first.dirPath    = "Media";
    first.receivedTime.dwLowDateTime  = 0xAABBCCDDu;
    first.receivedTime.dwHighDateTime = 0x01020304u;

    launcher::SPatchResumeEntry second;
    second.fileId     = 9;
    second.sizeBytes  = 42;
    second.packedFlag = 0;
    second.fileName   = "option.txt";
    second.dirPath    = ".";
    second.receivedTime.dwLowDateTime  = 1;
    second.receivedTime.dwHighDateTime = 2;

    std::list<launcher::SPatchResumeEntry> written{first, second};
    std::vector<uint8_t> body;
    if (!launcher::BuildResumeRecord(3, written, body)) {
        std::printf("FAIL: BuildResumeRecord rejected two entries\n");
        return 1;
    }
    if (body.size() < 9 || body[0] != 3 || body[1] != 0 || body[2] != 0 || body[3] != 0) {
        std::printf("FAIL: the record does not start with the u32 version\n");
        return 2;
    }
    if (body.back() != launcher::kDownloadRecordEnd) {
        std::printf("FAIL: the record does not end with the end marker\n");
        return 3;
    }

    std::list<launcher::SPatchResumeEntry> readBack;
    if (!launcher::ParseResumeRecord(body.data(), body.size(), 3, readBack)) {
        std::printf("FAIL: ParseResumeRecord rejected a record it produced\n");
        return 4;
    }
    if (readBack.size() != 2) {
        std::printf("FAIL: expected two entries, got %zu\n", readBack.size());
        return 5;
    }
    auto it = readBack.begin();
    if (it->fileId != first.fileId || it->sizeBytes != first.sizeBytes ||
        it->packedFlag != first.packedFlag || it->fileName != first.fileName ||
        it->dirPath != first.dirPath ||
        it->receivedTime.dwLowDateTime != first.receivedTime.dwLowDateTime ||
        it->receivedTime.dwHighDateTime != first.receivedTime.dwHighDateTime) {
        std::printf("FAIL: the first entry did not survive the round trip\n");
        return 6;
    }
    ++it;
    if (it->fileId != second.fileId || it->packedFlag != 0 || it->fileName != second.fileName ||
        it->dirPath != ".") {
        std::printf("FAIL: the second entry did not survive the round trip\n");
        return 7;
    }

    // A record of another version must not be resumed.
    std::list<launcher::SPatchResumeEntry> foreign;
    if (launcher::ParseResumeRecord(body.data(), body.size(), 4, foreign) ||
        !foreign.empty()) {
        std::printf("FAIL: a foreign version was accepted\n");
        return 8;
    }
    // A truncated record is rejected as a whole. The reference's LoadInfo never
    // terminates on one (BUG(LD-109)).
    std::list<launcher::SPatchResumeEntry> truncated;
    if (launcher::ParseResumeRecord(body.data(), body.size() - 1, 3, truncated)) {
        std::printf("FAIL: a record without its end marker was accepted\n");
        return 9;
    }
    std::vector<uint8_t> cut(body.begin(), body.begin() + 8);
    if (launcher::ParseResumeRecord(cut.data(), cut.size(), 3, truncated)) {
        std::printf("FAIL: a record truncated inside the first entry was accepted\n");
        return 10;
    }
    // A string whose stored length runs past the buffer must not be copied.
    // Layout: 4 version, 1 type, 4 id, 4 size, 1 packed = 14, then the length.
    std::vector<uint8_t> lying = body;
    if (lying.size() < 18) {
        std::printf("FAIL: the record is too short to probe the string length\n");
        return 11;
    }
    lying[14] = 0xFF;
    lying[15] = 0xFF;
    if (launcher::ParseResumeRecord(lying.data(), lying.size(), 3, truncated)) {
        std::printf("FAIL: an over-long string length was accepted\n");
        return 11;
    }
    // An unknown record type rejects the file rather than being skipped.
    std::vector<uint8_t> badType = body;
    badType[4] = 9;
    if (launcher::ParseResumeRecord(badType.data(), badType.size(), 3, truncated)) {
        std::printf("FAIL: an unknown record type was accepted\n");
        return 12;
    }
    // Nothing to save means no file, so the builder refuses an empty list.
    std::vector<uint8_t> empty;
    if (launcher::BuildResumeRecord(3, {}, empty) || !empty.empty()) {
        std::printf("FAIL: an empty list produced a record\n");
        return 13;
    }

    // The decision that actually skips a download: a loose file whose write time
    // still equals the recorded one. Checked against a real file, because the
    // mtime comes from the filesystem and not from anything the record carries.
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "sro_resume_test";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root / "TempPath", ec);
    const std::filesystem::path staged = root / "TempPath" / "option.txt";
    {
        std::ofstream out(staged, std::ios::binary | std::ios::trunc);
        out << "payload";
    }
    launcher::SPatchResumeEntry staged_entry;
    staged_entry.fileId    = 11;
    staged_entry.fileName  = "option.txt";
    staged_entry.dirPath   = ".";
    FILETIME actual{};
    if (!launcher::ReceivedFileTime(root.string(), nullptr, staged_entry, actual)) {
        std::printf("FAIL: the staged file's write time was not read\n");
        std::filesystem::remove_all(root, ec);
        return 14;
    }
    staged_entry.receivedTime = actual;
    if (!launcher::ResumeEntryStillValid(root.string(), nullptr, staged_entry)) {
        std::printf("FAIL: a file with the recorded write time was not resumed\n");
        std::filesystem::remove_all(root, ec);
        return 15;
    }
    // One tick either way must invalidate it, or a stale file is reused. Both
    // halves are perturbed separately: a comparison that only checks one of them
    // would still pass a same-low / different-high record.
    launcher::SPatchResumeEntry changed = staged_entry;
    ++changed.receivedTime.dwLowDateTime;
    if (launcher::ResumeEntryStillValid(root.string(), nullptr, changed)) {
        std::printf("FAIL: a differing low write-time half was resumed\n");
        std::filesystem::remove_all(root, ec);
        return 16;
    }
    launcher::SPatchResumeEntry highOnly = staged_entry;
    ++highOnly.receivedTime.dwHighDateTime;
    if (launcher::ResumeEntryStillValid(root.string(), nullptr, highOnly)) {
        std::printf("FAIL: a differing high write-time half was resumed\n");
        std::filesystem::remove_all(root, ec);
        return 17;
    }
    // A file that is no longer on disk cannot be resumed.
    std::filesystem::remove(staged, ec);
    if (launcher::ResumeEntryStillValid(root.string(), nullptr, staged_entry)) {
        std::printf("FAIL: a missing file was resumed\n");
        std::filesystem::remove_all(root, ec);
        return 18;
    }
    std::filesystem::remove_all(root, ec);

    // A record must survive repeated interruptions: LoadInfo seeds m_mapFiles
    // from the record, so the files skipped by a resumed run are written back
    // alongside the ones it receives. Without that a second interruption loses
    // the first run's progress.
    const std::filesystem::path keep = std::filesystem::temp_directory_path() / "sro_resume_keep";
    std::filesystem::remove_all(keep, ec);
    std::filesystem::create_directories(keep / "TempPath", ec);
    const std::filesystem::path kept = keep / "TempPath" / "sv.t";
    {
        std::ofstream out(kept, std::ios::binary | std::ios::trunc);
        out << "resumed";
    }
    launcher::SPatchResumeEntry survivor;
    survivor.fileId   = 21;
    survivor.fileName = "sv.t";
    survivor.dirPath  = ".";
    FILETIME keptTime{};
    if (!launcher::ReceivedFileTime(keep.string(), nullptr, survivor, keptTime)) {
        std::printf("FAIL: the carried-over file's write time was not read\n");
        std::filesystem::remove_all(keep, ec);
        return 19;
    }
    survivor.receivedTime = keptTime;
    if (!launcher::SaveResumeRecord(keep.string(), 5, {survivor})) {
        std::printf("FAIL: the resumed entry could not be written back\n");
        std::filesystem::remove_all(keep, ec);
        return 20;
    }
    const std::list<launcher::SPatchResumeEntry> carried =
        launcher::LoadResumeRecord(keep.string(), 5);
    if (carried.size() != 1 || carried.front().fileId != survivor.fileId) {
        std::printf("FAIL: the resumed entry was lost on the second write\n");
        std::filesystem::remove_all(keep, ec);
        return 21;
    }
    if (!launcher::ResumeEntryStillValid(keep.string(), nullptr, carried.front())) {
        std::printf("FAIL: the carried-over entry no longer matches its file\n");
        std::filesystem::remove_all(keep, ec);
        return 22;
    }
    std::filesystem::remove_all(keep, ec);

    std::printf("patch resume ok (record round trip, version key, truncation, mtime match)\n");
    return 0;
}

int CheckPatchResumePlan() {
    // DownloadMgr.cpp:145-149: RemoveReceived drops the files the record vouches
    // for, then Start sums only what is left. Both halves are decided here, so a
    // resumed file must neither be requested again nor counted toward the disk
    // space the transfer needs.
    std::list<launcher::SPatchResumePlanInput> announced{{1, 100}, {2, 250}, {3, 400}};

    launcher::SPatchResumeEntry known;
    known.fileId = 2;

    std::list<launcher::SPatchResumeEntry> record{known};
    const launcher::SPatchResumePlan plan =
        launcher::PlanPatchResume(announced, record,
                                  [](const launcher::SPatchResumeEntry&) { return true; });
    if (plan.received.size() != 1 || plan.received.front().fileId != 2) {
        std::printf("FAIL: the recorded file was not marked as received\n");
        return 1;
    }
    if (plan.pendingBytes != 500) {
        std::printf("FAIL: the pending total must exclude the resumed file, got %llu\n",
                    static_cast<unsigned long long>(plan.pendingBytes));
        return 2;
    }

    // A record entry whose file no longer matches must be downloaded again.
    const launcher::SPatchResumePlan stale =
        launcher::PlanPatchResume(announced, record,
                                  [](const launcher::SPatchResumeEntry&) { return false; });
    if (!stale.received.empty() || stale.pendingBytes != 750) {
        std::printf("FAIL: a rejected record entry still reduced the pending total\n");
        return 3;
    }

    // An id in the record that the server no longer announces must not shrink
    // the total: only announced files can be resumed.
    launcher::SPatchResumeEntry ghost;
    ghost.fileId = 99;
    const launcher::SPatchResumePlan extra =
        launcher::PlanPatchResume(announced, {ghost},
                                  [](const launcher::SPatchResumeEntry&) { return true; });
    if (!extra.received.empty() || extra.pendingBytes != 750) {
        std::printf("FAIL: an entry outside the announced list was resumed\n");
        return 4;
    }

    // Nothing recorded: the whole list is pending, which is the normal path.
    const launcher::SPatchResumePlan fresh =
        launcher::PlanPatchResume(announced, {},
                                  [](const launcher::SPatchResumeEntry&) { return true; });
    if (!fresh.received.empty() || fresh.pendingBytes != 750) {
        std::printf("FAIL: an empty record must leave every file pending\n");
        return 5;
    }

    // Every file resumed must leave zero pending bytes, so the empty request
    // list the transfer then builds is reported as a finished patch.
    std::list<launcher::SPatchResumePlanInput> all{{7, 10}, {8, 20}};
    const launcher::SPatchResumePlan complete =
        launcher::PlanPatchResume(all, {{7, 0, 0, "", "", {}}, {8, 0, 0, "", "", {}}},
                                  [](const launcher::SPatchResumeEntry&) { return true; });
    if (complete.received.size() != 2 || complete.pendingBytes != 0) {
        std::printf("FAIL: a fully resumed list must leave nothing to download\n");
        return 6;
    }

    std::printf("patch resume plan ok (resume, stale, ghost, empty, complete)\n");
    return 0;
}

int CheckDiskSpace() {
    // DownloadMgr.cpp:148 in the reference refuses to start when the free space
    // does not cover the pending download. Its own CheckDiskSpace sums the files
    // already received (BUG(LD-106)), so a resume passes it trivially; this sums
    // the pending list instead.
    std::list<DownloadPatchFile*> pending;
    if (!launcher::DiskSpaceCoversPending(0, pending)) {
        std::printf("FAIL: an empty pending list must fit in zero free bytes\n");
        return 1;
    }

    DownloadPatchFile first{};
    first.sizeBytes = 100;
    DownloadPatchFile second{};
    second.sizeBytes = 400;
    pending.push_back(&first);
    pending.push_back(&second);
    pending.push_back(nullptr);  // the transfer loop skips null entries too

    if (!launcher::DiskSpaceCoversPending(500, pending)) {
        std::printf("FAIL: exactly enough free space must pass\n");
        return 2;
    }
    if (launcher::DiskSpaceCoversPending(499, pending)) {
        std::printf("FAIL: one byte short must fail\n");
        return 3;
    }

    // The pending list is what is left to download, so a file already received
    // no longer counts: dropping it must let a smaller amount of space pass.
    std::list<DownloadPatchFile*> receivedOnly;
    receivedOnly.push_back(&first);
    if (!launcher::DiskSpaceCoversPending(100, receivedOnly)) {
        std::printf("FAIL: the remaining file must fit in its own size\n");
        return 4;
    }
    if (launcher::DiskSpaceCoversPending(99, receivedOnly)) {
        std::printf("FAIL: the remaining file must not fit in less than its size\n");
        return 5;
    }

    // A failed volume query is reported as no space, matching CheckDiskSpace
    // returning FALSE when GetDiskFreeSpaceExA fails.
    uint64_t freeBytes = 1;
    if (launcher::QueryFreeBytes(std::string(), freeBytes) || freeBytes != 0) {
        std::printf("FAIL: an empty client root must not report free space\n");
        return 6;
    }
    const std::string here = std::filesystem::current_path().string();
    if (!launcher::QueryFreeBytes(here, freeBytes) || freeBytes == 0) {
        std::printf("FAIL: the working directory volume reported no free space\n");
        return 7;
    }

    std::printf("disk space ok (pending sum, boundary, volume query)\n");
    return 0;
}

int CheckGatewayCandidates() {
    SDivisionEntry entry;
    entry.name = "DIV01";
    entry.innerIp = "192.168.1.120";
    entry.outerIp = "203.0.113.7";

    const std::list<DivisionEntry> both = launcher::BuildGatewayCandidates(entry);
    if (both.size() != 2) {
        std::printf("FAIL: expected two gateway candidates, got %zu\n", both.size());
        return 1;
    }
    auto it = both.begin();
    if (it->locale != 0 || it->name != entry.name || it->gatewayIps.size() != 1 ||
        it->gatewayIps[0] != entry.innerIp) {
        std::printf("FAIL: inner channel candidate mismatch\n");
        return 2;
    }
    ++it;
    if (it->locale != 1 || it->gatewayIps.size() != 1 || it->gatewayIps[0] != entry.outerIp) {
        std::printf("FAIL: outer channel candidate mismatch\n");
        return 3;
    }

    SDivisionEntry innerOnly;
    innerOnly.name = "DIV02";
    innerOnly.innerIp = "10.0.0.5";
    const std::list<DivisionEntry> single = launcher::BuildGatewayCandidates(innerOnly);
    if (single.size() != 1 || single.front().locale != 0) {
        std::printf("FAIL: single channel candidate mismatch\n");
        return 4;
    }

    if (!launcher::BuildGatewayCandidates(SDivisionEntry{}).empty()) {
        std::printf("FAIL: division without addresses produced candidates\n");
        return 5;
    }
    return 0;
}

// sub_44BEE0 formats every headline caption as "%d.%d %s" from the article
// month/day and title; the buffer is bounded against oversized titles.
int CheckArticleCaptions() {
    struct Case {
        uint16_t month;
        uint16_t day;
        const char* title;
        const char* expected;
    };
    const Case cases[] = {
        {11, 29, "Test 4", "11.29 Test 4"},
        {0, 0, "", "0.0 "},
        {12, 31, "Notice", "12.31 Notice"},
    };
    for (const Case& item : cases) {
        const std::string caption = launcher::FormatArticleCaption(item.month, item.day, item.title);
        if (caption != item.expected) {
            std::printf("FAIL: caption %u.%u '%s' formatted as '%s'\n", item.month, item.day,
                        item.title, caption.c_str());
            return 1;
        }
    }
    const std::string longTitle(1500, 'x');
    if (launcher::FormatArticleCaption(1, 2, longTitle).size() > 1023) {
        std::printf("FAIL: long article title was not bounded\n");
        return 2;
    }
    return 0;
}

// 0xA104 wire format captured from the gateway: u8 count, then per entry
// [u16 title][u16 body][6 x u16 timestamp][u32].
int CheckArticleParser() {
    std::vector<uint8_t> payload;
    auto pushU16 = [&payload](uint16_t value) {
        payload.push_back(static_cast<uint8_t>(value & 0xFF));
        payload.push_back(static_cast<uint8_t>(value >> 8));
    };
    auto pushU32 = [&payload](uint32_t value) {
        for (int i = 0; i < 4; ++i) {
            payload.push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFF));
        }
    };
    auto pushString = [&](const std::string& value) {
        pushU16(static_cast<uint16_t>(value.size()));
        payload.insert(payload.end(), value.begin(), value.end());
    };

    payload.push_back(2);
    pushString("Test 4");
    pushString("body\r\n");
    for (uint16_t part : std::array<uint16_t, 6>{2026, 11, 29, 17, 15, 3}) {
        pushU16(part);
    }
    pushU32(0x11223344u);
    pushString("Test 3");
    pushString("");
    for (uint16_t part : std::array<uint16_t, 6>{2026, 11, 28, 9, 5, 1}) {
        pushU16(part);
    }
    pushU32(0u);

    std::vector<ArticleEntry> articles;
    if (!ParseArticleList(payload.data(), payload.size(), articles) || articles.size() != 2) {
        std::printf("FAIL: article list did not parse\n");
        return 1;
    }
    const ArticleEntry& first = articles[0];
    if (first.title != "Test 4" || first.body != "body\r\n" || first.year != 2026 ||
        first.month != 11 || first.day != 29 || first.hour != 17 || first.minute != 15 ||
        first.second != 3 || first.checksum != 0x11223344u) {
        std::printf("FAIL: first article fields mismatch\n");
        return 2;
    }
    if (articles[1].title != "Test 3" || !articles[1].body.empty() || articles[1].month != 11 ||
        articles[1].day != 28 || articles[1].checksum != 0) {
        std::printf("FAIL: second article fields mismatch\n");
        return 3;
    }
    std::vector<ArticleEntry> truncated;
    if (ParseArticleList(payload.data(), payload.size() - 3, truncated) || !truncated.empty()) {
        std::printf("FAIL: truncated article list accepted\n");
        return 4;
    }
    return 0;
}

// A 4x2 PNG with a straight-alpha test pattern: opaque red, 50% green,
// transparent blue and 25% white on the first row; opaque blue, 50% red,
// opaque white and transparent white on the second. WIC has to hand it back as
// premultiplied BGRA before AlphaBlend can composite it.
constexpr uint8_t kAlphaPng[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
    0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x02,
    0x08, 0x06, 0x00, 0x00, 0x00, 0x7F, 0xA8, 0x7D, 0x63, 0x00, 0x00, 0x00,
    0x01, 0x73, 0x52, 0x47, 0x42, 0x00, 0xAE, 0xCE, 0x1C, 0xE9, 0x00, 0x00,
    0x00, 0x04, 0x67, 0x41, 0x4D, 0x41, 0x00, 0x00, 0xB1, 0x8F, 0x0B, 0xFC,
    0x61, 0x05, 0x00, 0x00, 0x00, 0x09, 0x70, 0x48, 0x59, 0x73, 0x00, 0x00,
    0x0E, 0xC3, 0x00, 0x00, 0x0E, 0xC3, 0x01, 0xC7, 0x6F, 0xA8, 0x64, 0x00,
    0x00, 0x00, 0x20, 0x49, 0x44, 0x41, 0x54, 0x18, 0x57, 0x63, 0xF8, 0xCF,
    0x00, 0x44, 0xFF, 0x19, 0x1A, 0xC0, 0xD4, 0xFF, 0xFF, 0x0E, 0x0C, 0x40,
    0xC6, 0x7F, 0xA0, 0x60, 0x03, 0x90, 0x04, 0x82, 0xFF, 0x0C, 0x00, 0x0D,
    0x39, 0x12, 0x30, 0x44, 0xC5, 0x12, 0x69, 0x00, 0x00, 0x00, 0x00, 0x49,
    0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

int CheckPngBitmap() {
    CDIB image;
    if (!image.LoadFromMemory(kAlphaPng, sizeof(kAlphaPng))) {
        std::printf("FAIL: WIC rejected the PNG fixture\n");
        return 1;
    }
    if (image.Width() != 4 || image.Height() != 2 || image.BitsPerPixel() != 32 ||
        !image.HasAlpha() || image.Pixels().size() != 4u * 2u * 4u) {
        std::printf("FAIL: decoded PNG geometry %dx%d %dbpp alpha=%d pixels=%zu\n",
                    image.Width(), image.Height(), image.BitsPerPixel(),
                    image.HasAlpha() ? 1 : 0, image.Pixels().size());
        return 2;
    }

    // Premultiplied BGRA: B, G, R, A.
    const auto bgra = [](const CDIB& dib, size_t pixel, size_t part) {
        return std::to_integer<int>(dib.Pixels()[pixel * 4 + part]);
    };
    if (bgra(image, 0, 2) != 255 || bgra(image, 0, 3) != 255) {
        std::printf("FAIL: opaque red decoded as B=%d G=%d R=%d A=%d\n", bgra(image, 0, 0),
                    bgra(image, 0, 1), bgra(image, 0, 2), bgra(image, 0, 3));
        return 3;
    }
    if (bgra(image, 1, 3) != 128 || bgra(image, 1, 1) < 126 || bgra(image, 1, 1) > 129) {
        std::printf("FAIL: 50%% green decoded as B=%d G=%d A=%d\n", bgra(image, 1, 0),
                    bgra(image, 1, 1), bgra(image, 1, 3));
        return 4;
    }
    if (bgra(image, 2, 0) != 0 || bgra(image, 2, 1) != 0 || bgra(image, 2, 2) != 0 ||
        bgra(image, 2, 3) != 0) {
        std::printf("FAIL: transparent blue is not fully zeroed\n");
        return 5;
    }
    if (bgra(image, 3, 3) != 64 || bgra(image, 3, 1) < 62 || bgra(image, 3, 1) > 65) {
        std::printf("FAIL: 25%% white decoded as B=%d G=%d A=%d\n", bgra(image, 3, 0),
                    bgra(image, 3, 1), bgra(image, 3, 3));
        return 6;
    }
    if (bgra(image, 4, 0) != 255 || bgra(image, 4, 3) != 255) {
        std::printf("FAIL: opaque blue decoded as B=%d G=%d R=%d A=%d\n", bgra(image, 4, 0),
                    bgra(image, 4, 1), bgra(image, 4, 2), bgra(image, 4, 3));
        return 7;
    }
    if (bgra(image, 5, 3) != 128 || bgra(image, 5, 2) < 126 || bgra(image, 5, 2) > 129) {
        std::printf("FAIL: 50%% red decoded as R=%d A=%d\n", bgra(image, 5, 2), bgra(image, 5, 3));
        return 8;
    }
    if (bgra(image, 6, 3) != 255 || bgra(image, 6, 1) != 255 || bgra(image, 6, 2) != 255) {
        std::printf("FAIL: opaque white decoded as %d/%d/%d/%d\n", bgra(image, 6, 0),
                    bgra(image, 6, 1), bgra(image, 6, 2), bgra(image, 6, 3));
        return 9;
    }
    if (bgra(image, 7, 3) != 0) {
        std::printf("FAIL: transparent white kept alpha %d\n", bgra(image, 7, 3));
        return 10;
    }

    // Frame 1 is columns 2..3 of the strip: transparent, 25% white / white,
    // transparent. A GDI BitBlt slice would have lost exactly these alphas.
    CDIB frame;
    if (!frame.LoadFrameFromMemory(kAlphaPng, sizeof(kAlphaPng), 1, 2) ||
        frame.Width() != 2 || frame.Height() != 2 || !frame.HasAlpha()) {
        std::printf("FAIL: PNG frame slice did not produce a 2x2 alpha image\n");
        return 11;
    }
    if (bgra(frame, 0, 3) != 0 || bgra(frame, 1, 3) != 64 || bgra(frame, 2, 3) != 255 ||
        bgra(frame, 3, 3) != 0) {
        std::printf("FAIL: frame alphas %d/%d/%d/%d\n", bgra(frame, 0, 3), bgra(frame, 1, 3),
                    bgra(frame, 2, 3), bgra(frame, 3, 3));
        return 12;
    }

    CDIB crop;
    if (!crop.LoadFromMemory(kAlphaPng, sizeof(kAlphaPng)) || !crop.Crop(1, 0, 2, 2) ||
        crop.Width() != 2 || crop.Height() != 2 || !crop.HasAlpha()) {
        std::printf("FAIL: PNG crop did not produce a 2x2 alpha image\n");
        return 13;
    }
    if (bgra(crop, 0, 3) != 128 || bgra(crop, 1, 3) != 0 || bgra(crop, 2, 3) != 128 ||
        bgra(crop, 3, 3) != 255) {
        std::printf("FAIL: crop alphas %d/%d/%d/%d\n", bgra(crop, 0, 3), bgra(crop, 1, 3),
                    bgra(crop, 2, 3), bgra(crop, 3, 3));
        return 14;
    }

    // Composite the first 2x2 frame over opaque blue. The half-alpha pixels
    // must blend towards blue instead of punching opaque green/red holes.
    BITMAPINFO targetInfo{};
    targetInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    targetInfo.bmiHeader.biWidth = 2;
    targetInfo.bmiHeader.biHeight = -2;
    targetInfo.bmiHeader.biPlanes = 1;
    targetInfo.bmiHeader.biBitCount = 32;
    targetInfo.bmiHeader.biCompression = BI_RGB;
    void* targetBits = nullptr;
    HBITMAP target = ::CreateDIBSection(nullptr, &targetInfo, DIB_RGB_COLORS, &targetBits,
                                        nullptr, 0);
    if (!target || !targetBits) {
        if (target) {
            ::DeleteObject(target);
        }
        std::printf("FAIL: cannot create the blend target\n");
        return 15;
    }
    auto* targetPixels = static_cast<uint32_t*>(targetBits);
    for (int pixel = 0; pixel < 4; ++pixel) {
        targetPixels[pixel] = 0xFF0000FFu; // opaque blue, BGRA
    }

    CDIB overlay;
    if (!overlay.LoadFrameFromMemory(kAlphaPng, sizeof(kAlphaPng), 0, 2)) {
        ::DeleteObject(target);
        std::printf("FAIL: cannot slice the blend overlay\n");
        return 16;
    }
    HDC screen = ::GetDC(nullptr);
    HDC mem = ::CreateCompatibleDC(screen);
    if (screen) {
        ::ReleaseDC(nullptr, screen);
    }
    HGDIOBJ oldTarget = mem ? ::SelectObject(mem, target) : nullptr;
    const bool drawn = mem != nullptr && oldTarget != nullptr &&
                       overlay.DrawPart(mem, 0, 0, 2, 2, 0, 0, 2, 2);
    const COLORREF red = drawn ? ::GetPixel(mem, 0, 0) : CLR_INVALID;
    const COLORREF green = drawn ? ::GetPixel(mem, 1, 0) : CLR_INVALID;
    const COLORREF blue = drawn ? ::GetPixel(mem, 0, 1) : CLR_INVALID;
    const COLORREF halfRed = drawn ? ::GetPixel(mem, 1, 1) : CLR_INVALID;
    if (mem) {
        if (oldTarget) {
            ::SelectObject(mem, oldTarget);
        }
        ::DeleteDC(mem);
    }
    ::DeleteObject(target);
    if (!drawn) {
        std::printf("FAIL: AlphaBlend rejected the PNG overlay\n");
        return 17;
    }
    if (red != RGB(255, 0, 0) || blue != RGB(0, 0, 255)) {
        std::printf("FAIL: opaque blend pixels %06lX/%06lX\n",
                    static_cast<unsigned long>(red), static_cast<unsigned long>(blue));
        return 18;
    }
    const auto withinTwo = [](int value, int expected) {
        return value >= expected - 2 && value <= expected + 2;
    };
    if (!withinTwo(static_cast<int>(GetGValue(green)), 128) ||
        !withinTwo(static_cast<int>(GetBValue(green)), 127) || GetRValue(green) != 0) {
        std::printf("FAIL: 50%% green over blue is %06lX\n",
                    static_cast<unsigned long>(green));
        return 19;
    }
    if (!withinTwo(static_cast<int>(GetRValue(halfRed)), 128) ||
        !withinTwo(static_cast<int>(GetBValue(halfRed)), 127) || GetGValue(halfRed) != 0) {
        std::printf("FAIL: 50%% red over blue is %06lX\n",
                    static_cast<unsigned long>(halfRed));
        return 20;
    }
    return 0;
}


// A minimal opaque 1x1 24bpp BMP: the native Launcher\<name> fallback.
constexpr uint8_t kOpaqueBmp[] = {
    0x42, 0x4D, 0x3A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x36, 0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x18, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x10, 0x20, 0x30, 0x00,
};

// LauncherConfig.cpp:89 in the reference: `Key = "Value"` lines, English in
// Language, the TestIn game type in GameType and a Country that differs from the
// reference's zero start (Korea), so the parser has to actually run to set it.
constexpr char kServiceType[] =
    "Language = \"English\"\r\n"
    "Country = \"Vietnam\"\r\n"
    "GameType = \"Silkroad_TestIn\"\r\n";

// Seeds a throwaway archive with an archived PNG skin and a BMP fallback, then
// checks the resolution order: loose <root>\Launcher\<stem>.png, archived
// Launcher\<stem>.png, then the native Launcher\<name> entry.
int CheckAssetResolution() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "sro_asset_resolution_selftest";
    if (ec) {
        std::printf("FAIL: temp directory unavailable (%s)\n", ec.message().c_str());
        return 1;
    }
    fs::remove_all(root, ec);
    fs::create_directories(root / "Launcher", ec);
    if (ec) {
        std::printf("FAIL: cannot create %s (%s)\n", root.string().c_str(), ec.message().c_str());
        return 2;
    }
    const auto fail = [&root, &ec](int code, const char* message) {
        std::printf("FAIL: %s\n", message);
        fs::remove_all(root, ec);
        return code;
    };
    const auto matches = [](const std::vector<std::byte>& data, const void* expected,
                             size_t size) {
        return data.size() == size && std::memcmp(data.data(), expected, size) == 0;
    };

    IFileManager* writer = nullptr;
    if (GFXDllCreateObject(1, &writer, gfx::fm::kDllVersion) != 0 || writer == nullptr) {
        return fail(3, "cannot create a pk2 manager");
    }
    const auto writeEntry = [writer](const char* name, const void* data, size_t size) {
        const int32_t handle = writer->Create(name, 1u);
        if (handle < 0) {
            return false;
        }
        uint32_t written = 0;
        const bool ok = writer->Write(handle, data, static_cast<uint32_t>(size), &written) == 1 &&
                        written == static_cast<uint32_t>(size);
        writer->Close(handle);
        return ok;
    };
    bool seeded = writer->CreateContainer((root / "Media.pk2").string().c_str(), "169841", 1) != 0;
    seeded = seeded && writeEntry("Launcher\\start.png", kAlphaPng, sizeof(kAlphaPng));
    seeded = seeded && writeEntry("Launcher\\start.dat", kOpaqueBmp, sizeof(kOpaqueBmp));
    seeded = seeded && writeEntry("Launcher\\only.dat", kOpaqueBmp, sizeof(kOpaqueBmp));
    writer->CloseContainer();
    GFXDllReleaseObject(writer);
    if (!seeded) {
        return fail(4, "cannot seed the throwaway archive");
    }

    IFileManager* reader = nullptr;
    if (GFXDllCreateObject(1, &reader, gfx::fm::kDllVersion) != 0 || reader == nullptr ||
        reader->OpenContainer((root / "Media.pk2").string().c_str(), "169841", 0) == 0) {
        if (reader != nullptr) {
            GFXDllReleaseObject(reader);
        }
        return fail(5, "cannot reopen the seeded archive");
    }

    std::vector<std::byte> out;
    if (!launcher::ReadAssetBytes(root.string(), reader, "start.dat", out) ||
        !matches(out, kAlphaPng, sizeof(kAlphaPng))) {
        GFXDllReleaseObject(reader);
        return fail(6, "archived start.png did not win over start.dat");
    }

    // A loose skin beside the launcher must beat both archive entries. The
    // trailing byte keeps it distinguishable from the archived PNG.
    std::vector<std::byte> localPng(sizeof(kAlphaPng));
    std::memcpy(localPng.data(), kAlphaPng, sizeof(kAlphaPng));
    localPng.push_back(std::byte{0x5A});
    {
        std::ofstream loose(root / "Launcher" / "start.png", std::ios::binary);
        loose.write(reinterpret_cast<const char*>(localPng.data()),
                    static_cast<std::streamsize>(localPng.size()));
    }
    if (!launcher::ReadAssetBytes(root.string(), reader, "start.dat", out) ||
        !matches(out, localPng.data(), localPng.size())) {
        GFXDllReleaseObject(reader);
        return fail(7, "loose Launcher\\start.png did not win over the archive");
    }
    fs::remove(root / "Launcher" / "start.png", ec);

    if (!launcher::ReadAssetBytes(root.string(), reader, "only.dat", out) ||
        !matches(out, kOpaqueBmp, sizeof(kOpaqueBmp))) {
        GFXDllReleaseObject(reader);
        return fail(8, "native Launcher\\only.dat fallback did not resolve");
    }
    if (launcher::ReadAssetBytes(root.string(), reader, "missing.dat", out)) {
        GFXDllReleaseObject(reader);
        return fail(9, "missing asset resolved to bytes");
    }

    GFXDllReleaseObject(reader);
    fs::remove_all(root, ec);
    return 0;
}


// Exposes the protected backdrop painter to the test.
class CBackdropProbe : public CImageBackdrop {
public:
    using CImageBackdrop::PaintBackdrop;
};

// A child window DC keeps the control's previous frame. PaintBackdrop must
// black the target area and composite the parent slice over it, otherwise a
// translucent PNG ghosts the old text and plates.
int CheckBackdropComposition() {
    CDIB backdrop;
    if (!backdrop.LoadFromMemory(kAlphaPng, sizeof(kAlphaPng))) {
        std::printf("FAIL: backdrop fixture did not decode\n");
        return 1;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 4;
    info.bmiHeader.biHeight = -2;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP target = ::CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!target || !bits) {
        if (target) {
            ::DeleteObject(target);
        }
        std::printf("FAIL: cannot create the backdrop target\n");
        return 2;
    }
    auto* pixels = static_cast<uint32_t*>(bits);
    for (int pixel = 0; pixel < 8; ++pixel) {
        pixels[pixel] = 0xFF0000FFu; // stale opaque blue frame
    }

    HDC mem = ::CreateCompatibleDC(nullptr);
    HGDIOBJ old = mem ? ::SelectObject(mem, target) : nullptr;
    CBackdropProbe probe;
    probe.SetBackdrop(&backdrop, CPoint(0, 0));
    CDC dc;
    if (mem != nullptr) {
        dc.Attach(mem);
    }
    const bool painted = mem != nullptr && old != nullptr &&
                         probe.PaintBackdrop(dc, CRect(0, 0, 4, 2));
    dc.Detach();
    const COLORREF red = painted ? ::GetPixel(mem, 0, 0) : CLR_INVALID;
    const COLORREF halfGreen = painted ? ::GetPixel(mem, 1, 0) : CLR_INVALID;
    const COLORREF transparent = painted ? ::GetPixel(mem, 2, 0) : CLR_INVALID;
    const COLORREF quarterWhite = painted ? ::GetPixel(mem, 3, 0) : CLR_INVALID;
    const COLORREF blue = painted ? ::GetPixel(mem, 0, 1) : CLR_INVALID;
    if (mem) {
        if (old) {
            ::SelectObject(mem, old);
        }
        ::DeleteDC(mem);
    }
    ::DeleteObject(target);
    if (!painted) {
        std::printf("FAIL: PaintBackdrop rejected the fixture\n");
        return 3;
    }
    if (red != RGB(255, 0, 0) || blue != RGB(0, 0, 255)) {
        std::printf("FAIL: opaque backdrop pixels %06lX/%06lX\n",
                    static_cast<unsigned long>(red), static_cast<unsigned long>(blue));
        return 4;
    }
    // The transparent pixel must expose the black base, not the stale blue.
    if (transparent != RGB(0, 0, 0)) {
        std::printf("FAIL: transparent pixel kept %06lX\n",
                    static_cast<unsigned long>(transparent));
        return 5;
    }
    const auto withinTwo = [](int value, int expected) {
        return value >= expected - 2 && value <= expected + 2;
    };
    if (!withinTwo(static_cast<int>(GetGValue(halfGreen)), 128) ||
        GetRValue(halfGreen) != 0 || GetBValue(halfGreen) != 0) {
        std::printf("FAIL: half green over black is %06lX\n",
                    static_cast<unsigned long>(halfGreen));
        return 6;
    }
    if (!withinTwo(static_cast<int>(GetRValue(quarterWhite)), 64) ||
        !withinTwo(static_cast<int>(GetGValue(quarterWhite)), 64) ||
        !withinTwo(static_cast<int>(GetBValue(quarterWhite)), 64)) {
        std::printf("FAIL: quarter white over black is %06lX\n",
                    static_cast<unsigned long>(quarterWhite));
        return 7;
    }
    return 0;
}


int CheckPk2Import(const std::filesystem::path& root) {
    namespace fs = std::filesystem;
    const fs::path archive = root / "Media.pk2";
    const std::string archivePath = archive.string();

    IFileManager* writer = nullptr;
    if (GFXDllCreateObject(1, &writer, gfx::fm::kDllVersion) != 0 || writer == nullptr) {
        std::printf("FAIL: cannot create a pk2 manager\n");
        return 20;
    }
    bool seeded = writer->CreateContainer(archivePath.c_str(), "169841", 1) != 0;
    for (int index = 0; seeded && index < 19; ++index) {
        char name[32]{};
        std::snprintf(name, sizeof(name), "fill%02d.dat", index);
        const int32_t handle = writer->Create(name, 1u);
        if (handle < 0) {
            seeded = false;
            break;
        }
        const char byte = static_cast<char>(index);
        uint32_t written = 0;
        writer->Write(handle, &byte, 1u, &written);
        writer->Close(handle);
    }
    writer->CloseContainer();
    GFXDllReleaseObject(writer);
    if (!seeded) {
        std::printf("FAIL: cannot seed Media.pk2 with a full root block\n");
        return 21;
    }

    char savedCwd[MAX_PATH]{};
    GetCurrentDirectoryA(MAX_PATH, savedCwd);
    CPackerFM packer;
    if (!packer.MountRoot(root.string())) {
        SetCurrentDirectoryA(savedCwd);
        std::printf("FAIL: cannot mount the seeded client root\n");
        return 22;
    }
    const std::string payload = "root-level payload";
    CFileMem stream;
    bool imported = false;
    if (stream.PrepareOpen("extra.dat", payload.size(), 1) == 0 &&
        stream.GetBackingPointer() != nullptr) {
        std::memcpy(stream.GetBackingPointer(), payload.data(), payload.size());
        imported = packer.ImportCompletedFile(&stream, "Media\\extra.dat");
    }
    stream.Close();
    packer.CloseAll();
    SetCurrentDirectoryA(savedCwd);
    if (!imported) {
        std::printf("FAIL: ImportCompletedFile rejected the root-level pk2 record\n");
        return 23;
    }

    IFileManager* reader = nullptr;
    if (GFXDllCreateObject(1, &reader, gfx::fm::kDllVersion) != 0 || reader == nullptr) {
        std::printf("FAIL: cannot reopen the imported archive\n");
        return 24;
    }
    bool readBack = reader->OpenContainer(archivePath.c_str(), "169841", 0) != 0;
    std::string restored;
    if (readBack) {
        const int32_t handle = reader->Open("extra.dat", 0u, 0u);
        readBack = handle >= 0;
        if (handle >= 0) {
            std::array<char, 64> buffer{};
            uint32_t got = 0;
            readBack = reader->Read(handle, buffer.data(), static_cast<uint32_t>(buffer.size()), &got) != 0;
            if (readBack) {
                restored.assign(buffer.data(), got);
            }
            reader->Close(handle);
        }
    }
    reader->CloseContainer();
    GFXDllReleaseObject(reader);
    if (!readBack || restored != payload) {
        std::printf("FAIL: the full-root pk2 record did not survive the import\n");
        return 25;
    }
    std::printf("pk2 root import ok (%zu bytes into a full folder block)\n", payload.size());
    return 0;
}

// The patch transfer path: a completed download lands in the client root as the
// requested file, and a zlib-packed payload is expanded before import. The
// gateway only requests files when _ModuleVersionFile has rows, so this keeps
// the import leg covered without a live patch server.
int CheckFileTransferImport() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "sro_transfer_selftest";
    if (ec) {
        std::printf("FAIL: temp directory unavailable (%s)\n", ec.message().c_str());
        return 1;
    }
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    if (ec) {
        std::printf("FAIL: cannot create %s (%s)\n", root.string().c_str(), ec.message().c_str());
        return 2;
    }

    std::string payload(4096, '\0');
    for (size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<char>('A' + (i % 26));
    }

    char savedCwd[MAX_PATH]{};
    GetCurrentDirectoryA(MAX_PATH, savedCwd);

    CPackerFM packer;
    bool mounted = packer.MountRoot(root.string());
    if (!mounted) {
        SetCurrentDirectoryA(savedCwd);
        fs::remove_all(root, ec);
        std::printf("FAIL: CPackerFM::MountRoot rejected the client root\n");
        return 3;
    }

    // Plain download: the raw bytes are written to the destination file.
    CFileMem raw;
    if (raw.PrepareOpen("download.bin", payload.size(), 1) != 0 || raw.GetBackingPointer() == nullptr) {
        packer.CloseAll();
        SetCurrentDirectoryA(savedCwd);
        fs::remove_all(root, ec);
        std::printf("FAIL: CFileMem::PrepareOpen failed\n");
        return 4;
    }
    std::memcpy(raw.GetBackingPointer(), payload.data(), payload.size());

    const fs::path plainDest = root / "plain.bin";
    const bool plainImported = packer.ImportCompletedFile(&raw, plainDest.string());
    raw.Close();
    if (!plainImported) {
        packer.CloseAll();
        SetCurrentDirectoryA(savedCwd);
        fs::remove_all(root, ec);
        std::printf("FAIL: ImportCompletedFile rejected a completed transfer\n");
        return 5;
    }
    const std::vector<uint8_t> written = ReadAllBytes(plainDest);
    if (written.size() != payload.size() ||
        std::memcmp(written.data(), payload.data(), payload.size()) != 0) {
        packer.CloseAll();
        SetCurrentDirectoryA(savedCwd);
        fs::remove_all(root, ec);
        std::printf("FAIL: imported file differs from the transferred bytes\n");
        return 6;
    }

    // Packed download: [u32 uncompressedSize][zlib stream] is expanded first.
    // The module ships inflate only, so the fixture is a precomputed zlib
    // stream for "ABCDEFGH" x 8 (Python zlib level 6, 19 bytes).
    constexpr uint8_t kZlibPayload[] = {
        0x78, 0x9C, 0x73, 0x74, 0x72, 0x76, 0x71, 0x75, 0x73, 0xF7,
        0x70, 0x24, 0x93, 0x06, 0x00, 0x2B, 0x9E, 0x11, 0x21};
    const std::string packedText = "ABCDEFGHABCDEFGHABCDEFGHABCDEFGH"
                                   "ABCDEFGHABCDEFGHABCDEFGHABCDEFGH";
    std::vector<uint8_t> packed(sizeof(uint32_t) + sizeof(kZlibPayload));
    const uint32_t rawSize = static_cast<uint32_t>(packedText.size());
    std::memcpy(packed.data(), &rawSize, sizeof(rawSize));
    std::memcpy(packed.data() + sizeof(rawSize), kZlibPayload, sizeof(kZlibPayload));

    CFileMem stream;
    if (stream.PrepareOpen("packed.bin", packed.size(), 1) != 0 || stream.GetBackingPointer() == nullptr) {
        packer.CloseAll();
        SetCurrentDirectoryA(savedCwd);
        fs::remove_all(root, ec);
        std::printf("FAIL: CFileMem::PrepareOpen failed for the packed fixture\n");
        return 7;
    }
    std::memcpy(stream.GetBackingPointer(), packed.data(), packed.size());
    uint32_t unpacked = 0;
    if (CUncompZlib::DecompressFile(&stream, unpacked) != 0 || unpacked != packedText.size() ||
        std::memcmp(stream.GetBackingPointer(), packedText.data(), packedText.size()) != 0) {
        stream.Close();
        packer.CloseAll();
        SetCurrentDirectoryA(savedCwd);
        fs::remove_all(root, ec);
        std::printf("FAIL: CUncompZlib::DecompressFile did not restore the payload\n");
        return 8;
    }

    const fs::path packedDest = root / "packed_out.bin";
    const bool packedImported = packer.ImportCompletedFile(&stream, packedDest.string());
    stream.Close();
    packer.CloseAll();
    SetCurrentDirectoryA(savedCwd);
    const std::vector<uint8_t> unpackedWritten = ReadAllBytes(packedDest);
    const int archiveResult = CheckPk2Import(root);
    fs::remove_all(root, ec);
    if (archiveResult != 0) {
        return archiveResult;
    }
    if (!packedImported || unpackedWritten.size() != packedText.size() ||
        std::memcmp(unpackedWritten.data(), packedText.data(), packedText.size()) != 0) {
        std::printf("FAIL: packed transfer was not expanded before import\n");
        return 9;
    }
    std::printf("file transfer import ok (%zu bytes plain, %zu bytes packed)\n", payload.size(),
                packed.size());

    // Torn transfer: a dropped download server can hand the completion a sink
    // whose stream never arrived. The decoder has to reject a bare size header
    // and a truncated zlib stream instead of walking past the buffer.
    const size_t cuts[2] = {sizeof(uint32_t), packed.size() - 5u};
    for (const size_t cut : cuts) {
        std::vector<uint8_t> torn(
            packed.begin(), packed.begin() + static_cast<std::vector<uint8_t>::difference_type>(cut));
        CFileMem partial;
        if (partial.PrepareOpen("torn.bin", torn.size(), 1) != 0 || partial.GetBackingPointer() == nullptr) {
            std::printf("FAIL: CFileMem::PrepareOpen failed for the torn fixture\n");
            return 10;
        }
        std::memcpy(partial.GetBackingPointer(), torn.data(), torn.size());
        uint32_t tornSize = 0;
        const int32_t tornRc = CUncompZlib::DecompressFile(&partial, tornSize);
        partial.Close();
        if (tornRc == 0) {
            std::printf("FAIL: DecompressFile accepted a torn payload of %zu bytes\n", cut);
            return 11;
        }
    }

    // A header that claims more than any shipped patch entry must be rejected
    // before malloc is asked for gigabytes.
    std::vector<uint8_t> absurd = packed;
    const uint32_t absurdSize = 0xFFFFFFFFu;
    std::memcpy(absurd.data(), &absurdSize, sizeof(absurdSize));
    CFileMem bogus;
    if (bogus.PrepareOpen("absurd.bin", absurd.size(), 1) != 0 || bogus.GetBackingPointer() == nullptr) {
        std::printf("FAIL: CFileMem::PrepareOpen failed for the oversized header\n");
        return 12;
    }
    std::memcpy(bogus.GetBackingPointer(), absurd.data(), absurd.size());
    uint32_t bogusSize = 0;
    const int32_t bogusRc = CUncompZlib::DecompressFile(&bogus, bogusSize);
    bogus.Close();
    if (bogusRc == 0) {
        std::printf("FAIL: DecompressFile accepted an impossible uncompressed size\n");
        return 13;
    }
    return 0;
}

// sub_43F9A0: the launcher leaves <clientRoot>\TempPath\Replace.pk behind for
// the helper. Every unpacked file is listed with its szPath (empty for the
// client root), in list order, as [2][pathLen][path + NUL][fileLen][file + NUL],
// framed by [1] and [3]. Packed files are written into the archive by the
// launcher itself and are not listed.
int CheckReplacePackage() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "sro_replace_package_selftest";
    if (ec) {
        std::printf("FAIL: temp directory unavailable (%s)\n", ec.message().c_str());
        return 1;
    }
    fs::remove_all(root, ec);
    fs::create_directories(root / "TempPath", ec);
    if (ec) {
        std::printf("FAIL: cannot create %s (%s)\n", (root / "TempPath").string().c_str(),
                    ec.message().c_str());
        return 2;
    }

    const auto setText = [](char (&field)[260], const char* text) {
        std::snprintf(field, sizeof(field), "%s", text);
    };

    DownloadPatchFile loose{};
    setText(loose.fileName, "a.txt");
    DownloadPatchFile nested{};
    setText(nested.fileName, "b.txt");
    setText(nested.dirPath, "data");
    DownloadPatchFile dot{};
    setText(dot.fileName, "d.txt");
    setText(dot.dirPath, ".");
    DownloadPatchFile packed{};
    setText(packed.fileName, "c.txt");
    packed.packedFlag = 1;
    DownloadPatchFile helper{};
    setText(helper.fileName, "Replacer.exe");

    std::list<DownloadPatchFile*> files{&loose, &nested, &dot, &packed, &helper};
    const fs::path packagePath = root / "TempPath" / "Replace.pk";
    if (!launcher::WriteReplacePackage(root.string(), files)) {
        fs::remove_all(root, ec);
        std::printf("FAIL: WriteReplacePackage reported a write error\n");
        return 3;
    }

    const std::vector<uint8_t> expected{
        1,
        2, 0, 0, 0, 0, 5, 0, 0, 0, 'a', '.', 't', 'x', 't', 0,
        2, 4, 0, 0, 0, 'd', 'a', 't', 'a', 0, 5, 0, 0, 0, 'b', '.', 't', 'x', 't', 0,
        2, 0, 0, 0, 0, 5, 0, 0, 0, 'd', '.', 't', 'x', 't', 0,
        2, 0, 0, 0, 0, 12, 0, 0, 0, 'R', 'e', 'p', 'l', 'a', 'c', 'e', 'r', '.', 'e', 'x', 'e', 0,
        3};
    const std::vector<uint8_t> written = ReadAllBytes(packagePath);
    if (written != expected) {
        std::printf("FAIL: Replace.pk is %zu bytes, expected %zu\n", written.size(),
                    expected.size());
        for (const uint8_t byte : written) {
            std::printf("%02X ", byte);
        }
        std::printf("\n");
        fs::remove_all(root, ec);
        return 4;
    }

    std::list<DownloadPatchFile*> empty;
    if (!launcher::WriteReplacePackage(root.string(), empty)) {
        fs::remove_all(root, ec);
        std::printf("FAIL: empty WriteReplacePackage reported a write error\n");
        return 5;
    }
    if (ReadAllBytes(packagePath) != std::vector<uint8_t>({1, 3})) {
        fs::remove_all(root, ec);
        std::printf("FAIL: empty Replace.pk is not [1][3]\n");
        return 6;
    }

    fs::remove_all(root, ec);
    std::printf("replace package ok (%zu bytes, %zu records)\n", expected.size(),
                files.size() - 1);
    return 0;
}

} // namespace

// ConfigModel.cpp mirrors sub_43B5C0 / sub_43B850. The save is asserted against
// a golden 23-byte image (a swapped field order or a dropped byte fails here),
// the format-1 reader against the 20-byte record it actually consumes, and the
// format-2 reader against the five tail bytes it loads while +409/+410 keep
// their defaults. The path comes from GetModuleFileNameA, so the probe writes
// beside this test binary and restores whatever was there.
int CheckLauncherConfig() {
    char self[MAX_PATH]{};
    if (::GetModuleFileNameA(nullptr, self, MAX_PATH) == 0) {
        std::printf("FAIL: cannot resolve the test binary path\n");
        return 9;
    }
    const std::filesystem::path path =
        std::filesystem::path(self).parent_path() / "silkcfg.dat";
    const bool hadFile = std::filesystem::exists(path);
    std::vector<uint8_t> previous;
    if (hadFile) {
        previous = ReadAllBytes(path);
    }
    const auto cleanup = [&](int code) {
        if (hadFile) {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(previous.data()),
                      static_cast<std::streamsize>(previous.size()));
        } else {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        }
        return code;
    };

    SLauncherConfig config;
    config.format = 3;
    config.version = 7;
    config.width = 1280;
    config.height = 720;
    config.graphic = 4;
    config.brightness = 3;
    config.changed = 0;
    config.sound = 0;
    config.language = 9;
    config.graphic2 = 2;
    config.graphic1Check = 2;
    if (!SaveLauncherConfig(config)) {
        std::printf("FAIL: SaveLauncherConfig could not write silkcfg.dat\n");
        return cleanup(1);
    }
    // format, version, width, height, then +404..+410 in struct order.
    const std::vector<uint8_t> expected{
        3, 0, 0, 0, 7, 0, 0, 0, 0, 5, 0, 0, 208, 2, 0, 0,
        4, 3, 0, 0, 9, 2, 2};
    const std::vector<uint8_t> written = ReadAllBytes(path);
    if (written != expected) {
        std::printf("FAIL: silkcfg.dat is %zu bytes, expected the 23-byte golden image\n",
                    written.size());
        return cleanup(2);
    }

    SLauncherConfig loaded{};
    if (!LoadLauncherConfig(loaded)) {
        std::printf("FAIL: LoadLauncherConfig rejected the format-3 record\n");
        return cleanup(3);
    }
    if (loaded.format != 3 || loaded.version != 7 || loaded.width != 1280 ||
        loaded.height != 720 || loaded.Tail() != config.Tail()) {
        std::printf("FAIL: format-3 record did not load back field for field\n");
        return cleanup(4);
    }

    // Format 1: sub_43B5C0 re-reads 16 bytes over the block, so the tail comes
    // from bytes 16..19 and +408..+410 keep their constructor defaults.
    const std::vector<uint8_t> format1{
        1, 0, 0, 0, 1, 0, 0, 0, 0, 4, 0, 0, 0, 3, 0, 0,
        2, 1, 1, 0};
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(format1.data()),
                  static_cast<std::streamsize>(format1.size()));
    }
    // LoadLauncherConfig only overwrites the fields a format reads, so the
    // probe starts from the constructor defaults before each read.
    loaded = SLauncherConfig{};
    if (!LoadLauncherConfig(loaded)) {
        std::printf("FAIL: LoadLauncherConfig rejected the format-1 record\n");
        return cleanup(5);
    }
    if (loaded.format != 1 || loaded.width != 1024 || loaded.height != 768 ||
        loaded.graphic != 2 || loaded.brightness != 1 || loaded.changed != 1 ||
        loaded.sound != 0 || loaded.language != 0 || loaded.graphic2 != 2 ||
        loaded.graphic1Check != 1) {
        std::printf("FAIL: format-1 record decoded into the wrong fields\n");
        return cleanup(6);
    }

    // Format 2 reads five tail bytes; +409/+410 keep their defaults (2, 1).
    const std::vector<uint8_t> format2{
        2, 0, 0, 0, 5, 0, 0, 0, 0, 4, 0, 0, 0, 3, 0, 0,
        0, 4, 3, 1, 0};
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(format2.data()),
                  static_cast<std::streamsize>(format2.size()));
    }
    loaded = SLauncherConfig{};
    if (!LoadLauncherConfig(loaded)) {
        std::printf("FAIL: LoadLauncherConfig rejected the format-2 record\n");
        return cleanup(7);
    }
    if (loaded.format != 2 || loaded.version != 5 || loaded.width != 1024 ||
        loaded.height != 768 || loaded.graphic != 0 || loaded.brightness != 4 ||
        loaded.changed != 3 || loaded.sound != 1 || loaded.language != 0 ||
        loaded.graphic2 != 2 || loaded.graphic1Check != 1) {
        std::printf("FAIL: format-2 record decoded into the wrong fields\n");
        return cleanup(8);
    }

    // A file the codec rejects must be replaced with the constructor defaults,
    // not left in place: ConfigWindow.cpp:227-236 (Init) and 241-256 (Refresh)
    // both Save() after a failed Load(). The write is what the client reads.
    {
        const std::vector<uint8_t> garbage{0xAA, 0xBB, 0xCC, 0xDD, 0xEE};
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(garbage.data()),
                  static_cast<std::streamsize>(garbage.size()));
    }
    SLauncherConfig defaults;
    if (LoadLauncherConfig(defaults)) {
        std::printf("FAIL: a 5-byte record was accepted\n");
        return cleanup(9);
    }
    // The reference's constructor values (ConfigWindow.cpp:162-171), with
    // m_dwFileVersion 3 as the format.
    if (defaults.format != 3 || defaults.version != 1 || defaults.width != 1024 ||
        defaults.height != 768 || defaults.graphic != 2 || defaults.brightness != 2 ||
        defaults.sound != 1 || defaults.language != 0 || defaults.graphic2 != 2 ||
        defaults.graphic1Check != 1) {
        std::printf("FAIL: SLauncherConfig defaults do not match the reference constructor\n");
        return cleanup(10);
    }
    // Saving those defaults produces a readable format-3 record.
    defaults.changed = 1;
    if (!SaveLauncherConfig(defaults)) {
        std::printf("FAIL: SaveLauncherConfig could not write the defaults\n");
        return cleanup(11);
    }
    SLauncherConfig roundTrip{};
    if (!LoadLauncherConfig(roundTrip) || roundTrip.Tail() != defaults.Tail() ||
        roundTrip.width != 1024 || roundTrip.height != 768) {
        std::printf("FAIL: the written defaults did not read back\n");
        return cleanup(12);
    }

    std::printf("launcher config ok (23-byte save, format 1 and 2 reads, defaults)\n");
    return cleanup(0);
}

// Acts as the shipped Replacer.exe: the launcher starts it with
// "<exe> Silkroad.exe <module base> <gate port> <client dir>", so the stub
// records that argv beside its own copy for the relaunch check in main().
int RunReplacerStub(int argc, char** argv) {
    if (argc != 5 || std::strcmp(argv[1], "Silkroad.exe") != 0) {
        return 7;
    }
    std::string record;
    for (int i = 1; i < argc; ++i) {
        if (i != 1) {
            record += "|";
        }
        record += argv[i];
    }
    const std::string path = std::string(argv[4]) + "\\replacer_args.txt";
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) {
        return 8;
    }
    std::fwrite(record.data(), 1, record.size(), file);
    std::fclose(file);
    return 0;
}

// sub_435380: the gateway-select retry hands the restart to Replacer.exe. The
// helper path, the argument order and both failure branches are checked here;
// the spawn itself uses this binary as a stub helper inside a temp directory.
int CheckReplacer() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "sro_replacer_selftest";
    if (ec) {
        std::printf("FAIL: temp directory unavailable (%s)\n", ec.message().c_str());
        return 1;
    }
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    if (ec) {
        std::printf("FAIL: cannot create %s (%s)\n", root.string().c_str(), ec.message().c_str());
        return 2;
    }

    const std::string expectedPrefix = launcher::ReplacerPath(root.string()) + " Silkroad.exe ";
    const std::string expectedTail   = " 5 " + root.string();
    const std::string command        = launcher::BuildReplacerCommand(root.string(), 5);
    if (command.rfind(expectedPrefix, 0) != 0 ||
        command.size() <= expectedPrefix.size() + expectedTail.size() ||
        command.compare(command.size() - expectedTail.size(), expectedTail.size(), expectedTail) != 0) {
        std::printf("FAIL: replacer command %s does not match the native format\n", command.c_str());
        fs::remove_all(root, ec);
        return 3;
    }

    // No helper in the client root: the NOTEXITS branch.
    const launcher::SReplacerResult missing = launcher::LaunchReplacer(root.string(), 5);
    if (missing.error != launcher::EReplacerError::MissingFile) {
        std::printf("FAIL: missing Replacer.exe reported as error %d\n",
                    static_cast<int>(missing.error));
        fs::remove_all(root, ec);
        return 4;
    }

    // Real spawn: this binary stands in for the helper and records its argv.
    char self[MAX_PATH]{};
    if (::GetModuleFileNameA(nullptr, self, MAX_PATH) == 0) {
        std::printf("FAIL: cannot resolve the test binary path\n");
        fs::remove_all(root, ec);
        return 5;
    }
    fs::copy_file(self, root / "Replacer.exe", fs::copy_options::overwrite_existing, ec);
    if (ec) {
        std::printf("FAIL: cannot install the stub helper (%s)\n", ec.message().c_str());
        fs::remove_all(root, ec);
        return 6;
    }
    // The test binary loads the file-manager DLL at startup, so the stub copy
    // needs it beside itself to report its argv.
    fs::copy_file(fs::path(self).parent_path() / "GFXFileManager.dll", root / "GFXFileManager.dll",
                  fs::copy_options::overwrite_existing, ec);
    if (ec) {
        std::printf("FAIL: cannot install the stub file-manager DLL (%s)\n", ec.message().c_str());
        fs::remove_all(root, ec);
        return 6;
    }

    const launcher::SReplacerResult spawned = launcher::LaunchReplacer(root.string(), 5);
    if (spawned.error != launcher::EReplacerError::None || spawned.processId == 0) {
        std::printf("FAIL: LaunchReplacer error %d lastError %u\n", static_cast<int>(spawned.error),
                    spawned.lastError);
        fs::remove_all(root, ec);
        return 7;
    }
    if (const HANDLE process = ::OpenProcess(SYNCHRONIZE, FALSE, spawned.processId)) {
        ::WaitForSingleObject(process, 10000);
        ::CloseHandle(process);
    }

    const std::vector<uint8_t> record = ReadAllBytes(root / "replacer_args.txt");
    const std::string observed(record.begin(), record.end());
    if (observed.rfind("Silkroad.exe|", 0) != 0 ||
        observed.find("|5|") == std::string::npos ||
        observed.size() < root.string().size() ||
        observed.compare(observed.size() - root.string().size(), root.string().size(), root.string()) != 0) {
        std::printf("FAIL: replacer stub received %s\n", observed.c_str());
        fs::remove_all(root, ec);
        return 8;
    }
    std::printf("replacer stub argv=%s\n", observed.c_str());
    fs::remove_all(root, ec);
    return 0;
}

// Builds an SV.T blob for the given client version: u32 plaintext length
// followed by the Blowfish-encrypted decimal text, zero padded to the block
// size. Used to publish the version file inside a patch.
int WriteClientVersionBlob(uint32_t version, const std::filesystem::path& path) {
    char text[32]{};
    const int length = std::snprintf(text, sizeof(text), "%u", version);
    if (length <= 0) {
        return -1;
    }
    const size_t blockBytes = ((static_cast<size_t>(length) + 7u) / 8u) * 8u;
    std::vector<uint8_t> plain(blockBytes, 0);
    std::memcpy(plain.data(), text, static_cast<size_t>(length));

    CBlowFish cipher;
    cipher.Initialize(reinterpret_cast<const uint8_t*>("SILKROAD"), 8);
    std::vector<uint8_t> blob(sizeof(uint32_t) + blockBytes, 0);
    const uint32_t header = static_cast<uint32_t>(length);
    std::memcpy(blob.data(), &header, sizeof(header));
    cipher.Encode(plain.data(), blob.data() + sizeof(uint32_t), blockBytes);

    uint32_t check = 0;
    if (!launcher::DecodeClientVersion(blob.data(), blob.size(), check) || check != version) {
        std::printf("FAIL: generated SV.T does not decode back to %u\n", version);
        return -1;
    }
    FILE* file = std::fopen(path.string().c_str(), "wb");
    if (!file) {
        std::printf("FAIL: cannot write %s\n", path.string().c_str());
        return -1;
    }
    const size_t written = std::fwrite(blob.data(), 1, blob.size(), file);
    std::fclose(file);
    if (written != blob.size()) {
        std::printf("FAIL: short write for %s\n", path.string().c_str());
        return -1;
    }
    std::printf("wrote %s (%zu bytes, version %u)\n", path.string().c_str(), blob.size(), version);
    return 0;
}

int CheckLaunchFrameConfig() {
    auto check = [](bool condition, const char* message) {
        if (!condition) {
            std::printf("FAIL: %s\n", message);
        }
        return condition;
    };
    bool flag = false;
    if (!check(launcher::ParseLaunchFrameBool("true", flag) && flag, "true did not parse") ||
        !check(launcher::ParseLaunchFrameBool(" FALSE ", flag) && !flag, "false did not parse") ||
        !check(launcher::ParseLaunchFrameBool("1", flag) && flag, "1 did not parse") ||
        !check(launcher::ParseLaunchFrameBool("off", flag) && !flag, "off did not parse") ||
        !check(!launcher::ParseLaunchFrameBool("perhaps", flag), "invalid boolean accepted")) {
        return 1;
    }

    const launcher::SLaunchFrameConfig empty = launcher::ParseLaunchFrameConfig("");
    if (!check(empty.mode == launcher::ELaunchFrameMode::Article, "empty config left article mode")) {
        return 2;
    }

    const launcher::SLaunchFrameConfig youtube = launcher::ParseLaunchFrameConfig(
        "\xEF\xBB\xBF; launch frame\r\n"
        " YouTube = TRUE \r\n"
        "youtube_url = https://www.youtube.com/watch?v=dQw4w9WgXcQ&t=1s\r\n"
        "picture = false\r\n");
    if (!check(youtube.mode == launcher::ELaunchFrameMode::YouTube, "youtube mode not selected") ||
        !check(youtube.youtubeUrl == "https://www.youtube.com/watch?v=dQw4w9WgXcQ&t=1s",
               "youtube source URL not retained") ||
        !check(youtube.youtubeEmbedUrl == "https://www.youtube.com/embed/dQw4w9WgXcQ",
               "watch URL did not become an embed URL")) {
        return 3;
    }

    if (!check(launcher::YouTubeEmbedUrl("https://youtu.be/dQw4w9WgXcQ?t=1") ==
                   "https://www.youtube.com/embed/dQw4w9WgXcQ",
               "youtu.be URL did not convert") ||
        !check(launcher::YouTubeEmbedUrl("https://www.youtube.com/shorts/dQw4w9WgXcQ?feature=share") ==
                   "https://www.youtube.com/embed/dQw4w9WgXcQ",
               "shorts URL did not convert") ||
        !check(launcher::YouTubeEmbedUrl("https://www.youtube.com/embed/dQw4w9WgXcQ") ==
                   "https://www.youtube.com/embed/dQw4w9WgXcQ",
               "embed URL did not stay canonical") ||
        !check(launcher::YouTubeEmbedUrl("https://example.com/watch?v=dQw4w9WgXcQ").empty(),
               "foreign video host accepted") ||
        !check(launcher::YouTubeEmbedUrl("https://www.youtube.com/watch?v=bad").empty(),
               "invalid video id accepted") ||
        !check(launcher::YouTubeEmbedUrl("not a URL").empty(), "invalid URL accepted")) {
        return 4;
    }

    const launcher::SLaunchFrameConfig picture = launcher::ParseLaunchFrameConfig(
        "youtube=false\n"
        "picture=true\n"
        "picture_url=https://example.com/news\n"
        "picture_file=images/banner.png\n");
    if (!check(picture.mode == launcher::ELaunchFrameMode::Picture, "picture mode not selected") ||
        !check(picture.pictureFile == "resinfo\\images\\banner.png", "relative picture path mismatch") ||
        !check(picture.pictureUrl == "https://example.com/news", "picture URL mismatch")) {
        return 5;
    }

    const std::string absolute = "C:\\Media\\banner.jpg";
    if (!check(launcher::ResolveLaunchFramePicturePath(absolute) == absolute,
               "absolute picture path was rewritten") ||
        !check(launcher::ResolveLaunchFramePicturePath("").empty(), "empty picture path accepted") ||
        !check(launcher::ResolveLaunchFramePicturePath("..\\outside.png").empty(),
               "picture path escaped resinfo") ||
        !check(launcher::ResolveLaunchFramePicturePath("C:banner.png").empty(),
               "drive-relative picture path accepted")) {
        return 6;
    }

    if (!check(launcher::ParseLaunchFrameConfig("youtube=true\npicture=true\n").mode ==
                   launcher::ELaunchFrameMode::Article,
               "conflicting modes did not fall back to article") ||
        !check(launcher::ParseLaunchFrameConfig("youtube=perhaps\n").mode ==
                   launcher::ELaunchFrameMode::Article,
               "invalid boolean did not fall back to article") ||
        !check(launcher::ParseLaunchFrameConfig("youtube=true\n").mode ==
                   launcher::ELaunchFrameMode::Article,
               "missing youtube URL did not fall back to article") ||
        !check(launcher::ParseLaunchFrameConfig(
                   "picture=true\npicture_file=banner.png\n").mode ==
                   launcher::ELaunchFrameMode::Article,
               "missing picture URL did not fall back to article") ||
        !check(launcher::ParseLaunchFrameConfig(
                   "picture=true\npicture_url=https://example.com\npicture_file=..\\x.png\n").mode ==
                   launcher::ELaunchFrameMode::Article,
               "escaping picture path did not fall back to article") ||
        !check(launcher::ParseLaunchFrameConfig("unknown=1\nyoutube=false\npicture=false\n").mode ==
                   launcher::ELaunchFrameMode::Article,
               "unknown key broke article fallback")) {
        return 7;
    }
    return 0;
}

// A scaled draw of an 8bpp icon must go through the colour path, not average
// palette indices. GDI's default BLACKONWHITE stretch mode blends indices, so a
// 1 px black/white checkerboard halved turns out solid black; HALFTONE yields
// the expected mid-grey. Regression guard for the launch-frame picture.
int CheckPalettedScaling() {
    constexpr int32_t kSource = 64;
    constexpr int32_t kTarget = 32;
    constexpr uint32_t kPaletteEntries = 2;
    constexpr uint32_t kHeaderSize = 40;
    constexpr uint32_t kPixelOffset = 14u + kHeaderSize + kPaletteEntries * 4u;

    // Bound the fixture with the BMP container's own header, built here so the
    // test feeds LoadFromMemory the same bytes a real 8bpp asset would.
    const size_t stride = ((static_cast<size_t>(kSource) * 8u + 31u) / 32u) * 4u;
    const size_t pixelBytes = stride * static_cast<size_t>(kSource);
    std::vector<uint8_t> fixture(kPixelOffset + pixelBytes, 0);
    fixture[0] = 'B';
    fixture[1] = 'M';
    const uint32_t fileBytes = static_cast<uint32_t>(fixture.size());
    const int32_t width = kSource;
    const int32_t height = kSource;
    const uint16_t planes = 1;
    const uint16_t bpp = 8;
    std::memcpy(fixture.data() + 2, &fileBytes, 4);
    std::memcpy(fixture.data() + 10, &kPixelOffset, 4);
    std::memcpy(fixture.data() + 14, &kHeaderSize, 4);
    std::memcpy(fixture.data() + 18, &width, 4);
    std::memcpy(fixture.data() + 22, &height, 4);
    std::memcpy(fixture.data() + 26, &planes, 2);
    std::memcpy(fixture.data() + 28, &bpp, 2);
    std::memcpy(fixture.data() + 46, &kPaletteEntries, 4);
    const uint8_t palette[8] = {0, 0, 0, 0, 255, 255, 255, 0};
    std::memcpy(fixture.data() + 54, palette, sizeof(palette));
    for (int32_t y = 0; y < kSource; ++y) {
        for (int32_t x = 0; x < kSource; ++x) {
            fixture[kPixelOffset + static_cast<size_t>(y) * stride + static_cast<size_t>(x)] =
                static_cast<uint8_t>((x + y) & 1);
        }
    }

    CDIB picture;
    if (!picture.LoadFromMemory(fixture.data(), fixture.size())) {
        std::printf("FAIL: CDIB rejected the paletted BMP fixture\n");
        return 1;
    }
    if (picture.BitsPerPixel() != 8 || picture.Width() != kSource ||
        picture.Height() != kSource || picture.HasAlpha()) {
        std::printf("FAIL: paletted fixture decoded as %dx%d %dbpp alpha=%d\n", picture.Width(),
                    picture.Height(), picture.BitsPerPixel(), picture.HasAlpha() ? 1 : 0);
        return 2;
    }

    BITMAPINFO targetInfo{};
    targetInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    targetInfo.bmiHeader.biWidth = kTarget;
    targetInfo.bmiHeader.biHeight = -kTarget;
    targetInfo.bmiHeader.biPlanes = 1;
    targetInfo.bmiHeader.biBitCount = 32;
    targetInfo.bmiHeader.biCompression = BI_RGB;

    void* targetBits = nullptr;
    HBITMAP target = CreateDIBSection(nullptr, &targetInfo, DIB_RGB_COLORS, &targetBits,
                                      nullptr, 0);
    HDC targetDc = CreateCompatibleDC(nullptr);
    if (!target || !targetBits || !targetDc) {
        std::printf("FAIL: could not allocate the stretch target\n");
        if (targetDc) DeleteDC(targetDc);
        if (target) DeleteObject(target);
        return 3;
    }
    const size_t targetBytes = static_cast<size_t>(kTarget) * static_cast<size_t>(kTarget) * 4u;
    std::memset(targetBits, 0, targetBytes);
    HGDIOBJ oldTarget = SelectObject(targetDc, target);

    const bool drawn = picture.Draw(targetDc, 0, 0, kTarget, kTarget);

    // Sample the DIB bits before the section is destroyed: targetBits dangles
    // the moment DeleteObject(target) runs.
    double mean = 0.0;
    if (drawn) {
        const auto* pixels = static_cast<const uint8_t*>(targetBits);
        long long total = 0;
        for (size_t index = 0; index < static_cast<size_t>(kTarget) * kTarget; ++index) {
            total += pixels[index * 4u];
        }
        mean = static_cast<double>(total) / static_cast<double>(kTarget * kTarget);
    }

    SelectObject(targetDc, oldTarget);
    DeleteDC(targetDc);
    DeleteObject(target);

    if (!drawn) {
        std::printf("FAIL: CDIB::Draw refused the scaled blit\n");
        return 4;
    }

    // Index averaging lands on 0; colour blending lands near 128.
    if (mean < 64.0 || mean > 192.0) {
        std::printf("FAIL: scaled 8bpp draw averaged %.1f, expected mid-grey "
                    "(palette indices were blended instead of colours)\n", mean);
        return 5;
    }
    return 0;
}

// TextStringManager.cpp:68 / LauncherConfig.cpp:89 in the reference: type.txt
// picks the language column and the service name, and the table then keeps the
// text of that column from the rows flagged 1, with quotes stripped and the
// first text of a repeated key winning. The fixture is a UTF-16LE textuisystem
// with two languages in columns 1..8, seeded into a throwaway archive the same
// way a shipped Media.pk2 would carry it.
int CheckServiceIdentity() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "sro_service_identity_selftest";
    if (ec) {
        std::printf("FAIL: temp directory unavailable (%s)\n", ec.message().c_str());
        return 1;
    }
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    if (ec) {
        std::printf("FAIL: cannot create %s (%s)\n", root.string().c_str(), ec.message().c_str());
        return 2;
    }
    const auto fail = [&root, &ec](int code, const char* message) {
        std::printf("FAIL: %s\n", message);
        fs::remove_all(root, ec);
        return code;
    };

    // Flag 1 keeps the row, flag 0 drops it; columns are tab separated, and the
    // English text sits in column 7 (language 4), so a row carries eight text
    // columns after the key. A key repeated must keep its first text, as
    // insert() does in the reference.
    const char* const table =
        "1\tUIC_STT_FONTNAME\t\"\xED\x95\x9C\xEA\xB8\x80\"\t\t\t\t\t\t\"Malgun Gothic\"\t\r\n"
        "1\tDIV01\t\"\xEC\x84\x9C\xEB\xB2\x84\x31\"\t\t\t\t\t\t\"Server 1\"\t\r\n"
        "1\tDIV01\t\"\xEC\x84\x9C\xEB\xB2\x84\x39\"\t\t\t\t\t\t\"Server 9\"\t\r\n"
        "0\tDIV02\t\"\xEC\x84\x9C\xEB\xB2\x84\x32\"\t\t\t\t\t\t\"Server 2\"\t\r\n"
        "1\tUIC_QUOTED\t\"\xEC\x84\x9C\xEB\xB2\x84\x33\"\t\t\t\t\t\t\"one\" two\"\t\r\n"
        "1\tUIC_SHORT\t\"\xEC\x84\x9C\xEB\xB2\x84\x34\"\t\t\t\t\t\t\"kept\"\t\r\n";
    std::vector<uint8_t> bytes{0xFF, 0xFE};
    for (const char* cursor = table; *cursor != '\0'; ++cursor) {
        bytes.push_back(static_cast<uint8_t>(*cursor));
        bytes.push_back(0);
    }

    IFileManager* writer = nullptr;
    if (GFXDllCreateObject(1, &writer, gfx::fm::kDllVersion) != 0 || writer == nullptr) {
        return fail(3, "cannot create a pk2 manager");
    }
    bool seeded = writer->CreateContainer((root / "Media.pk2").string().c_str(), "169841", 1) != 0;
    const auto writeEntry = [writer](const char* name, const void* data, size_t size) {
        const int32_t handle = writer->Create(name, 1u);
        if (handle < 0) {
            return false;
        }
        uint32_t written = 0;
        const bool ok = writer->Write(handle, data, static_cast<uint32_t>(size), &written) == 1 &&
                        written == static_cast<uint32_t>(size);
        writer->Close(handle);
        return ok;
    };
    seeded = seeded && writeEntry("type.txt", kServiceType, sizeof(kServiceType) - 1);
    seeded = seeded && writeEntry("server_dep\\Silkroad\\TextData\\textuisystem.txt",
                                  bytes.data(), bytes.size());
    writer->CloseContainer();
    GFXDllReleaseObject(writer);
    if (!seeded) {
        return fail(4, "cannot seed the throwaway archive");
    }

    IFileManager* reader = nullptr;
    if (GFXDllCreateObject(1, &reader, gfx::fm::kDllVersion) != 0 || reader == nullptr ||
        reader->OpenContainer((root / "Media.pk2").string().c_str(), "169841", 0) == 0) {
        if (reader != nullptr) {
            GFXDllReleaseObject(reader);
        }
        return fail(5, "cannot reopen the seeded archive");
    }

    if (!launcher::LoadServiceType(reader) || launcher::LanguageIndex() != 4) {
        GFXDllReleaseObject(reader);
        return fail(6, "type.txt did not set the English language index");
    }
    // LauncherConfig.cpp:123-128: Country drives the service type. Vietnam is 5
    // in the reference table and is not the zero the value starts at.
    if (!launcher::ServiceTypeConfigured() ||
        launcher::ServiceType() != launcher::ELauncherService::Vietnam) {
        GFXDllReleaseObject(reader);
        return fail(13, "type.txt did not set the Vietnam service type");
    }
    if (!LoadLauncherTextStrings(
            reader, "server_dep\\Silkroad\\TextData\\textuisystem.txt")) {
        GFXDllReleaseObject(reader);
        return fail(7, "the UTF-16 textuisystem fixture did not load");
    }
    GFXDllReleaseObject(reader);
    fs::remove_all(root, ec);

    const auto& strings = LauncherTextStrings();
    if (strings.Resolve("UIC_STT_FONTNAME") != "Malgun Gothic") {
        std::printf("FAIL: column 7 of language 4 resolved to \"%s\"\n",
                    strings.Resolve("UIC_STT_FONTNAME").c_str());
        return 8;
    }
    if (strings.Resolve("DIV01") != "Server 1") {
        std::printf("FAIL: a repeated key kept \"%s\" instead of its first text\n",
                    strings.Resolve("DIV01").c_str());
        return 9;
    }
    if (strings.Resolve("DIV02") != "DIV02") {
        std::printf("FAIL: a row flagged 0 loaded as \"%s\"\n",
                    strings.Resolve("DIV02").c_str());
        return 10;
    }
    // StripQuotes drops a leading quote and only a trailing quote; the inner
    // quote pair of "one" two" therefore loses just the outer leading one.
    if (strings.Resolve("UIC_QUOTED") != "one\" two") {
        std::printf("FAIL: quoted text stripped to \"%s\"\n",
                    strings.Resolve("UIC_QUOTED").c_str());
        return 11;
    }
    if (strings.Resolve("UIC_SHORT") != "kept") {
        std::printf("FAIL: a short row resolved to \"%s\"\n",
                    strings.Resolve("UIC_SHORT").c_str());
        return 12;
    }
    return 0;
}

// Used by tools\re\verify_replacer_port.py: write the manifest the launcher
// would leave after 0x13F8, with one root-level record per file argument. The
// caller stages those files in <clientRoot>\TempPath first.
int MakeReplacePackageCli(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: launcher_selftest --make-replace-pk <clientRoot> [file ...]\n");
        return 9;
    }
    std::list<DownloadPatchFile> entries;
    std::list<DownloadPatchFile*> pointers;
    for (int index = 3; index < argc; ++index) {
        DownloadPatchFile entry{};
        std::snprintf(entry.fileName, sizeof(entry.fileName), "%s", argv[index]);
        entries.push_back(entry);
    }
    for (DownloadPatchFile& entry : entries) {
        pointers.push_back(&entry);
    }
    if (!launcher::WriteReplacePackage(argv[2], pointers)) {
        std::printf("FAIL: cannot write %s\\TempPath\\Replace.pk\n", argv[2]);
        return 10;
    }
    return 0;
}

// BSClientApp.cpp:57-65 in the reference gates the run on the Taiwan service,
// and Agreement.cpp:61 only continues when the dialog ends IDOK with the agree
// box checked. Both are policy, so they are proven here: no live Taiwan client
// exists in this build, which makes the branch otherwise unreachable. The text
// loader is exercised too, since Agreement.cpp:69-78 treats the file as UTF-16
// behind a byte order mark.
int CheckAgreementGate() {
    namespace fs = std::filesystem;
    using launcher::ELauncherService;
    const auto fail = [](int code, const char* message) {
        std::printf("FAIL: %s\n", message);
        return code;
    };

    // Only a configured Taiwan service gates the run. An unconfigured type.txt
    // leaves the reference's zero, which is Korea, so it must not gate either.
    if (!launcher::RequiresAgreementGate(ELauncherService::Taiwan, true)) {
        return fail(1, "a configured Taiwan service must show the agreement gate");
    }
    if (launcher::RequiresAgreementGate(ELauncherService::Vietnam, true) ||
        launcher::RequiresAgreementGate(ELauncherService::Korea, true) ||
        launcher::RequiresAgreementGate(ELauncherService::Global, true) ||
        launcher::RequiresAgreementGate(ELauncherService::Chinese, true) ||
        launcher::RequiresAgreementGate(ELauncherService::Japan, true)) {
        return fail(2, "only Taiwan gates the run; other services must not");
    }
    if (launcher::RequiresAgreementGate(ELauncherService::Taiwan, false)) {
        return fail(3, "an unconfigured service type must not gate the run");
    }

    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "sro_agreement_selftest";
    if (ec) {
        return fail(4, "temp directory unavailable");
    }
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    const auto cleanup = [&root, &ec](int code) {
        fs::remove_all(root, ec);
        return code;
    };

    // The gate text the reference reads is UTF-16LE behind FF FE. Two CJK
    // characters make a wrong byte order visible, and the trailing ASCII row
    // catches a conversion that stops at the first NUL.
    const wchar_t sample[] = L"\u6211\u540C\u610F Agreement \u7B2C1\u6761";
    std::string body{static_cast<char>(0xFF), static_cast<char>(0xFE)};
    body.append(reinterpret_cast<const char*>(sample), sizeof(sample) - sizeof(wchar_t));

    IFileManager* writer = nullptr;
    if (GFXDllCreateObject(1, &writer, gfx::fm::kDllVersion) != 0 || writer == nullptr) {
        return cleanup(fail(5, "cannot create a pk2 manager"));
    }
    const std::string archive = (root / "Media.pk2").string();
    if (writer->CreateContainer(archive.c_str(), "169841", 1) == 0) {
        GFXDllReleaseObject(writer);
        return cleanup(fail(6, "cannot create the throwaway archive"));
    }
    const int32_t handle = writer->Create("config\\agreement.txt", 1u);
    uint32_t written = 0;
    const bool writtenOk =
        handle >= 0 &&
        writer->Write(handle, body.data(), static_cast<uint32_t>(body.size()), &written) == 1 &&
        written == body.size();
    if (handle >= 0) {
        writer->Close(handle);
    }
    writer->CloseContainer();
    GFXDllReleaseObject(writer);
    if (!writtenOk) {
        return cleanup(fail(7, "cannot seed config\\agreement.txt"));
    }

    IFileManager* reader = nullptr;
    if (GFXDllCreateObject(1, &reader, gfx::fm::kDllVersion) != 0 || reader == nullptr ||
        reader->OpenContainer(archive.c_str(), "169841", 0) == 0) {
        if (reader != nullptr) {
            GFXDllReleaseObject(reader);
        }
        return cleanup(fail(8, "cannot reopen the seeded archive"));
    }
    std::string text;
    const bool loaded = CAgreement::LoadAgreementText(reader, text);
    GFXDllReleaseObject(reader);
    if (!loaded) {
        return cleanup(fail(9, "the agreement text did not load from the archive"));
    }
    // "我同意 Agreement 第1条" in UTF-8: the BOM is skipped and the byte order is
    // honoured, so the two leading characters must be the wide ones, not U+007F.
    const std::string expected =
        "\xE6\x88\x91\xE5\x90\x8C\xE6\x84\x8F Agreement "
        "\xE7\xAC\xAC" "1" "\xE6\x9D\xA1";
    if (text != expected) {
        std::printf("FAIL: agreement text came out as \"%s\"\n", text.c_str());
        return cleanup(10);
    }

    // A missing file has to fail rather than hand back stale text.
    std::string absent;
    if (CAgreement::LoadAgreementText(nullptr, absent) || !absent.empty()) {
        return cleanup(fail(11, "a null file manager must not load agreement text"));
    }
    return cleanup(0);
}

// BSClientDlg.cpp:884-893 gates the home page chooser on the service, and
// DlgSelectHomePage.cpp:61-71 maps the two buttons to links 1 and 7 of
// launcher\reflinkurl.txt. Both are policy, and this client is Vietnam, so the
// chooser is unreachable live and the fixture is the only proof.
int CheckHomePageChooser() {
    using launcher::ELauncherService;
    const auto fail = [](int code, const char* message) {
        std::printf("FAIL: %s\n", message);
        return code;
    };

    // Korea opens the chooser; every other service goes straight to the link.
    // The reference compares the raw value and Korea is zero, so an unparsed
    // type.txt behaves like Korea and must also show the chooser.
    if (!launcher::UsesHomePageChooser(ELauncherService::Korea)) {
        return fail(1, "the Korean service must open the home page chooser");
    }
    if (launcher::UsesHomePageChooser(ELauncherService::Taiwan) ||
        launcher::UsesHomePageChooser(ELauncherService::Vietnam) ||
        launcher::UsesHomePageChooser(ELauncherService::Global) ||
        launcher::UsesHomePageChooser(ELauncherService::Chinese) ||
        launcher::UsesHomePageChooser(ELauncherService::Japan)) {
        return fail(2, "only Korea opens the chooser; other services must not");
    }

    // The two button ids the shipped dialog 198 template carries. A wrong id
    // would leave a handler bound to a control that does not exist, which no
    // build can see.
    if (IDC_HOME_FIRST != 1024 || IDC_HOME_SECOND != 1025) {
        return fail(3, "the chooser buttons must be 1024 and 1025");
    }
    return 0;
}

// ToolBarManager.cpp:42-58 and ToolBarButton.cpp:19-23: the Korean tool bar is
// one owner-draw button on spec 12 that writes the Internet Explorer start page
// from link 1. This client is Vietnam, so the bar never builds live and the
// fixture is the only proof of the layout and the caption bytes.
int CheckToolBar() {
    using launcher::ELauncherService;
    const auto fail = [](int code, const char* message) {
        std::printf("FAIL: %s\n", message);
        return code;
    };

    // Only Korea builds the bar; the raw value is compared, so an unparsed
    // type.txt (which leaves the service at Korea) gets it too.
    if (!launcher::UsesToolBar(ELauncherService::Korea)) {
        return fail(1, "the Korean service must build the tool bar");
    }
    if (launcher::UsesToolBar(ELauncherService::Taiwan) ||
        launcher::UsesToolBar(ELauncherService::Vietnam) ||
        launcher::UsesToolBar(ELauncherService::Global) ||
        launcher::UsesToolBar(ELauncherService::Chinese) ||
        launcher::UsesToolBar(ELauncherService::Japan)) {
        return fail(2, "only Korea builds the tool bar; other services must not");
    }

    // Spec 12 of launcher\refresources.txt is { 12, 505, 70, 180, 17 }.
    if (launcher::kToolBarLeft != 505 || launcher::kToolBarTop != 70 ||
        launcher::kToolBarWidth != 180 || launcher::kToolBarHeight != 17) {
        return fail(3, "the tool bar must sit on spec 12 { 505, 70, 180, 17 }");
    }
    const CRect first = launcher::ToolBarButtonRect(0);
    if (first.left != 505 || first.top != 70 || first.right != 685 || first.bottom != 87) {
        return fail(4, "button 0 must fill the spec rect");
    }
    // ToolBarManager.cpp:55-56 steps each further button down one spec height.
    const CRect second = launcher::ToolBarButtonRect(1);
    if (second.left != 505 || second.top != 87 || second.right != 685 || second.bottom != 104) {
        return fail(5, "each further button must step down one spec height");
    }

    // ToolBarManager.cpp:27 creates BUTTON_START_PAGE only.
    if (launcher::kToolBarButtonCount != 1) {
        return fail(6, "the shipped bar creates the start-page button alone");
    }
    // ToolBarManager.cpp:22 reads link 1 of reflinkurl.txt.
    if (launcher::kToolBarStartPageLink != 1) {
        return fail(7, "the start page comes from link 1");
    }

    // The caption is the reference's code-page-949 literal, so its bytes are the
    // only reliable check: 22 bytes, with the two-word space at offset 10.
    const char* caption = launcher::ToolBarButtonText(0);
    if (caption == nullptr) {
        return fail(8, "button 0 must carry a caption");
    }
    const std::string text(caption);
    if (text.size() != 23) {
        return fail(9, "the caption must be 23 code-page-949 bytes");
    }
    static constexpr unsigned char kExpected[23] = {
        0xBD, 0xC7, 0xC5, 0xA9, 0xB7, 0xCE, 0xB5, 0xE5, 0xB8, 0xA6, 0x20,
        0xBD, 0xC3, 0xC0, 0xDB, 0xC6, 0xE4, 0xC0, 0xCC, 0xC1, 0xF6, 0xB7, 0xCE};
    if (std::memcmp(text.data(), kExpected, sizeof(kExpected) - 1) != 0) {
        return fail(10, "the caption bytes must match the reference literal");
    }
    if (launcher::ToolBarButtonText(1) != nullptr) {
        return fail(11, "there is no caption for a second button");
    }
    // ToolBarButton.cpp:25: buttons 0 and 1 are painted RGB(0xE6, 0xFF, 0x82).
    if (launcher::kToolBarTextColor != RGB(0xE6, 0xFF, 0x82)) {
        return fail(12, "the caption colour must be RGB(0xE6, 0xFF, 0x82)");
    }
    // ToolBarManager.cpp:53 creates the button with control id 0. A wrong id
    // binds no handler and no compiler can see it, so the value is pinned.
    if (launcher::kToolBarButtonCommand != 0) {
        return fail(13, "the tool bar button must be created with control id 0");
    }
    return 0;
}

// ConfigWindow.cpp:263-329 and 390-405: the Global service reads
// server_dep\<client>\TextData\manylanguage.txt, one id per line, and builds a
// combo from it. The shipped client has no such file, so this fixture seeds one
// into a throwaway archive and proves the parser and the path rule; the real
// page then takes the same code path.
int CheckLanguageCombo() {
    namespace fs = std::filesystem;
    using launcher::ELauncherService;
    const auto fail = [](int code, const char* message) {
        std::printf("FAIL: %s\n", message);
        return code;
    };

    // Only Global builds the combo; an unparsed type.txt leaves Korea and must
    // not build it either.
    if (!launcher::UsesLanguageCombo(ELauncherService::Global)) {
        return fail(1, "the Global service must offer the language combo");
    }
    if (launcher::UsesLanguageCombo(ELauncherService::Korea) ||
        launcher::UsesLanguageCombo(ELauncherService::Taiwan) ||
        launcher::UsesLanguageCombo(ELauncherService::Vietnam) ||
        launcher::UsesLanguageCombo(ELauncherService::Chinese) ||
        launcher::UsesLanguageCombo(ELauncherService::Japan)) {
        return fail(2, "only Global offers the language combo");
    }

    // ConfigWindow.cpp:267-276: the folder under server_dep comes from the
    // division-info content byte.
    if (launcher::ManyLanguagePath(1) !=
        "server_dep\\Silkroad_TestIn\\TextData\\manylanguage.txt") {
        return fail(3, "content 1 must map to Silkroad_TestIn");
    }
    if (launcher::ManyLanguagePath(6) !=
        "server_dep\\Silkroad_TestExt\\TextData\\manylanguage.txt") {
        return fail(4, "content 6 must map to Silkroad_TestExt");
    }
    if (launcher::ManyLanguagePath(0) !=
        "server_dep\\Silkroad\\TextData\\manylanguage.txt") {
        return fail(5, "every other content byte must map to Silkroad");
    }

    // ConfigWindow.cpp:306-327: the reference starts at pwszText + 1, i.e. it
    // always drops the first UTF-16 unit, then takes one atol per line and stops
    // at the first empty token.
    const auto wide = [](const std::string& ascii, bool bom) {
        std::vector<std::byte> bytes;
        if (bom) {
            bytes.push_back(std::byte{0xFF});
            bytes.push_back(std::byte{0xFE});
        }
        for (const char ch : ascii) {
            bytes.push_back(std::byte{static_cast<unsigned char>(ch)});
            bytes.push_back(std::byte{0x00});
        }
        return bytes;
    };

    const std::vector<std::byte> three = wide("1\r\n4\r\n7\r\n", true);
    const std::vector<int32_t> ids = launcher::ParseManyLanguageIds(three);
    if (ids != std::vector<int32_t>({1, 4, 7})) {
        return fail(6, "three lines must yield three ids");
    }
    // No byte order mark: the first unit is dropped all the same, which eats the
    // leading '1' and leaves the scan starting at the following line break.
    const std::vector<std::byte> noBom = wide("1\r\n4\r\n", false);
    if (launcher::ParseManyLanguageIds(noBom) != std::vector<int32_t>({4})) {
        return fail(7, "a payload without a byte order mark must lose its first unit");
    }
    // A blank line carries no token, so it is skipped and the scan continues.
    const std::vector<std::byte> blank = wide("1\r\n\r\n7\r\n", true);
    if (launcher::ParseManyLanguageIds(blank) != std::vector<int32_t>({1, 7})) {
        return fail(8, "a blank line must be skipped, not end the list");
    }
    // Fewer than one UTF-16 unit cannot name anything.
    if (!launcher::ParseManyLanguageIds({}).empty() ||
        !launcher::ParseManyLanguageIds({std::byte{0xFF}}).empty()) {
        return fail(9, "a payload shorter than one unit must yield nothing");
    }

    // The seeded-archive pass: write the file the reference would read, reopen
    // it and run the same parser over the bytes that came back.
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "sro_language_combo_selftest";
    if (ec) {
        return fail(10, "temp directory unavailable");
    }
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    IFileManager* writer = nullptr;
    if (GFXDllCreateObject(1, &writer, gfx::fm::kDllVersion) != 0 || writer == nullptr) {
        fs::remove_all(root, ec);
        return fail(11, "cannot create a pk2 manager");
    }
    bool seeded = writer->CreateContainer((root / "Media.pk2").string().c_str(), "169841", 1) != 0;
    if (seeded) {
        const std::string path = launcher::ManyLanguagePath(0);
        const int32_t handle = writer->Create(path.c_str(), 1u);
        if (handle < 0) {
            seeded = false;
        } else {
            uint32_t written = 0;
            seeded = writer->Write(handle, three.data(), static_cast<uint32_t>(three.size()),
                                   &written) == 1 && written == three.size();
            writer->Close(handle);
        }
    }
    writer->CloseContainer();
    GFXDllReleaseObject(writer);
    if (!seeded) {
        fs::remove_all(root, ec);
        return fail(12, "cannot seed the throwaway archive");
    }

    IFileManager* reader = nullptr;
    if (GFXDllCreateObject(1, &reader, gfx::fm::kDllVersion) != 0 || reader == nullptr ||
        reader->OpenContainer((root / "Media.pk2").string().c_str(), "169841", 0) == 0) {
        if (reader != nullptr) {
            GFXDllReleaseObject(reader);
        }
        fs::remove_all(root, ec);
        return fail(13, "cannot reopen the seeded archive");
    }
    const std::string path = launcher::ManyLanguagePath(0);
    const int32_t handle = reader->Open(path.c_str(), 0x80000000, 0);
    std::vector<std::byte> read(handle >= 0 ? reader->GetFileSize(handle, nullptr) : 0);
    uint32_t got = 0;
    if (handle >= 0) {
        reader->Read(handle, read.data(), static_cast<uint32_t>(read.size()), &got);
        reader->Close(handle);
        read.resize(got);
    }
    GFXDllReleaseObject(reader);
    fs::remove_all(root, ec);
    if (handle < 0 || read != three) {
        return fail(14, "the seeded manylanguage.txt must read back byte-identical");
    }
    if (launcher::ParseManyLanguageIds(read) != std::vector<int32_t>({1, 4, 7})) {
        return fail(15, "the archive copy must parse to the same three ids");
    }
    return 0;
}

// BSClientDlg.cpp:587-616 and 1151-1176: the Korean review picture is a
// 700x340 image-only child that hides the home page button for REVIEW_TIME and
// restores it. The shipped client carries no LauncherReview.dat, so the guarded
// branch is the port and this fixture proves the constants and the gate; the
// picture itself cannot be exercised without the asset.
int CheckReviewWindow() {
    using launcher::ELauncherService;
    const auto fail = [](int code, const char* message) {
        std::printf("FAIL: %s\n", message);
        return code;
    };

    if (!launcher::UsesReviewWindow(ELauncherService::Korea)) {
        return fail(1, "the Korean service must take the review branch");
    }
    if (launcher::UsesReviewWindow(ELauncherService::Taiwan) ||
        launcher::UsesReviewWindow(ELauncherService::Vietnam) ||
        launcher::UsesReviewWindow(ELauncherService::Global) ||
        launcher::UsesReviewWindow(ELauncherService::Chinese) ||
        launcher::UsesReviewWindow(ELauncherService::Japan)) {
        return fail(2, "only Korea takes the review branch");
    }

    // BSClientDlg.cpp:593 builds the picture at (0, 0, 700, 340).
    if (launcher::kReviewWidth != 700 || launcher::kReviewHeight != 340) {
        return fail(3, "the review picture must be 700x340");
    }
    // BSClientDlg.cpp:65-69: the window id doubles as the close timer, the show
    // timer is one higher, and the two periods are 3 s and 1 h.
    if (launcher::kReviewTimerClose != 190 || launcher::kReviewTimerShow != 191) {
        return fail(4, "the review timers must be 190 and 191");
    }
    if (launcher::kReviewTimeMs != 3000 || launcher::kReviewIntervalMs != 3600000) {
        return fail(5, "the review must close after 3 s and repeat hourly");
    }
    return 0;
}

// BSClientApp.cpp:147-201 (row 8): FindModule asks a worker thread for a module
// snapshot of another process, so a wedged snapshot is abandoned after five
// seconds instead of blocking the launcher, and the module's own file name is
// compared - a renamed copy of the launcher is still recognised. This fixture
// drives the real worker on the global app object against this process: its own
// module is found, a module it does not have is not, and an invalid pid reads
// as not found. KillOtherLaunchers itself is not called, because it would
// terminate a real launcher on this machine.
int CheckSnapshotThread() {
    const auto fail = [](int code, const char* message) {
        std::printf("FAIL: %s\n", message);
        return code;
    };

    SSnapshotThread& snapshot = theApp.m_snapshot;
    // Unnamed events: the named pair is global, and a running launcher on this
    // machine already owns it.
    snapshot.request = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    snapshot.acknowledge = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    if (snapshot.request == nullptr || snapshot.acknowledge == nullptr) {
        return fail(1, "cannot create the snapshot rendezvous events");
    }
    snapshot.thread =
        reinterpret_cast<HANDLE>(_beginthread(&CBSClientApp::SnapshotThreadProc, 0, &snapshot));
    if (snapshot.thread == nullptr) {
        CloseHandle(snapshot.request);
        CloseHandle(snapshot.acknowledge);
        return fail(2, "cannot start the snapshot worker");
    }
    const auto stopWorker = [&snapshot]() {
        snapshot.stop = true;
        SetEvent(snapshot.request);
        const DWORD waited = WaitForSingleObject(snapshot.thread, 5000);
        CloseHandle(snapshot.thread);
        CloseHandle(snapshot.request);
        CloseHandle(snapshot.acknowledge);
        snapshot.thread = nullptr;
        snapshot.request = nullptr;
        snapshot.acknowledge = nullptr;
        return waited == WAIT_OBJECT_0;
    };

    char modulePath[MAX_PATH]{};
    GetModuleFileNameA(nullptr, modulePath, MAX_PATH);
    const char* slash = std::strrchr(modulePath, '\\');
    const char* ownModule = slash != nullptr ? slash + 1 : modulePath;
    const DWORD self = GetCurrentProcessId();

    if (theApp.FindModule(self, ownModule) != 1) {
        stopWorker();
        return fail(3, "this process must report its own module");
    }
    if (theApp.FindModule(self, "sro_module_that_is_not_loaded.exe") != 0) {
        stopWorker();
        return fail(4, "a module this process does not have must read as not found");
    }
    // No such process: the snapshot cannot be taken, which reads as 0.
    if (theApp.FindModule(0x3FFFFFFF, ownModule) != 0) {
        stopWorker();
        return fail(5, "an invalid pid must read as not found");
    }
    if (!stopWorker()) {
        return fail(6, "the snapshot worker must stop when asked");
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 5 && std::strcmp(argv[1], "Silkroad.exe") == 0) {
        return RunReplacerStub(argc, argv);
    }
    if (argc == 4 && std::strcmp(argv[1], "--make-svt") == 0) {
        return WriteClientVersionBlob(static_cast<uint32_t>(std::strtoul(argv[2], nullptr, 10)),
                                      std::filesystem::path(argv[3])) == 0
                   ? 0
                   : 5;
    }
    if (argc >= 3 && std::strcmp(argv[1], "--make-replace-pk") == 0) {
        return MakeReplacePackageCli(argc, argv);
    }
    if (argc != 1) {
        std::printf("usage: launcher_selftest [--make-svt <version> <path>]\n");
        return 6;
    }
    // First 16 bytes of the shipped SV.T: u32 length 8 followed by the
    // encrypted "1" block (92 79 6d 6c 69 01 b1 dc).
    const uint8_t svt[16] = {8, 0, 0, 0, 0x92, 0x79, 0x6D, 0x6C,
                             0x69, 0x01, 0xB1, 0xDC, 0, 0, 0, 0};
    uint32_t version = 0;
    if (!launcher::DecodeClientVersion(svt, sizeof(svt), version)) {
        std::printf("FAIL: DecodeClientVersion rejected the SV.T header\n");
        return 1;
    }
    std::printf("SV.T version=%u\n", version);
    if (version != 1) {
        std::printf("FAIL: expected version 1\n");
        return 2;
    }

    const uint8_t bad[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    if (launcher::DecodeClientVersion(bad, sizeof(bad), version)) {
        std::printf("FAIL: zero-length SV.T accepted\n");
        return 3;
    }

    if (const int rc = CheckGatewayCandidates(); rc != 0) {
        return 10 + rc;
    }
    if (const int rc = CheckDiskSpace(); rc != 0) {
        return 120 + rc;
    }
    if (const int rc = CheckPatchResume(); rc != 0) {
        return 130 + rc;
    }
    if (const int rc = CheckPatchResumePlan(); rc != 0) {
        return 140 + rc;
    }
    if (const int rc = CheckArticleCaptions(); rc != 0) {
        return 20 + rc;
    }
    if (const int rc = CheckArticleParser(); rc != 0) {
        return 30 + rc;
    }
    if (const int rc = CheckPngBitmap(); rc != 0) {
        return 60 + rc;
    }
    if (const int rc = CheckAssetResolution(); rc != 0) {
        return 70 + rc;
    }
    if (const int rc = CheckBackdropComposition(); rc != 0) {
        return 80 + rc;
    }
    if (const int rc = CheckLauncherConfig(); rc != 0) {
        return 90 + rc;
    }
    if (const int rc = CheckReplacer(); rc != 0) {
        return 30 + rc;
    }
    if (const int rc = CheckFileTransferImport(); rc != 0) {
        return 40 + rc;
    }
    if (const int rc = CheckReplacePackage(); rc != 0) {
        return 50 + rc;
    }
    if (const int rc = CheckLaunchFrameConfig(); rc != 0) {
        return 60 + rc;
    }
    if (const int rc = CheckPalettedScaling(); rc != 0) {
        return 100 + rc;
    }
    if (const int rc = CheckServiceIdentity(); rc != 0) {
        return 110 + rc;
    }
    if (const int rc = CheckAgreementGate(); rc != 0) {
        return 150 + rc;
    }
    if (const int rc = CheckHomePageChooser(); rc != 0) {
        return 160 + rc;
    }
    if (const int rc = CheckToolBar(); rc != 0) {
        return 170 + rc;
    }
    if (const int rc = CheckLanguageCombo(); rc != 0) {
        return 180 + rc;
    }
    if (const int rc = CheckReviewWindow(); rc != 0) {
        return 190 + rc;
    }
    if (const int rc = CheckSnapshotThread(); rc != 0) {
        return 200 + rc;
    }
    std::printf("Launcher_UnitTest passed\n");
    return 0;
}
