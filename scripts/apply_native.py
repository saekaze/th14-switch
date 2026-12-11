#!/usr/bin/env python3
"""Native (Switch / Linux) changes to the TH14 runtime of eagler-touhou.

Each edit names the text it replaces and how often it must occur, so an
upstream change that moves the code makes this script fail loudly instead of
silently skipping an edit. Run on ports/th14/runtimes/th12 of the checkout.
"""
import sys
from pathlib import Path

root = Path(sys.argv[1])

def edit(rel, pairs):
    p = root / rel
    s = p.read_text(encoding='utf-8')
    for old, new, count in pairs:
        found = s.count(old)
        if found != count:
            sys.exit(f'{rel}: expected {count} x {old!r}, found {found}')
        s = s.replace(old, new)
    p.write_text(s, encoding='utf-8', newline='')

# Files: the browser mounts the game at /th14.dat (symlinked as /th11.dat),
# saves at /save and fonts at the root of its virtual file system. Natively the
# working directory is the game folder, and saves sit next to the data like the
# PC release (th14.cfg, scoreth14.dat, replay/).
edit('th12_web/cpp/sdl/Application.cpp', [
    ('"/save/replay/%s_%.2u.%s"', '"replay/%s_%.2u.%s"', 2),
    ('"/save/replay/%s_%.2u.rpy"', '"replay/%s_%.2u.rpy"', 1),
    ('"/save/replay/"', '"replay/"', 1),
    ('"/save/replay"', '"replay"', 3),
    ('"/save/th14.cfg"', '"th14.cfg"', 1),
    ('"/save/scoreth14.dat"', '"scoreth14.dat"', 1),
    ('mkdir("/save",0777);', '', 2),
    ('"/th11.dat"', '"th14.dat"', 1),
    # Browser draw backpressure (a GL fence per browser frame) does not exist
    # natively: vsync paces the swap.
    ('app.graphics.backend.browser_draw_backpressured()', 'false', 1),
])
# Fonts: the CP932 table is built into the binary (scripts/gen_cp932.py), and
# MS Gothic / Unifont are opened by native/Fonts.cpp, which makes Unifont
# optional and falls back to the console's Japanese font without MS Gothic.
edit('th12_web/cpp/sdl/FontDevice.cpp', [
    ('    void* codes=SDL_LoadFile("/fonts/cp932.bin",&length);\n',
     '#ifdef TH14_NATIVE_FONTS\n    void* codes=th14n::cp932_table(&length);\n#else\n    void* codes=SDL_LoadFile("/fonts/cp932.bin",&length);\n#endif\n', 1),
    ('        localized[i]=TTF_OpenFont(primary,heights[i]);\n        fallback[i]=TTF_OpenFont(secondary,heights[i]);\n'
     '        if(!localized[i]||!fallback[i]||!TTF_AddFallbackFont(localized[i],fallback[i])){\n',
     '#ifdef TH14_NATIVE_FONTS\n        if(!th14n::open_font_pair(primary,secondary,heights[i],localized[i],fallback[i])){\n#else\n'
     '        localized[i]=TTF_OpenFont(primary,heights[i]);\n        fallback[i]=TTF_OpenFont(secondary,heights[i]);\n'
     '        if(!localized[i]||!fallback[i]||!TTF_AddFallbackFont(localized[i],fallback[i])){\n#endif\n', 1),
    ('"/msgothic.ttc"', '"msgothic.ttc"', 2), ('"/unifont.otf"', '"unifont.otf"', 2),
    ('#include "FontDevice.hpp"\n', '#include "FontDevice.hpp"\n#ifdef TH14_NATIVE_FONTS\n#include "Fonts.hpp"\n#endif\n', 1),
])
edit('th12_web/cpp/sdl/PracticeUiTh14.cpp', [('"/unifont.otf"', '"unifont.otf"', 2)])
edit('th12_web/cpp/game/Localization.cpp', [('"/thcrap/', '"thcrap/', 3)])

