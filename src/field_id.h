// The game's text field state id: the type hash passed to FieldState(field, id, create). It changes
// with game patches (0x64d2790860d9c7f6, 0x397c0808484b9ef3, 0x72615e88968a8b89 so far), and a stale
// one silently breaks a mod's text field, so it is read from FieldState's callers (the dialog's
// own calls load it far back; every caller that loads it close by uses the same id).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fieldid {

// The closest "mov r64, imm64" in the bytes just before a call.
inline bool Before(const uint8_t* bytes, size_t n, uint64_t& id)
{
    for (size_t i = n >= 10 ? n - 10 + 1 : 0; i-- > 0;) {
        if (bytes[i] == 0x48 && (bytes[i + 1] & 0xF8) == 0xB8) {
            std::memcpy(&id, bytes + i + 2, 8);
            return true;
        }
    }
    return false;
}

// The id most of the calls load (others reuse a register loaded further back). read(address, out,
// size) as the mods have it: the bytes before any hook. Needs two calls to agree.
template <class Read>
bool OfCalls(uint8_t* const* calls, int n, Read read, uint64_t& id)
{
    uint64_t seen[64];
    int count[64] = {};
    int kinds = 0, best = 0;
    for (int i = 0; i < n && i < 64; ++i) {
        uint8_t bytes[48];
        read(calls[i] - sizeof(bytes), bytes, sizeof(bytes));
        uint64_t one = 0;
        if (!Before(bytes, sizeof(bytes), one))
            continue;
        int k = 0;
        while (k < kinds && seen[k] != one)
            ++k;
        if (k == kinds)
            seen[kinds++] = one;
        if (++count[k] > best) {
            best = count[k];
            id = one;
        }
    }
    return best >= 2;
}

} // namespace fieldid
