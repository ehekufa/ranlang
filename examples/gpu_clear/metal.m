// Native macOS Metal adapter. Build with ARC for Objective-C objects only;
// Ran does not use an Objective-C runtime or ARC for its value types.
#import <Metal/Metal.h>
#include <stdint.h>

int64_t ran_gpu_clear(int64_t r, int64_t g, int64_t b) {
    if ((uint64_t)r > 255 || (uint64_t)g > 255 || (uint64_t)b > 255) return -1;
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device) return -2;
        MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                       width:1 height:1 mipmapped:NO];
        desc.storageMode = MTLStorageModePrivate;
        desc.usage = MTLTextureUsageRenderTarget;
        id<MTLTexture> texture = [device newTextureWithDescriptor:desc];
        id<MTLBuffer> buffer = [device newBufferWithLength:256 options:MTLResourceStorageModeShared];
        id<MTLCommandQueue> queue = [device newCommandQueue];
        if (!texture || !buffer || !queue) return -1;
        id<MTLCommandBuffer> command = [queue commandBuffer];
        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture = texture;
        pass.colorAttachments[0].loadAction = MTLLoadActionClear;
        pass.colorAttachments[0].storeAction = MTLStoreActionStore;
        pass.colorAttachments[0].clearColor = MTLClearColorMake(r / 255.0, g / 255.0, b / 255.0, 1.0);
        id<MTLRenderCommandEncoder> render = [command renderCommandEncoderWithDescriptor:pass];
        if (!render) return -1;
        [render endEncoding];
        id<MTLBlitCommandEncoder> blit = [command blitCommandEncoder];
        if (!blit) return -1;
        [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
                   sourceSize:MTLSizeMake(1, 1, 1) toBuffer:buffer destinationOffset:0
          destinationBytesPerRow:256 destinationBytesPerImage:256];
        [blit endEncoding];
        [command commit];
        [command waitUntilCompleted];
        if (command.status != MTLCommandBufferStatusCompleted) return -1;
        const uint8_t *pixel = buffer.contents;
        if (!pixel || pixel[3] != 255) return -1;
        return (int64_t)pixel[0] * 65536 + (int64_t)pixel[1] * 256 + pixel[2];
    }
}
