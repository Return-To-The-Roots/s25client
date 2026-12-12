// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#define GLES_SILENCE_DEPRECATION 1
#define COREVIDEO_SILENCE_GL_DEPRECATION 1

#include "iosMetalPresenter.h"
#import <CoreFoundation/CoreFoundation.h>
#import <CoreVideo/CoreVideo.h>
#import <Metal/Metal.h>
#import <OpenGLES/EAGL.h>
#import <QuartzCore/CAEAGLLayer.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>
#import <UIKit/UIKit.h>
#include <SDL_syswm.h>
#include <SDL_video.h>
#include <cmath>
#include <cstdint>
#include <dlfcn.h>

namespace {
constexpr int kSlotCount = 3;

constexpr uint32_t kGLFramebuffer = 0x8D40u;
constexpr uint32_t kGLFramebufferBinding = 0x8CA6u;
constexpr uint32_t kGLFramebufferComplete = 0x8CD5u;
constexpr uint32_t kGLColorAttachment0 = 0x8CE0u;
constexpr uint32_t kGLTexture2D = 0x0DE1u;
constexpr uint32_t kGLTextureBinding2D = 0x8069u;
constexpr uint32_t kGLTextureMinFilter = 0x2801u;
constexpr uint32_t kGLTextureMagFilter = 0x2800u;
constexpr uint32_t kGLTextureWrapS = 0x2802u;
constexpr uint32_t kGLTextureWrapT = 0x2803u;
constexpr int32_t kGLLinear = 0x2601;
constexpr int32_t kGLClampToEdge = 0x812F;
constexpr int32_t kGLRGBA = 0x1908;
constexpr uint32_t kGLBGRA = 0x80E1u;
constexpr uint32_t kGLUnsignedByte = 0x1401u;

struct GlesProcs
{
    bool loaded = false;
    void (*genFramebuffers)(int32_t n, uint32_t* ids) = nullptr;
    void (*deleteFramebuffers)(int32_t n, const uint32_t* ids) = nullptr;
    void (*bindFramebuffer)(uint32_t target, uint32_t framebuffer) = nullptr;
    void (*framebufferTexture2D)(uint32_t target, uint32_t attachment, uint32_t textarget, uint32_t texture,
                                 int32_t level) = nullptr;
    uint32_t (*checkFramebufferStatus)(uint32_t target) = nullptr;
    void (*bindTexture)(uint32_t target, uint32_t texture) = nullptr;
    void (*texParameteri)(uint32_t target, uint32_t pname, int32_t param) = nullptr;
    void (*getIntegerv)(uint32_t pname, int32_t* data) = nullptr;

    bool ensureLoaded()
    {
        if(loaded)
            return true;
        void* lib = dlopen("/System/Library/Frameworks/OpenGLES.framework/OpenGLES", RTLD_LAZY | RTLD_LOCAL);
        if(!lib)
            return false;
        genFramebuffers = reinterpret_cast<decltype(genFramebuffers)>(dlsym(lib, "glGenFramebuffers"));
        deleteFramebuffers = reinterpret_cast<decltype(deleteFramebuffers)>(dlsym(lib, "glDeleteFramebuffers"));
        bindFramebuffer = reinterpret_cast<decltype(bindFramebuffer)>(dlsym(lib, "glBindFramebuffer"));
        framebufferTexture2D = reinterpret_cast<decltype(framebufferTexture2D)>(dlsym(lib, "glFramebufferTexture2D"));
        checkFramebufferStatus =
          reinterpret_cast<decltype(checkFramebufferStatus)>(dlsym(lib, "glCheckFramebufferStatus"));
        bindTexture = reinterpret_cast<decltype(bindTexture)>(dlsym(lib, "glBindTexture"));
        texParameteri = reinterpret_cast<decltype(texParameteri)>(dlsym(lib, "glTexParameteri"));
        getIntegerv = reinterpret_cast<decltype(getIntegerv)>(dlsym(lib, "glGetIntegerv"));
        loaded = genFramebuffers && deleteFramebuffers && bindFramebuffer && framebufferTexture2D
                 && checkFramebufferStatus && bindTexture && texParameteri && getIntegerv;
        return loaded;
    }
};

struct FrameSlot
{
    CVPixelBufferRef pixelBuffer = nullptr;
    CVOpenGLESTextureRef glesTexture = nullptr;
    CVMetalTextureRef metalTexture = nullptr;
    id<MTLTexture> mtlTexture = nil;
    uint32_t glesTexName = 0;
    uint32_t fbo = 0;
    dispatch_semaphore_t freeSem = nil;
};

struct PresenterState
{
    bool active = false;
    SDL_Window* sdlWindow = nullptr;
    __weak CAEAGLLayer* eaglLayer = nil;
    __weak EAGLContext* eaglContext = nil;
    uint32_t sdlFbo = 0;

