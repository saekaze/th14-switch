// Shown once the window exists, before the runtime draws its own first frame
// (it then initialises audio, fonts and the archive). Black, with "Now
// Loading..." in the corner where the game's own loading text appears.
#include "Host.hpp"
#include "Fonts.hpp"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <GLES3/gl3.h>
#include <cstdio>
#include <vector>

extern "C" void th14n_loading_frame() {
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (!window) return;
    int w = 1280, h = 720;
    th14n::drawable_size(w, h);
    // The renderer caches its GL state: put back everything changed here.
    GLint draw = 0, read = 0, viewport[4]{}; GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST), mask[4]; GLfloat clear[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw); glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_VIEWPORT, viewport); glGetBooleanv(GL_COLOR_WRITEMASK, mask); glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
    GLint texture = 0; glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glViewport(0, 0, w, h); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);

    if (TTF_Init()) {
        if (TTF_Font* font = th14n::open_ui_font(float(h) * 0.04f)) {
            SDL_Surface* text = TTF_RenderText_Blended(font, "Now Loading...", 0, SDL_Color{230, 230, 255, 255});
            SDL_Surface* rgba = text ? SDL_ConvertSurface(text, SDL_PIXELFORMAT_ABGR8888) : nullptr;
            if (rgba) {
                // A blit copies colour, not coverage: put the text on black.
                for (int yy = 0; yy < rgba->h; ++yy) {
                    auto* row = static_cast<unsigned char*>(rgba->pixels) + size_t(yy) * rgba->pitch;
                    for (int xx = 0; xx < rgba->w; ++xx) {
                        unsigned char* p = row + xx * 4;
                        for (int c = 0; c < 3; ++c) p[c] = (unsigned char)(p[c] * p[3] / 255);
                        p[3] = 255;
                    }
                }
                GLuint tex = 0, fb = 0;
                glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, rgba->pitch / 4);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rgba->w, rgba->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba->pixels);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
                glGenFramebuffers(1, &fb); glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
                glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
                // Right of centre, near the bottom (rows are top-down: flip).
                const int x = w / 2 + h * 4 / 3 / 2 - rgba->w - h / 24, y = h / 16;
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
                glBlitFramebuffer(0, 0, rgba->w, rgba->h, x, y + rgba->h, x + rgba->w, y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                glDeleteFramebuffers(1, &fb); glDeleteTextures(1, &tex);
            }
            SDL_DestroySurface(rgba); SDL_DestroySurface(text);
            TTF_CloseFont(font);
        }
        TTF_Quit();
    }
#ifndef __SWITCH__
    // Desktop check: TH14_SNAP_LOADING writes the frame to loading.ppm.
    if (SDL_getenv("TH14_SNAP_LOADING")) {
        std::vector<unsigned char> px(size_t(w) * h * 4);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        if (std::FILE* f = std::fopen("loading.ppm", "wb")) {
            std::fprintf(f, "P6\n%d %d\n255\n", w, h);
            for (int yy = h - 1; yy >= 0; --yy) for (int xx = 0; xx < w; ++xx) std::fwrite(&px[(size_t(yy) * w + xx) * 4], 1, 3, f);
            std::fclose(f);
        }
    }
#endif
    SDL_GL_SwapWindow(window);

    glBindTexture(GL_TEXTURE_2D, GLuint(texture));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw)); glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read));
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glColorMask(mask[0], mask[1], mask[2], mask[3]);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glClearColor(clear[0], clear[1], clear[2], clear[3]);
}
