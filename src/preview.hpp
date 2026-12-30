#pragma once
#include "scan.hpp"
#include <memory>

namespace kaelo {
inline constexpr size_t previewInputLimit = 32 * 1024 * 1024;
inline constexpr size_t previewTextLimit = 16000;
inline constexpr size_t previewHeaderLimit = 4096;
enum class PreviewKind { Empty, Image, Pdf, Text, Archive, Audio, Binary, Error };

struct SoundSample {
    unsigned rate=0, channels=0, bits=0;
    std::vector<Byte> pcm;
    std::vector<float> levels;
    double seconds() const {
        return rate && channels && bits ? double(pcm.size()) * 8 / rate / channels / bits : 0;
    }
};

struct Preview {
    PreviewKind kind = PreviewKind::Empty;
    std::vector<Byte> rgba;
    int width = 0, height = 0;
    std::wstring text;
    int originalWidth = 0, originalHeight = 0;
    unsigned page = 0, pageCount = 1;
    std::wstring format, encoding, message;
    std::vector<Byte> header;
    SoundSample sound;
    // Only the current PDF is retained for page changes. No temporary files.
    std::shared_ptr<const std::vector<Byte>> document;
    bool truncated = false;
    bool malformed = false; // Explicit structure or checksum failure, independent of decoder availability.
};

// In-memory decoders. Run on the preview worker with COM initialized (MTA).
bool hasImageHeader(const std::vector<Byte>&);
bool previewImage(const File&, const std::vector<Byte>&, Preview&);
void previewArchive(const File&, const std::vector<Byte>&, Preview&);
void previewPdf(const File&, const std::vector<Byte>&, unsigned page, Preview&);
struct Assessment;
Preview readPreview(Reader&, const File&, unsigned page=0, Assessment* report=nullptr,
                    const std::function<bool()>& stop={});
Preview decodePreview(const File&, const std::vector<Byte>&, unsigned page=0);
std::string hexRow(const std::vector<Byte>& data, size_t offset, size_t columns);
std::string hexDump(const std::vector<Byte>& data, size_t columns);
}
