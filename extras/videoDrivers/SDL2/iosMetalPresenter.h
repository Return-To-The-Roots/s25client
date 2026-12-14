// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

struct SDL_Window;

namespace iosMetalPresenter {
/// Attach a CAMetalLayer presenter backed by triple-buffered IOSurface-shared GLES FBOs.
/// Returns false if setup fails so the caller can keep using SDL_GL_SwapWindow.
bool attach(SDL_Window* window);

/// Synchronize presenter dimensions and FBO backing storage after window resize/rotation.
void resize();

/// Submit the current GLES FBO frame through Metal/CAMetalLayer and bind the next slot's FBO.
/// The caller must finish pending OpenGL ES rendering before invoking this.
void present();

/// Wait until all queued Metal command buffers complete (safe before entering background).
void waitForGpuIdle();

/// Detach CAMetalLayer, release CoreVideo/Metal/GLES resources, and restore SDL's FBO.
void detach();

/// True while attached and actively presenting via Metal.
bool isActive();
} // namespace iosMetalPresenter