    CAMetalLayer* metalLayer = nil;
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> commandQueue = nil;
    id<MTLRenderPipelineState> pipeline = nil;
    id<MTLSamplerState> sampler = nil;
    id<MTLCommandBuffer> lastCommandBuffer = nil;

    CVOpenGLESTextureCacheRef glesTexCache = nullptr;
    CVMetalTextureCacheRef metalTexCache = nullptr;

    FrameSlot slots[kSlotCount];
    int currentSlot = 0;
    int claimedSlot = -1;
    int width = 0;
    int height = 0;

    GlesProcs gl;
};

PresenterState g_state;

CAEAGLLayer* findEaglLayerInView(UIView* view)
{
    if(!view)
        return nil;
    if([view.layer isKindOfClass:[CAEAGLLayer class]])
        return (CAEAGLLayer*)view.layer;
    for(UIView* subview in view.subviews)
    {
        if(CAEAGLLayer* found = findEaglLayerInView(subview))
            return found;
    }
    return nil;
}

CAEAGLLayer* findEaglLayerForWindow(SDL_Window* window)
{
    if(!window)
        return nil;
    SDL_SysWMinfo wmInfo{};
    SDL_VERSION(&wmInfo.version);
    if(!SDL_GetWindowWMInfo(window, &wmInfo) || wmInfo.subsystem != SDL_SYSWM_UIKIT)
        return nil;
    UIWindow* uiWindow = wmInfo.info.uikit.window;
    if(!uiWindow)
        return nil;
    if(CAEAGLLayer* found = findEaglLayerInView(uiWindow.rootViewController.view))
        return found;
    return findEaglLayerInView(uiWindow);
}

void ensureEaglContextCurrent()
{
    EAGLContext* ctx = g_state.eaglContext;
    if(ctx && [EAGLContext currentContext] != ctx)
        [EAGLContext setCurrentContext:ctx];
}

void computeTargetPixelSize(int& outWidth, int& outHeight)
{
    CAEAGLLayer* eaglLayer = g_state.eaglLayer;
    if(eaglLayer)
    {
        const CGFloat scale = eaglLayer.contentsScale > 0 ? eaglLayer.contentsScale : 1.0;
        const int w = static_cast<int>(std::llround(eaglLayer.bounds.size.width * scale));
        const int h = static_cast<int>(std::llround(eaglLayer.bounds.size.height * scale));
        if(w > 0 && h > 0)
        {
            outWidth = w;
            outHeight = h;
            return;
        }
    }
    if(g_state.sdlWindow)
    {
        int w = 0, h = 0;
        SDL_GL_GetDrawableSize(g_state.sdlWindow, &w, &h);
        if(w > 0 && h > 0)
        {
            outWidth = w;
            outHeight = h;
            return;
        }
    }
    outWidth = 0;
    outHeight = 0;
}

void waitGpuIdle()
{
    if(g_state.lastCommandBuffer)
    {
        [g_state.lastCommandBuffer waitUntilCompleted];
        g_state.lastCommandBuffer = nil;
    }
}

void syncMetalLayerGeometry()
{
    CAEAGLLayer* eaglLayer = g_state.eaglLayer;
    CAMetalLayer* metalLayer = g_state.metalLayer;
    if(!eaglLayer || !metalLayer)
        return;

    const CGFloat scale = eaglLayer.contentsScale;
    const CGRect bounds = eaglLayer.bounds;
    if(metalLayer.contentsScale == scale && CGRectEqualToRect(metalLayer.frame, bounds))
        return;

    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    metalLayer.contentsScale = scale;
    metalLayer.frame = bounds;
    [CATransaction commit];
}

void destroySlots()
{
    waitGpuIdle();
    ensureEaglContextCurrent();

    if(g_state.gl.loaded)
        g_state.gl.bindFramebuffer(kGLFramebuffer, g_state.sdlFbo);

    // Release CPU/GL ownership of the active slot so its semaphore returns to its initial count before disposal
    if(g_state.claimedSlot >= 0 && g_state.claimedSlot < kSlotCount)
    {
        dispatch_semaphore_t claimedSem = g_state.slots[g_state.claimedSlot].freeSem;
        if(claimedSem)
            dispatch_semaphore_signal(claimedSem);
        g_state.claimedSlot = -1;
    }

    for(int i = 0; i < kSlotCount; ++i)
    {
        FrameSlot& slot = g_state.slots[i];
        if(slot.freeSem)
        {
            // Wait for any pending Metal completion handler before freeing textures and releasing the semaphore
            dispatch_semaphore_wait(slot.freeSem, DISPATCH_TIME_FOREVER);
            dispatch_semaphore_signal(slot.freeSem);
            slot.freeSem = nil;
        }
        if(slot.fbo && g_state.gl.loaded)
        {
            g_state.gl.deleteFramebuffers(1, &slot.fbo);
            slot.fbo = 0;
        }
        slot.glesTexName = 0;
        slot.mtlTexture = nil;
        if(slot.metalTexture)
        {
            CFRelease(slot.metalTexture);
            slot.metalTexture = nullptr;
        }
        if(slot.glesTexture)
        {
            CFRelease(slot.glesTexture);
            slot.glesTexture = nullptr;
        }
        if(slot.pixelBuffer)
        {
            CFRelease(slot.pixelBuffer);
            slot.pixelBuffer = nullptr;
        }
    }
    if(g_state.glesTexCache)
        CVOpenGLESTextureCacheFlush(g_state.glesTexCache, 0);
    if(g_state.metalTexCache)
        CVMetalTextureCacheFlush(g_state.metalTexCache, 0);

    g_state.width = 0;
    g_state.height = 0;
    g_state.currentSlot = 0;
}

bool createSlots(int width, int height)
{
    if(width <= 0 || height <= 0)
        return false;

    destroySlots();
    ensureEaglContextCurrent();

    int32_t prevTex = 0;
    g_state.gl.getIntegerv(kGLTextureBinding2D, &prevTex);

    NSDictionary* pbAttrs = @{
        (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
        (id)kCVPixelBufferWidthKey : @(width),
        (id)kCVPixelBufferHeightKey : @(height),
        (id)kCVPixelBufferMetalCompatibilityKey : @YES,
        (id)kCVPixelBufferOpenGLESCompatibilityKey : @YES,
        (id)kCVPixelBufferIOSurfacePropertiesKey : @{},
    };

    for(int i = 0; i < kSlotCount; ++i)
    {
        FrameSlot& slot = g_state.slots[i];
        slot.freeSem = dispatch_semaphore_create(1);

        CVReturn cvRet = CVPixelBufferCreate(kCFAllocatorDefault, static_cast<size_t>(width),
                                             static_cast<size_t>(height), kCVPixelFormatType_32BGRA,
                                             (__bridge CFDictionaryRef)pbAttrs, &slot.pixelBuffer);
        if(cvRet != kCVReturnSuccess || !slot.pixelBuffer)
        {
            g_state.gl.bindTexture(kGLTexture2D, static_cast<uint32_t>(prevTex));
            destroySlots();
            return false;
        }

        cvRet = CVOpenGLESTextureCacheCreateTextureFromImage(
          kCFAllocatorDefault, g_state.glesTexCache, slot.pixelBuffer, nullptr, kGLTexture2D, kGLRGBA, width, height,
          kGLBGRA, kGLUnsignedByte, 0, &slot.glesTexture);
        if(cvRet != kCVReturnSuccess || !slot.glesTexture)
        {
            g_state.gl.bindTexture(kGLTexture2D, static_cast<uint32_t>(prevTex));
            destroySlots();
            return false;
        }

        slot.glesTexName = CVOpenGLESTextureGetName(slot.glesTexture);
        g_state.gl.bindTexture(kGLTexture2D, slot.glesTexName);
        g_state.gl.texParameteri(kGLTexture2D, kGLTextureMinFilter, kGLLinear);
        g_state.gl.texParameteri(kGLTexture2D, kGLTextureMagFilter, kGLLinear);
        g_state.gl.texParameteri(kGLTexture2D, kGLTextureWrapS, kGLClampToEdge);
        g_state.gl.texParameteri(kGLTexture2D, kGLTextureWrapT, kGLClampToEdge);

        g_state.gl.genFramebuffers(1, &slot.fbo);
        g_state.gl.bindFramebuffer(kGLFramebuffer, slot.fbo);
        g_state.gl.framebufferTexture2D(kGLFramebuffer, kGLColorAttachment0, kGLTexture2D, slot.glesTexName, 0);
        if(g_state.gl.checkFramebufferStatus(kGLFramebuffer) != kGLFramebufferComplete)
        {
            g_state.gl.bindTexture(kGLTexture2D, static_cast<uint32_t>(prevTex));
            destroySlots();
            return false;
        }

        cvRet = CVMetalTextureCacheCreateTextureFromImage(
          kCFAllocatorDefault, g_state.metalTexCache, slot.pixelBuffer, nullptr, MTLPixelFormatBGRA8Unorm,
          static_cast<size_t>(width), static_cast<size_t>(height), 0, &slot.metalTexture);
        if(cvRet != kCVReturnSuccess || !slot.metalTexture)
        {
            g_state.gl.bindTexture(kGLTexture2D, static_cast<uint32_t>(prevTex));
            destroySlots();
            return false;
        }
        slot.mtlTexture = CVMetalTextureGetTexture(slot.metalTexture);
        if(!slot.mtlTexture)
        {
            g_state.gl.bindTexture(kGLTexture2D, static_cast<uint32_t>(prevTex));
            destroySlots();
            return false;
        }
    }

    g_state.gl.bindTexture(kGLTexture2D, static_cast<uint32_t>(prevTex));

    if(CAEAGLLayer* eaglLayer = g_state.eaglLayer)
    {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        g_state.metalLayer.contentsScale = eaglLayer.contentsScale;
        g_state.metalLayer.frame = eaglLayer.bounds;
        g_state.metalLayer.drawableSize = CGSizeMake(width, height);
        [CATransaction commit];
    }

    g_state.width = width;
    g_state.height = height;
    g_state.currentSlot = 0;

    // Claim slot 0 for CPU/GL rendering and bind its FBO as the active draw/read target
    dispatch_semaphore_wait(g_state.slots[0].freeSem, DISPATCH_TIME_FOREVER);
    g_state.claimedSlot = 0;
    g_state.gl.bindFramebuffer(kGLFramebuffer, g_state.slots[0].fbo);
    return true;
}

bool createMetalPipeline(id<MTLDevice> device)
{
    static NSString* const kShaderSource = @R"(
#include <metal_stdlib>
using namespace metal;

struct VertexOut {
    float4 position [[position]];
    float2 uv;
};

// OpenGL writes row 0 at the bottom of the CVPixelBuffer while Metal clip-space +Y is top,
// so mapping uv = pos * 0.5 + 0.5 flips bottom-up GL coordinates into Metal drawables.
vertex VertexOut rttrPresentVS(uint vid [[vertex_id]]) {
    float2 pos = float2((vid == 1) ? 3.0 : -1.0, (vid == 2) ? 3.0 : -1.0);
    VertexOut out;
    out.position = float4(pos, 0.0, 1.0);
    out.uv = pos * 0.5 + 0.5;
    return out;
}

fragment float4 rttrPresentFS(VertexOut in [[stage_in]],
                              texture2d<float> tex [[texture(0)]],
                              sampler samp [[sampler(0)]]) {
    float3 rgb = tex.sample(samp, in.uv).rgb;
    return float4(rgb, 1.0);
}
)";

    NSError* error = nil;
    id<MTLLibrary> library = [device newLibraryWithSource:kShaderSource options:nil error:&error];
    if(!library)
        return false;

    id<MTLFunction> vs = [library newFunctionWithName:@"rttrPresentVS"];
    id<MTLFunction> fs = [library newFunctionWithName:@"rttrPresentFS"];
    if(!vs || !fs)
        return false;

    MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
    desc.vertexFunction = vs;
    desc.fragmentFunction = fs;
    desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;

    g_state.pipeline = [device newRenderPipelineStateWithDescriptor:desc error:&error];
    if(!g_state.pipeline)
        return false;

    MTLSamplerDescriptor* sampDesc = [[MTLSamplerDescriptor alloc] init];
    sampDesc.minFilter = MTLSamplerMinMagFilterLinear;
    sampDesc.magFilter = MTLSamplerMinMagFilterLinear;
    sampDesc.sAddressMode = MTLSamplerAddressModeClampToEdge;
    sampDesc.tAddressMode = MTLSamplerAddressModeClampToEdge;
    g_state.sampler = [device newSamplerStateWithDescriptor:sampDesc];
    return g_state.sampler != nil;
}
} // namespace

