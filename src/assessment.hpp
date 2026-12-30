#pragma once
#include "scan.hpp"

namespace kaelo {
enum class Health : Byte { Unchecked, Previewable, Matched, Data, Suspect, Zero, ReadError, Count };
enum class Issue : Byte { None, Empty, Extents, Header, Structure, Decode, BlankTail, OutsideSample };

struct Assessment {
    Health health = Health::Unchecked;
    Issue issue = Issue::None;
    unsigned short sampled = 0;
    Byte parts = 0, zeroParts = 0; // Bit 1: head, 2: middle, 4: tail.
    bool complete = false;         // Every logical byte examined, not a guarantee of integrity.
    unsigned sampleCrc = 0;       // Compare repeated samples, never a whole-file integrity check.
};

// prefix, if provided, starts at logical byte zero of the same file.
Assessment assessFile(Reader&, const File&, const std::function<bool()>& cancelled = {},
                      const std::vector<Byte>* prefix = nullptr);
void noteDamage(Assessment&);
std::wstring assessmentReason(const Assessment&);
std::wstring healthName(Health);
}
