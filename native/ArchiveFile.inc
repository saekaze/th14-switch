// Included into game/Archive.cpp (namespace th11) by scripts/apply_native.py.
// THA1 archives read from the file on demand: only the 16-byte header and the
// entry table are loaded at open, each entry's bytes when it is read. Same
// parsing and checks as Archive::open; the console never holds the whole
// 90 MB th14.dat in memory and the game starts without reading it first.
namespace { std::string lazy_path; void drop_prefetch(); }
bool Archive::open_file(const char* path,u32 archiveVersion){
    drop_prefetch();lazy_path.clear();
    entries.clear();source=nullptr;source_size=0;
    if(file){std::fclose(file);file=nullptr;}
    version=archiveVersion;ciphers=archive_crypt_table(archiveVersion);
    if(!ciphers||archiveVersion==75||archiveVersion==105||archiveVersion==123)return false;
    std::FILE* f=std::fopen(path,"rb");if(!f)return false;
    // A large stdio buffer: entries are read whole, one after another.
    std::setvbuf(f,nullptr,_IOFBF,1<<16);
    if(std::fseek(f,0,SEEK_END)!=0){std::fclose(f);return false;}
    const long length=std::ftell(f);
    if(length<16||length>0x7fffffffL){std::fclose(f);return false;}
    const u32 size=u32(length);
    u8 raw[16],header[16];
    if(std::fseek(f,0,SEEK_SET)!=0||std::fread(raw,1,16,f)!=16){std::fclose(f);return false;}
    resource_crypt(raw,header,16,{0x1b,0x37,16,16},false);
    if(std::memcmp(header,"THA1",4)){std::fclose(f);return false;}
    const u32 unpacked=word(header+4)-123456789u,packed=word(header+8)-987654321u,count=word(header+12)-135792468u;
    if(!count||count>100000||packed>size-16||!packed||unpacked>64*1024*1024||unpacked<count*16){std::fclose(f);return false;}
    const u32 offset=size-packed;std::vector<u8> stored(packed),encoded(packed),table(unpacked);
    if(std::fseek(f,long(offset),SEEK_SET)!=0||std::fread(stored.data(),1,packed,f)!=packed){std::fclose(f);return false;}
    resource_crypt(stored.data(),encoded.data(),packed,{0x3e,0x9b,128,packed},false);
    u32 written=0;if(!codec.decode(encoded.data(),packed,table.data(),unpacked,written)||written!=unpacked){std::fclose(f);return false;}
    u32 cursor=0;std::vector<ArchiveEntry> parsed;parsed.reserve(count);
    for(u32 i=0;i<count;++i){
        const u32 begin=cursor;while(cursor<unpacked&&table[cursor])++cursor;
        if(cursor==unpacked||cursor-begin>1024){std::fclose(f);return false;}
        ArchiveEntry e;e.name.assign(reinterpret_cast<const char*>(table.data()+begin),cursor-begin);
        cursor=begin+((cursor-begin+4)&~3u);if(cursor>unpacked||unpacked-cursor<12){std::fclose(f);return false;}
        e.offset=word(table.data()+cursor);e.size=word(table.data()+cursor+4);e.reserved=word(table.data()+cursor+8);cursor+=12;
        if(e.offset<16||e.offset>offset||e.size>64*1024*1024){std::fclose(f);return false;}
        if(!parsed.empty()){if(e.offset<parsed.back().offset){std::fclose(f);return false;}parsed.back().compressed=e.offset-parsed.back().offset;}
        parsed.push_back(std::move(e));
    }
    parsed.back().compressed=offset-parsed.back().offset;entries.swap(parsed);source_size=size;file=f;lazy_path=path;return true;
}

// Read-ahead of one large entry (title.anm, 16.8 MB stored / 46.6 MB unpacked,
// ~0.7 s of the Switch start) on a helper thread while the game loads its
// first files. The helper unpacks with its own dictionary. The game's shared
// codec keeps its dictionary between entries, so the result is only used if
// the entry does not read dictionary bytes it did not write itself (its first
// 8 KB unpack the same from a different starting dictionary); after 8 KB of
// output the dictionary holds only the entry's own bytes, and the shared one
// is set to exactly what an in-order read would have left.
namespace {
struct Prefetch {
    const Archive* owner = nullptr;
    u32 index = 0;
    ArchiveEntry entry;
    CryptParams cipher{};
    bool ok = false, unpacked = false;
    std::vector<u8> output;
    u8 dictionary[8192]{};
    std::thread worker;
    void run() {
        // Below the game threads' priority: the texture filter bands on this
        // core preempt it (Horizon does not time-slice equal priorities).
        ::th14n::thread_setup(2, 1);
        std::FILE* f = std::fopen(lazy_path.c_str(), "rb");
        if (!f) return;
        std::setvbuf(f, nullptr, _IOFBF, 1 << 16);
        std::vector<u8> stored(entry.compressed);
        const bool read = std::fseek(f, long(entry.offset), SEEK_SET) == 0 && std::fread(stored.data(), 1, stored.size(), f) == stored.size();
        std::fclose(f);
        if (!read) return;
        std::vector<u8> decoded(entry.compressed);
        resource_crypt(stored.data(), decoded.data(), entry.compressed, cipher, false);
        stored = std::vector<u8>();
        if (entry.compressed == entry.size) { output.swap(decoded); ok = true; return; }
        unpacked = true;
        output.resize(entry.size);
        u32 written = 0;
        if (!::th14n::lzss_decode(dictionary, decoded.data(), u32(decoded.size()), output.data(), entry.size, written) || written != entry.size) return;
        // Independence of the starting dictionary.
        const u32 check = std::min<u32>(entry.size, 8192 + 64);
        std::vector<u8> probe(check);
        u8 other[8192];
        std::memset(other, 0xAA, sizeof other);
        u32 probed = 0;
        ::th14n::lzss_decode(other, decoded.data(), u32(decoded.size()), probe.data(), check, probed);
        if (probed < std::min<u32>(entry.size, 8192 + 18) || std::memcmp(probe.data(), output.data(), probed) != 0) return;
        ok = true;
    }
};
Prefetch* prefetched = nullptr;
void drop_prefetch() {
    if (!prefetched) return;
    prefetched->worker.join();
    delete prefetched;
    prefetched = nullptr;
}
}
bool Archive::prefetch(const char* name) {
    if (!file || prefetched || lazy_path.empty()) return false;
    for (u32 i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (e.name != name) continue;
        if (e.size < 65536 || e.compressed > e.size || e.offset > source_size || e.compressed > source_size - e.offset) return false;
        u8 sum = 0;
        for (unsigned char c : e.name) sum = u8(sum + c);
        auto* p = new Prefetch;
        p->owner = this; p->index = i; p->entry = e; p->cipher = ciphers[sum & 7];
        p->worker = std::thread([p] { p->run(); });
        prefetched = p;
        return true;
    }
    return false;
}
bool Archive::take_prefetched(u32 index, std::vector<u8>& output) {
    if (!prefetched || prefetched->owner != this || prefetched->index != index) return false;
    const double waited = ::th14n::now_ms();
    prefetched->worker.join();
    const bool ok = prefetched->ok;
    if (ok) {
        output.swap(prefetched->output);
        if (prefetched->unpacked) std::memcpy(codec.dictionary, prefetched->dictionary, sizeof codec.dictionary);
    }
    ::th14n::log("archive: %s read ahead%s (waited %.1f ms)", prefetched->entry.name.c_str(), ok ? "" : ", not usable, read again", ::th14n::now_ms() - waited);
    delete prefetched;
    prefetched = nullptr;
    return ok;
}