# Music: "/music/<track>.ogg" is served from thbgm.dat (native/BgmVfs.hpp).
edit('th12_web/cpp/sdl/Th14MusicStream.hpp', [
    ('inline ma_result open_th14_music(std::string& path,const ma_decoder_config& config,ma_decoder& decoder){\n',
     'inline ma_result open_th14_music(std::string& path,const ma_decoder_config& config,ma_decoder& decoder){\n'
     '#ifdef TH14_NATIVE_BGM\n    return th14n::open_music(path,config,decoder);\n#endif\n', 1),
    ('#pragma once\n', '#pragma once\n#ifdef TH14_NATIVE_BGM\n#include "BgmVfs.hpp"\n#endif\n', 1),
])
edit('th12_web/cpp/sdl/AudioDevice.cpp', [
    ('if(!resources.read("thbgm.fmt",a.formats)){error="Missing TH11 music layout";return false;}',
     'if(!resources.read("thbgm.fmt",a.formats)){error="Missing TH11 music layout";return false;}\n#ifdef TH14_NATIVE_BGM\n    th14n::set_bgm_formats(a.formats);\n#endif\n    ', 1),
    ('void AudioDevice::prepare_formats(std::vector<u8> formats){impl->formats=std::move(formats);}',
     'void AudioDevice::prepare_formats(std::vector<u8> formats){impl->formats=std::move(formats);\n#ifdef TH14_NATIVE_BGM\n    th14n::set_bgm_formats(impl->formats);\n#endif\n}', 1),
])

