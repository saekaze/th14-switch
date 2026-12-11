// Checks native/FastLzss.hpp against the original TH14 decoder (game/Lzss.cpp
// before scripts/apply_native.py, copied verbatim below) on every compressed
// entry of a th14.dat, in archive order with the dictionaries carried over,
// and on truncated and too-small-output cases.
// Usage: lzss_test path/to/th14.dat
#include "../native/FastLzss.hpp"
#include "Archive.hpp"
#include "ResourceCrypt.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace th11;
// Archive.cpp (native build) times its reads for the log and places its
// read-ahead thread.
namespace th14n { double now_ms() { return 0; } void log(const char*, ...) {} void thread_setup(int, int) {} }

static bool reference_decode(u8* dictionary, const u8* input, u32 size, u8* output, u32 capacity, u32& written) {
    u32 cursor=0,head=1;u8 mask=0x80,byte=0;written=0;
    auto bit=[&](){if(mask==0x80)byte=cursor<size?input[cursor++]:0;u32 result=bool(byte&mask);mask>>=1;if(!mask)mask=0x80;return result;};
    auto bits=[&](u32 n){u32 value=0;while(n--)value=(value<<1)|bit();return value;};
    auto put=[&](u8 value){output[written++]=value;dictionary[head]=value;head=(head+1)&8191;};
    for(;;){
        if(bit()){if(written==capacity)return false;put(bits(8));}
        else {
            const u32 offset=bits(13);if(!offset)return true;
            const u32 length=bits(4)+3;if(length>capacity-written)return false;
            for(u32 i=0;i<length;++i)put(dictionary[(offset+i)&8191]);
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) return 2;
    std::vector<u8> data;
    { std::fseek(f, 0, SEEK_END); data.resize(size_t(std::ftell(f))); std::fseek(f, 0, SEEK_SET); if (std::fread(data.data(), 1, data.size(), f) != data.size()) return 2; std::fclose(f); }
    Archive archive;
    if (!archive.open(data.data(), u32(data.size()), 14) && !archive.open(data.data(), u32(data.size()))) { std::puts("archive open failed"); return 2; }
    static u8 dict_ref[8192], dict_fast[8192];
    unsigned compared = 0, mismatches = 0; unsigned long long bytes = 0;
    const auto check = [&](const std::vector<u8>& in, u32 capacity, const char* name, const char* kind) {
        std::vector<u8> a(capacity + 1, 0xcd), b(capacity + 1, 0xcd);
        u32 wa = 0, wb = 0;
        const bool ra = reference_decode(dict_ref, in.data(), u32(in.size()), a.data(), capacity, wa);
        const bool rb = th14n::lzss_decode(dict_fast, in.data(), u32(in.size()), b.data(), capacity, wb);
        ++compared; bytes += wa;
        if (ra != rb || wa != wb || a != b || std::memcmp(dict_ref, dict_fast, sizeof dict_ref)) {
            ++mismatches; std::printf("MISMATCH %s (%s): result %d/%d written %u/%u\n", name, kind, ra, rb, wa, wb);
        }
    };
    for (const auto& e : archive.entries) {
        if (e.compressed == e.size) continue;
        u8 sum = 0; for (unsigned char c : e.name) sum = u8(sum + c);
        std::vector<u8> in(e.compressed);
        resource_crypt(data.data() + e.offset, in.data(), e.compressed, archive.archive_ciphers()[sum & 7], false);
        check(in, e.size, e.name.c_str(), "full");
        check(in, e.size / 2, e.name.c_str(), "small output");
        std::vector<u8> cut(in.begin(), in.begin() + in.size() / 3);
        check(cut, e.size, e.name.c_str(), "truncated input");
    }
    std::printf("%u decodes compared (%llu bytes), %u mismatches\n", compared, bytes, mismatches);
    return mismatches ? 1 : 0;
}