namespace iosMetalPresenter {

bool attach(SDL_Window* window)
{
    detach();

    if(!window || !g_state.gl.ensureLoaded())
        return false;

    EAGLContext* eaglContext = [EAGLContext currentContext];
    CAEAGLLayer* eaglLayer = findEaglLayerForWindow(window);
    if(!eaglContext || !eaglLayer)
        return false;

    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    id<MTLCommandQueue> commandQueue = device ? [device newCommandQueue] : nil;
    if(!device || !commandQueue)
        return false;

    g_state.sdlWindow = window;
    g_state.eaglLayer = eaglLayer;
    g_state.eaglContext = eaglContext;
    g_state.device = device;
    g_state.commandQueue = commandQueue;

    int32_t prevFbo = 0;
    g_state.gl.getIntegerv(kGLFramebufferBinding, &prevFbo);
    g_state.sdlFbo = prevFbo > 0 ? static_cast<uint32_t>(prevFbo) : 0u;

    if(!createMetalPipeline(device))
    {
        detach();
        return false;
    }

    if(CVOpenGLESTextureCacheCreate(kCFAllocatorDefault, nullptr, eaglContext, nullptr, &g_state.glesTexCache)
         != kCVReturnSuccess
       || !g_state.glesTexCache)
    {
        detach();
        return false;
    }
    if(CVMetalTextureCacheCreate(kCFAllocatorDefault, nullptr, device, nullptr, &g_state.metalTexCache)
         != kCVReturnSuccess
       || !g_state.metalTexCache)
    {
        detach();
        return false;
    }

    CAMetalLayer* metalLayer = [CAMetalLayer layer];
    metalLayer.device = device;
    metalLayer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    metalLayer.framebufferOnly = YES;
    metalLayer.opaque = YES;
    metalLayer.contentsScale = eaglLayer.contentsScale;
    metalLayer.frame = eaglLayer.bounds;
    [eaglLayer addSublayer:metalLayer];
    g_state.metalLayer = metalLayer;

    int width = 0, height = 0;
    computeTargetPixelSize(width, height);
    if(!createSlots(width, height))
    {
        detach();
        return false;
    }

    g_state.active = true;
    return true;
}

void resize()
{
    if(!g_state.active)
        return;

    syncMetalLayerGeometry();

    int width = 0, height = 0;
    computeTargetPixelSize(width, height);
    if(width > 0 && height > 0 && (width != g_state.width || height != g_state.height))
    {
        if(!createSlots(width, height))
            detach();
    }
}

void present()
{
    if(!g_state.active)
        return;

    if(UIApplication.sharedApplication.applicationState == UIApplicationStateBackground)
        return;

    syncMetalLayerGeometry();

    const int finishedSlotIdx = g_state.currentSlot;
    FrameSlot& finishedSlot = g_state.slots[finishedSlotIdx];

    @autoreleasepool
    {
        id<CAMetalDrawable> drawable = [g_state.metalLayer nextDrawable];
        if(drawable)
        {
            id<MTLCommandBuffer> cmd = [g_state.commandQueue commandBuffer];
            MTLRenderPassDescriptor* rpd = [MTLRenderPassDescriptor renderPassDescriptor];
            rpd.colorAttachments[0].texture = drawable.texture;
            rpd.colorAttachments[0].loadAction = MTLLoadActionDontCare;
            rpd.colorAttachments[0].storeAction = MTLStoreActionStore;

            id<MTLRenderCommandEncoder> enc = cmd ? [cmd renderCommandEncoderWithDescriptor:rpd] : nil;
            if(cmd && enc)
            {
                [enc setRenderPipelineState:g_state.pipeline];
                [enc setFragmentTexture:finishedSlot.mtlTexture atIndex:0];
                [enc setFragmentSamplerState:g_state.sampler atIndex:0];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                [enc endEncoding];

                dispatch_semaphore_t doneSem = finishedSlot.freeSem;
                [cmd addCompletedHandler:^(__unused id<MTLCommandBuffer> completed) {
                  dispatch_semaphore_signal(doneSem);
                }];
                [cmd presentDrawable:drawable];
                [cmd commit];
                g_state.lastCommandBuffer = cmd;
            } else
            {
                dispatch_semaphore_signal(finishedSlot.freeSem);
            }
        } else
        {
            dispatch_semaphore_signal(finishedSlot.freeSem);
        }
    }
    g_state.claimedSlot = -1;

    int width = 0, height = 0;
    computeTargetPixelSize(width, height);
    if(width > 0 && height > 0 && (width != g_state.width || height != g_state.height))
    {
        if(!createSlots(width, height))
            detach();
        return;
    }

    const int nextSlotIdx = (finishedSlotIdx + 1) % kSlotCount;
    dispatch_semaphore_wait(g_state.slots[nextSlotIdx].freeSem, DISPATCH_TIME_FOREVER);
    g_state.claimedSlot = nextSlotIdx;
    g_state.currentSlot = nextSlotIdx;

    ensureEaglContextCurrent();
    g_state.gl.bindFramebuffer(kGLFramebuffer, g_state.slots[nextSlotIdx].fbo);
}

void waitForGpuIdle()
{
    waitGpuIdle();
}

void detach()
{
    g_state.active = false;

    destroySlots();

    if(g_state.metalLayer)
    {
        [g_state.metalLayer removeFromSuperlayer];
        g_state.metalLayer = nil;
    }
    if(g_state.metalTexCache)
    {
        CFRelease(g_state.metalTexCache);
        g_state.metalTexCache = nullptr;
    }
    if(g_state.glesTexCache)
    {
        CFRelease(g_state.glesTexCache);
        g_state.glesTexCache = nullptr;
    }
    g_state.sampler = nil;
    g_state.pipeline = nil;
    g_state.commandQueue = nil;
    g_state.device = nil;
    g_state.eaglLayer = nil;
    g_state.eaglContext = nil;
    g_state.sdlWindow = nullptr;
    g_state.sdlFbo = 0;
}

bool isActive()
{
    return g_state.active;
}

} // namespace iosMetalPresenter