# GCC rejects copy-list-initialisation here (Timer's default constructor is
# explicit); clang/emscripten accepts it. Same value either way.
edit('th12_web/cpp/game/Dialogue.cpp', [('state={};th14_text_width=0;', 'state=DialogueState{};th14_text_width=0;', 1)])
# 'packed' is a reserved word in GLSL ES 3.00; Mesa (the Switch's driver)
# rejects it where browsers accept it.
edit('portable/sdl/ResampleShader.hpp', [
    (' uvec4 packed=uvec4(', ' uvec4 packedBits=uvec4(', 1),
    ('vec4(packed)/max(', 'vec4(packedBits)/max(', 1),
])
# Present: scale the 4:3 screen surface to the window (native/Host.cpp)
# instead of a 1:1 blit into a window of the render size.
edit('portable/sdl/Renderer.cpp', [
    ('glBlitFramebuffer(0,0,s.width,s.height,0,s.height,s.width,0,GL_COLOR_BUFFER_BIT,GL_NEAREST);',
     '#ifdef TH14_NATIVE_PRESENT\nth14n_present_blit(int(s.width),int(s.height));\n#else\nglBlitFramebuffer(0,0,s.width,s.height,0,s.height,s.width,0,GL_COLOR_BUFFER_BIT,GL_NEAREST);\n#endif', 1),
    ('namespace touhou::sdl {\nnamespace {\nRenderer* active=nullptr;',
     'extern "C" void th14n_present_blit(int width,int height);\nnamespace touhou::sdl {\nnamespace {\nRenderer* active=nullptr;', 1),
])
# Pointers kept in 32-bit slots (see native/NativeCompat.hpp).
edit('th12_web/cpp/game/EclOwner.cpp', [('u32(reinterpret_cast<uintptr_t>(source.instruction))', 'th14n::ptr32(source.instruction)', 1)])
edit('th12_web/cpp/game/EclInterpreter.cpp', [('instruction=reinterpret_cast<const EclInstruction*>(uintptr_t(b));', 'instruction=static_cast<const EclInstruction*>(th14n::unptr32(b));', 1)])
edit('th12_web/cpp/game/EnemyTh14Emitter.cpp', [('emitter.transforms[at].script=u32(reinterpret_cast<uintptr_t>(name));', 'emitter.transforms[at].script=th14n::ptr32(name);', 1)])
edit('th12_web/cpp/game/BulletTh14.cpp', [('reinterpret_cast<const char*>(uintptr_t(t.script))', 'static_cast<const char*>(th14n::unptr32(t.script))', 1)])
edit('th12_web/cpp/game/ScreenDeformation.cpp', [
    ('control->reserved_418=u32(reinterpret_cast<uintptr_t>(this));', 'control->reserved_418=th14n::ptr32(this);', 1),
    ('vm->reserved_418=u32(reinterpret_cast<uintptr_t>(this));', 'vm->reserved_418=th14n::ptr32(this);', 1),
    ('reinterpret_cast<ScreenDeformation*>(uintptr_t(vm.reserved_418))', 'static_cast<ScreenDeformation*>(th14n::unptr32(vm.reserved_418))', 1),
])
edit('th12_web/cpp/game/BombController.cpp', [
    ('vm->reserved_418=u32(reinterpret_cast<uintptr_t>(this));', 'vm->reserved_418=th14n::ptr32(this);', 1),
    ('*reinterpret_cast<BombController*>(uintptr_t(vm.reserved_418))', '*static_cast<BombController*>(th14n::unptr32(vm.reserved_418))', 1),
])
# Switch controllers (native/Pad.cpp) instead of the SDL joystick: same
# button numbers as the other Touhou Switch ports, still rebindable in the
# game's Key Config; + is sent as Escape by main.cpp.
edit('th12_web/cpp/sdl/Application.cpp', [
    ('    if(app.session.title)app.session.title->controller_buttons=0;\n    if(!controller)return 0;std::array<u8,128> buttons{};\n',
     '    if(app.session.title)app.session.title->controller_buttons=0;\n'
     '#ifdef TH14_SWITCH_PAD\n    {std::array<u8,128> buttons{};i32 x=0,y=0;const u32 mask=th14n::pad_sample(buttons.data(),u32(buttons.size()),x,y);\n'
     '     if(app.session.title)app.session.title->controller_buttons=mask;\n'
     '     return controller_keys(0,buttons.data(),u32(buttons.size()),x,y,app.session.persistent_config().bytes.data());}\n#endif\n'
     '    if(!controller)return 0;std::array<u8,128> buttons{};\n', 1),
])
edit('th12_web/cpp/game/GameConfig.cpp', [
    # Default pad bindings: shot B (0), bomb A (1), focus L/ZL (2), skip R/ZR (3), pause + (4).
    ('    constexpr i16 defaults[]={0,1,2,5,-1,-1,-1,-1,-1,3};\n',
     '#ifdef TH14_SWITCH_PAD\n    constexpr i16 defaults[]={0,1,2,3,-1,-1,-1,-1,-1,4};\n#else\n    constexpr i16 defaults[]={0,1,2,5,-1,-1,-1,-1,-1,3};\n#endif\n', 1),
])
# Render size: the Switch screen is 1280x720, so TH14's own 960x720 mode is
# shown 1:1 at full height whatever the window setting in th14.cfg says.
edit('th12_web/cpp/game/GameConfig.hpp', [
    ('        const u32 mode=bytes[0x1f];\n',
     '#ifdef TH14_FIXED_RENDER_WIDTH\n        return TH14_FIXED_RENDER_WIDTH;\n#endif\n        const u32 mode=bytes[0x1f];\n', 1),
])
# LZSS: the archive decoder read one bit at a time, most of the CPU time of
# every load. Same output, dictionary and failure cases, 9 bits per read.
edit('th12_web/cpp/game/Lzss.cpp', [
    ('bool Lzss::decode(const u8* input,u32 size,u8* output,u32 capacity,u32& written) noexcept {\n',
     'bool Lzss::decode(const u8* input,u32 size,u8* output,u32 capacity,u32& written) noexcept {\n'
     '#ifdef TH14_FAST_LZSS\n    return th14n::lzss_decode(dictionary,input,size,output,capacity,written);\n#endif\n', 1),
    ('#include "Lzss.hpp"\n', '#include "Lzss.hpp"\n#ifdef TH14_FAST_LZSS\n#include "FastLzss.hpp"\n#endif\n', 1),
])
# Audio on its own thread: the mixer used to run once per frame on the game
# thread with ~0.1 s queued, so every long frame (loading, stage starts) left
# a gap in the music. Every AudioDevice method now takes one recursive lock
# and native/Host.cpp calls pump() every few milliseconds from a thread, with
# a shorter queue (lower sound effect latency).
def audio_locks():
    import re
    rel = 'th12_web/cpp/sdl/AudioDevice.cpp'
    p = root / rel
    text = p.read_text(encoding='utf-8')
    pattern = re.compile(r'^([A-Za-z_][\w:<>\*& ]*?\bAudioDevice::(\w+)\([^;{]*\)\s*(?:const)?\s*(?:noexcept)?\s*)\{', re.M)
    names = []
    def lock(m):
        names.append(m.group(2))
        if m.group(2) == 'mix': return m.group(0)
        return m.group(0) + 'TH14N_AUDIO_LOCK();'
    text, count = pattern.subn(lock, text)
    if count < 25: sys.exit(f'{rel}: only {count} AudioDevice methods found')
    p.write_text(text, encoding='utf-8', newline='')
audio_locks()
edit('th12_web/cpp/sdl/AudioDevice.cpp', [
    ('#include "AudioDevice.hpp"\n',
     '#include "AudioDevice.hpp"\n#ifdef TH14_AUDIO_THREAD\n#include <mutex>\nnamespace {\nstd::recursive_mutex th14n_audio_mutex;\n'
     '// Holds the audio lock for one AudioDevice call; calls over 20 ms are logged.\n'
     'struct Th14nAudioGuard {const char* name;double start;std::lock_guard<std::recursive_mutex> lock;\n'
     '    explicit Th14nAudioGuard(const char* n):name(n),start(th14n::now_ms()),lock(th14n_audio_mutex){}\n'
     '    ~Th14nAudioGuard(){const double t=th14n::now_ms()-start;if(t>20)th14n::log("audio %s took %.1f ms",name,t);}};\n}\n'
     '#define TH14N_AUDIO_LOCK() Th14nAudioGuard th14n_audio_guard(__func__)\n#else\n#define TH14N_AUDIO_LOCK() ((void)0)\n#endif\n', 1),
    ('    constexpr i32 target=6144;\n    if(!a.refill&&queued<4096)a.refill=true;\n',
     '#ifdef TH14_AUDIO_THREAD\n    constexpr i32 target=2048;\n    if(!a.refill&&queued<1536)a.refill=true;\n#else\n    constexpr i32 target=6144;\n    if(!a.refill&&queued<4096)a.refill=true;\n#endif\n', 1),
])
edit('th12_web/cpp/sdl/Application.cpp', [
    ('EMSCRIPTEN_KEEPALIVE void th11_audio_close(){th11::sdl::app.audio.close();}',
     'EMSCRIPTEN_KEEPALIVE void th11_audio_close(){th11::sdl::app.audio.close();}\n#ifdef TH14_AUDIO_THREAD\nEMSCRIPTEN_KEEPALIVE void th14n_audio_pump(){th11::sdl::app.audio.pump();}\n#endif', 1),
])
# th14.dat read from the SD card on demand (native/ArchiveFile.inc) instead
# of loading all 90 MB before the first frame.
edit('th12_web/cpp/game/Archive.hpp', [
    ('    bool read(u32,std::vector<u8>&);\n',
     '    bool read(u32,std::vector<u8>&);\n#ifdef TH14_LAZY_ARCHIVE\n    bool open_file(const char* path,u32 version);\n    bool prefetch(const char* name);\n    bool take_prefetched(u32 index,std::vector<u8>& output);\n    std::FILE* file=nullptr;\n#endif\n', 1),
    ('#include <string>\n', '#include <string>\n#include <cstdio>\n', 1),
])
edit('th12_web/cpp/game/Archive.cpp', [
    ('bool Archive::read(u32 index,std::vector<u8>& output){\n    output.clear();if(!source||index>=entries.size())return false;\n',
     '#ifdef TH14_LAZY_ARCHIVE\n#include "ArchiveFile.inc"\n#endif\nbool Archive::read(u32 index,std::vector<u8>& output){\n'
     '#ifdef TH14_LAZY_ARCHIVE\n    output.clear();if((!source&&!file)||index>=entries.size())return false;\n    if(take_prefetched(index,output))return true;\n#else\n'
     '    output.clear();if(!source||index>=entries.size())return false;\n#endif\n', 1),
    ('    std::vector<u8> decoded(e.compressed);resource_crypt(source+e.offset,decoded.data(),e.compressed,ciphers[sum&7],false);\n',
     '#ifdef TH14_LAZY_ARCHIVE\n    std::vector<u8> stored;const u8* from=source?source+e.offset:nullptr;\n'
     '    if(!from){stored.resize(e.compressed);if(std::fseek(file,long(e.offset),SEEK_SET)!=0||std::fread(stored.data(),1,stored.size(),file)!=stored.size())return false;from=stored.data();}\n'
     '    std::vector<u8> decoded(e.compressed);resource_crypt(from,decoded.data(),e.compressed,ciphers[sum&7],false);\n#else\n'
     '    std::vector<u8> decoded(e.compressed);resource_crypt(source+e.offset,decoded.data(),e.compressed,ciphers[sum&7],false);\n#endif\n', 1),
    ('#include <random>\n', '#include <random>\n#include <cstring>\n#include <thread>\n#if defined(TH14_FAST_LZSS) || defined(TH14_LAZY_ARCHIVE)\n#include "FastLzss.hpp"\n#endif\n', 1),
])
edit('th12_web/cpp/game/GameResources.hpp', [
    ('    bool open_archive(const u8* bytes, u32 size);\n',
     '    bool open_archive(const u8* bytes, u32 size);\n#ifdef TH14_LAZY_ARCHIVE\n    bool open_archive_file(const char* path);\n#endif\n', 1),
])
edit('th12_web/cpp/game/GameResources.cpp', [
    ('bool GameResources::has(const std::string& name) const noexcept {\n',
     '#ifdef TH14_LAZY_ARCHIVE\nbool GameResources::open_archive_file(const char* path) {\n'
     '    lookup.clear(); animations = {}; last_error.clear();\n'
     '    if (!archive.open_file(path, archive_generation)) return fail("invalid THA1 archive");\n'
     '    for (u32 i=0; i<archive.entries.size(); ++i) {\n'
     '        const auto& entry = archive.entries[i];\n'
     '        if (entry.name.empty()) { archive.entries.clear(); lookup.clear(); return fail("empty archive resource name"); }\n'
     '        lookup.emplace(entry.name, i);\n'
     '    }\n    archive.prefetch("title.anm");\n    return true;\n}\n#endif\n'
     'bool GameResources::has(const std::string& name) const noexcept {\n', 1),
])
edit('th12_web/cpp/sdl/Application.cpp', [
    ('        SDL_IOStream* io=SDL_IOFromFile("th14.dat","rb");\n',
     '#ifdef TH14_LAZY_ARCHIVE\n        if(!resources.open_archive_file("th14.dat")){error="Unable to open th14.dat";return false;}\n        return true;\n#endif\n'
     '        SDL_IOStream* io=SDL_IOFromFile("th14.dat","rb");\n', 1),
])
# A loading frame as soon as the window exists (native/LoadingScreen.cpp).
edit('th12_web/cpp/sdl/Application.cpp', [
    ('        if(!graphics.initialize(session.config.render_width(),session.config.render_height())){error=graphics.error;return false;}\n',
     '        if(!graphics.initialize(session.config.render_width(),session.config.render_height())){error=graphics.error;return false;}\n'
     '#ifdef TH14_LOADING_SCREEN\n        th14n_loading_frame();\n#endif\n', 1),
])
# Texture uploads: fast conversion loops (native/FastPixels.hpp) and the time
# of each slow upload in th14-switch.log.
edit('portable/sdl/Renderer.cpp', [
    ('  else {for(u32 y=0;y<s.height;y++)for(u32 x=0;x<s.width;x++){\n',
     '#ifdef TH14_FAST_PIXELS\n  else {if(!th14n::fast_pixels(s.format==PixelFormat::Bgra8?1:s.format==PixelFormat::Bgrx8?2:s.format==PixelFormat::Bgr8?3:0,s.data,s.pitch,s.width,s.height,pixels.data()))for(u32 y=0;y<s.height;y++)for(u32 x=0;x<s.width;x++){\n#else\n'
     '  else {for(u32 y=0;y<s.height;y++)for(u32 x=0;x<s.width;x++){\n#endif\n', 1),
    (' if(g.version!=s.version){\n  stats.uploadBytes+=s.size;',
     ' if(g.version!=s.version){\n#ifdef TH14_FAST_PIXELS\n  const double th14n_t0=th14n::now_ms();\n#endif\n  stats.uploadBytes+=s.size;', 1),
    ('  if(g.version==~0u)glTexImage2D(GL_TEXTURE_2D,0,internal,s.width,s.height,0,format,type,pixels.data());else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,s.width,s.height,format,type,pixels.data());g.version=s.version;g.rendered=false;\n',
     '#ifdef TH14_FAST_PIXELS\n  const double th14n_t1=th14n::now_ms();\n#endif\n'
     '  if(g.version==~0u)glTexImage2D(GL_TEXTURE_2D,0,internal,s.width,s.height,0,format,type,pixels.data());else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,s.width,s.height,format,type,pixels.data());g.version=s.version;g.rendered=false;\n'
     '#ifdef TH14_FAST_PIXELS\n  {const double th14n_t2=th14n::now_ms();if(th14n_t2-th14n_t0>15)th14n::log("slow upload: %ux%u format %u, convert %.1f ms, GL %.1f ms",s.width,s.height,u32(s.format),th14n_t1-th14n_t0,th14n_t2-th14n_t1);}\n#endif\n', 1),
    ('#include "Renderer.hpp"\n', '#include "Renderer.hpp"\n#ifdef TH14_FAST_PIXELS\n#include "FastPixels.hpp"\n#endif\n', 1),
])
# GL program cache (native/ProgramCache.cpp): each program variant is built
# from source once and restored from shaders.bin afterwards.
edit('portable/sdl/Renderer.cpp', [
    (' const GLuint id=glCreateProgram();\n if(!id)return 0;\n const GLuint fs=shader(GL_FRAGMENT_SHADER,source,warming&&!parallelStartupCompile);\n glAttachShader(id,vertex);glAttachShader(id,fs);glLinkProgram(id);glDeleteShader(fs);\n return id;\n',
     ' const GLuint id=glCreateProgram();\n if(!id)return 0;\n#ifdef TH14_PROGRAM_CACHE\n if(th14n::program_cache_restore(id,source))return id;\n const double th14n_started=th14n::now_ms();\n#endif\n'
     ' const GLuint fs=shader(GL_FRAGMENT_SHADER,source,warming&&!parallelStartupCompile);\n glAttachShader(id,vertex);glAttachShader(id,fs);glLinkProgram(id);glDeleteShader(fs);\n'
     '#ifdef TH14_PROGRAM_CACHE\n th14n::program_cache_store(id,source,th14n_started);\n#endif\n return id;\n', 1),
    (' vertex=shader(GL_VERTEX_SHADER,source,!parallelStartupCompile);',
     '#ifdef TH14_PROGRAM_CACHE\n th14n::program_cache_vertex(source);\n#endif\n vertex=shader(GL_VERTEX_SHADER,source,!parallelStartupCompile);', 1),
    ('#include "Renderer.hpp"\n', '#include "Renderer.hpp"\n#ifdef TH14_PROGRAM_CACHE\n#include <array>\n#include <string>\n#include <vector>\nnamespace th14n { void program_cache_vertex(const std::string&); bool program_cache_restore(GLuint,const std::string&); void program_cache_store(GLuint,const std::string&,double); bool warm_allowed(); void warm_done(size_t); void warm_phase(bool); const std::vector<std::array<unsigned,10>>& learned_program_keys(); void program_key_used(const unsigned*,bool); }\n#endif\n', 1),
])
# Program warm-up: the renderer built 41 specialised fragment programs before
# the first frame, about 0.85 s each on the Switch's driver (36 s). The states
# the game draws most are built first (native/ProgramCache.cpp: shaders.txt,
# learned while playing), then the runtime's list under a time budget; every
# other state uses the general program. Draws are counted per state for that.
edit('portable/sdl/Renderer.cpp', [
    (' State warm;for(int i=0;i<4;i++){',
     '#ifdef TH14_WARM_BRAKE\n th14n::warm_phase(true);\n'
     ' for(const auto& learned:th14n::learned_program_keys()){\n'
     '  ProgramKey key;std::copy(learned.begin(),learned.end(),key.begin());\n'
     '  if(programs.count(key)||!th14n::warm_allowed())continue;\n'
     '  const GLuint id=link_program(key);GLint linked=0;if(id)glGetProgramiv(id,GL_LINK_STATUS,&linked);\n'
     '  if(!linked){if(id)glDeleteProgram(id);continue;}\n'
     '  programs.emplace(key,program_uniforms(id));\n'
     ' }\n th14n::warm_phase(false);\n#endif\n'
     ' State warm;for(int i=0;i<4;i++){', 1),
    ('  ++stats.genericBatches;\n }else program=&it->second;\n',
     '  ++stats.genericBatches;\n#ifdef TH14_WARM_BRAKE\n  if(!warming)th14n::program_key_used(key.data(),true);\n#endif\n'
     ' }else{program=&it->second;\n#ifdef TH14_WARM_BRAKE\n  if(!warming)th14n::program_key_used(key.data(),false);\n#endif\n }\n', 1),
])
# Music preload: with the config's DirectSound bit the runtime decoded a whole
# track (~20 MB) into memory before playing it, a long stall on the SD card.
# The native build streams every track from thbgm.dat anyway.
edit('th12_web/cpp/sdl/AudioDevice.cpp', [
    ('        if(!native_direct_sound||!music_enabled)return Result::Done;\n',
     '        if(!native_direct_sound||!music_enabled)return Result::Done;\n#ifdef TH14_NATIVE_BGM\n        return Result::Done;\n#endif\n', 1),
])
# Vertex shader: the software float multiply normalised denormal mantissas
# with a loop of up to 23 steps; inlined 12 times and fully unrolled, it made
# every program link take ~0.85 s on the Switch's driver. The shift count is
# read from the exponent of float(m) instead (exact below 2^24); results are
# identical for all 2^23 denormal mantissas.
edit('portable/sdl/Shaders.hpp', [
    (' if(ea==0){ea=1;for(int i=0;i<23&&ma<0x800000u;++i){ma<<=1;--ea;}}else ma|=0x800000u;\n',
     ' if(ea==0){int s=150-int((floatBitsToUint(float(ma))>>23)&255u);ma<<=uint(s);ea=1-s;}else ma|=0x800000u;\n', 1),
    (' if(eb==0){eb=1;for(int i=0;i<23&&mb<0x800000u;++i){mb<<=1;--eb;}}else mb|=0x800000u;\n',
     ' if(eb==0){int s=150-int((floatBitsToUint(float(mb))>>23)&255u);mb<<=uint(s);eb=1-s;}else mb|=0x800000u;\n', 1),
])
# Program warm-up with a brake: if programs still build slowly, the rest of
# the warm-up is skipped (those states use the general program, as before).
edit('portable/sdl/Renderer.cpp', [
    (' if(it==programs.end()&&warming){\n',
     '#ifdef TH14_WARM_BRAKE\n if(it==programs.end()&&warming&&th14n::warm_allowed()){\n#else\n if(it==programs.end()&&warming){\n#endif\n', 1),
    (' warming=false;set_current(this);return true;\n',
     '#ifdef TH14_WARM_BRAKE\n th14n::warm_done(programs.size());\n#endif\n warming=false;set_current(this);return true;\n', 1),
])
# Half-resolution textures: below the 1280-wide mode the runtime shrinks them
# on the CPU with D3DX's triangle filter, ~170 ms per texture on the Switch
# (the 960-wide render). native/FastResample.inc computes the same sums in the
# same order, vectorised and over three cores; tests/resample_test.cpp checks
# it against the original on every such texture of th14.dat.
edit('th12_web/cpp/game/ImageResample.cpp', [
    ('#include "ImageResample.hpp"\n',
     '#include "ImageResample.hpp"\n#ifdef TH14_FAST_RESAMPLE\n#include <functional>\n'
     'namespace th14n {void parallel_ranges(unsigned count,unsigned grain,const std::function<void(unsigned,unsigned)>& body);}\n#endif\n', 1),
    ('bool ImageResample::triangle_mirror(TextureImage& out,const ImageRect& d,const TextureImage& in,const ImageRect& s,bool high_precision){return triangle_filtered(out,d,in,s,true,high_precision);}\n',
     '#ifdef TH14_FAST_RESAMPLE\n#include "FastResample.inc"\n#endif\n'
     'bool ImageResample::triangle_mirror(TextureImage& out,const ImageRect& d,const TextureImage& in,const ImageRect& s,bool high_precision){\n'
     '#ifdef TH14_FAST_RESAMPLE\n    if(!th14n_resample_reference)return th14n_triangle_mirror_fast(out,d,in,s,high_precision);\n#endif\n'
     '    return triangle_filtered(out,d,in,s,true,high_precision);}\n', 1),
])
edit('th12_web/cpp/game/TextureImage.cpp', [
    ('        if(!ImageResample::triangle_mirror(filtered,{0,0,i32(pw),i32(ph)},input,{0,0,i32(input.width),i32(input.height)},high_precision))return reject("half-resolution image filter failed");\n',
     '#ifdef TH14_FAST_RESAMPLE\n        const double th14n_t0=th14n::now_ms();\n#endif\n'
     '        if(!ImageResample::triangle_mirror(filtered,{0,0,i32(pw),i32(ph)},input,{0,0,i32(input.width),i32(input.height)},high_precision))return reject("half-resolution image filter failed");\n'
     '#ifdef TH14_FAST_RESAMPLE\n        {const double th14n_ms=th14n::now_ms()-th14n_t0;if(th14n_ms>12)th14n::log("texture filter: %ux%u to %ux%u in %.1f ms",input.width,input.height,pw,ph,th14n_ms);}\n#endif\n', 1),
])
# Swap timing for the frame statistics in th14-switch.log (main.cpp).
edit('portable/sdl/Renderer.cpp', [
    ('SDL_GL_SwapWindow(window);',
     '\n#ifdef TH14_NATIVE_PRESENT\n{const double th14n_swap_begin=emscripten_get_now();SDL_GL_SwapWindow(window);th14n_swap_time(emscripten_get_now()-th14n_swap_begin);}\n#else\nSDL_GL_SwapWindow(window);\n#endif\n', 1),
    ('extern "C" void th14n_present_blit(int width,int height);\n',
     'extern "C" void th14n_present_blit(int width,int height);\nextern "C" void th14n_swap_time(double milliseconds);\n', 1),
])
# Archive timing: entries whose read, decryption and decompression take
# long are listed in th14-switch.log with the split.
edit('th12_web/cpp/game/Archive.cpp', [
    ('    std::vector<u8> stored;const u8* from=source?source+e.offset:nullptr;\n',
     '    const double th14n_t0=::th14n::now_ms();\n    std::vector<u8> stored;const u8* from=source?source+e.offset:nullptr;\n', 1),
    ('    std::vector<u8> decoded(e.compressed);resource_crypt(from,decoded.data(),e.compressed,ciphers[sum&7],false);\n#else\n',
     '    const double th14n_t1=::th14n::now_ms();\n    std::vector<u8> decoded(e.compressed);resource_crypt(from,decoded.data(),e.compressed,ciphers[sum&7],false);\n    const double th14n_t2=::th14n::now_ms();\n#else\n', 1),
    ('    if(!codec.decode(decoded.data(),decoded.size(),output.data(),output.size(),written)||written!=e.size){output.clear();return false;}\n    return true;\n}\n',
     '    if(!codec.decode(decoded.data(),decoded.size(),output.data(),output.size(),written)||written!=e.size){output.clear();return false;}\n'
     '#ifdef TH14_LAZY_ARCHIVE\n    {const double th14n_t3=::th14n::now_ms();if(th14n_t3-th14n_t0>25)::th14n::log("archive: %s (%u bytes, %u stored) read %.1f ms, decrypt %.1f ms, unpack %.1f ms",e.name.c_str(),e.size,e.compressed,th14n_t1-th14n_t0,th14n_t2-th14n_t1,th14n_t3-th14n_t2);}\n#endif\n'
     '    return true;\n}\n', 1),
])
# Saves: the runtime writes path.tmp and renames it over the old file. The
# Switch's SD card file system does not replace an existing file on rename,
# so every save after the first failed, and a failed save stops the game
# (saving a replay, for one). The old file is removed first.
edit('th12_web/cpp/sdl/Application.cpp', [
    ('        if(!written||!closed||std::rename(temporary.c_str(),path.c_str())!=0){error="Unable to finish save file";return false;}return true;\n',
     '        if(written&&closed)std::remove(path.c_str());\n'
     '        if(!written||!closed||std::rename(temporary.c_str(),path.c_str())!=0){error="Unable to finish save file";return false;}return true;\n', 1),
])
print('native edits applied')
