#ifndef IZ2_MENU_STARTUP_SCREEN_H
#define IZ2_MENU_STARTUP_SCREEN_H

#include <vulkan/vulkan.h>
#include "library-labels.h"

static u32 present_at(IzContext *context, const u64 *commands, u64 controls, u32 epoch);

extern void iz2_startup_stage(const char *);

// Show the alpine background without waiting for the catalog or decoding artwork.
// The real menu owns the catalog and the successful-start marker.
static u32 iz2_first_page(IzContext *c,bool *shown){
    if(!c->menu_layout||!c->menu_descriptor||
       !c->controls||c->controls_bytes<MENU_TILES_AT+7u*IZ_TILE_BYTES||
       !c->arena||c->arena_bytes<65536u)return 0;
    u8 *buf=(void*)(uintptr_t)c->controls,*tmp=(void*)(uintptr_t)c->arena;
    memset(buf,0,1024);
    W(buf,112,0); // first.frag reads no tile data when the count is zero.
    iz_ounce_label(tmp,256,64,"IZ2S",45);
    iz_ounce_label(tmp+16384,256,64,"0.7.0",24);
    iz_ounce_label(tmp+32768,512,64,"Loading menu...",26);
    memcpy(buf+1024,tmp,65536);
    enum { ridge_bytes=1920*5*4 };
    _Static_assert(sizeof library_labels>=ridge_bytes && 1024+65536+ridge_bytes<=MENU_TILES_AT,"first scene bounds");
    memcpy(buf+1024+65536,library_labels+sizeof library_labels-ridge_bytes,ridge_bytes);
    iz2_startup_stage("first_page_shell");
    IzAppHeader h={0};
    h.section[SEC_VERTEX].bytes=IZ_FIRST_VERT_BYTES;
    h.section[SEC_FRAGMENT].offset=IZ_FIRST_VERT_BYTES;
    h.section[SEC_FRAGMENT].bytes=IZ_FIRST_FRAG_BYTES;
    Gpu g={0};g.layout=c->menu_layout;g.descriptor=c->menu_descriptor;
    iz2_menu_pipeline_label("first_page");
    u32 rc=pipelines(c,&h,(const u8*)iz_first_shader,&g);
    iz2_menu_pipeline_label(NULL);
    if(!rc)rc=record_draw_commands(c,&g);
    if(rc){destroy(c,&g);return 0;}
    rc=present_at(c,g.draw_commands,c->controls,0);
    if(rc){
        const u32 idle=VK(c,F_QUEUE_IDLE,c->queue,0,0,0,0,0,0,0);
        if(idle){c->poisoned=1;return idle;}
    }
    destroy(c,&g);
    *shown=!rc;
    if(*shown)iz2_startup_stage("first_page_present");
    return rc;
}

/* Show a still alpine scene on a cache miss. The rectangle-only fallback
 * below keeps a visible loading indicator if the preview is unavailable. */
u32 iz2_present_startup_screen(IzContext *c, bool *shown)
{
    *shown = false;
    if (!c->image_count || c->image_count > IZ_MAX_IMAGES) return 0;

    u32 early=iz2_first_page(c,shown);
    if(early||*shown)return early;

    static const uint8_t logo[][7] = {
        {31, 4, 4, 4, 4, 4, 31},       /* I */
        {31, 1, 2, 4, 8, 16, 31},     /* Z */
        {14, 17, 1, 2, 4, 8, 31},     /* 2 */
        {15, 16, 16, 14, 1, 1, 30},   /* S */
    };
    enum { pixel = 8, width = 1920, height = 1080 };
    VkClearRect rectangles[4 * 7 * 5 + 3];
    unsigned count = 0;
    for (unsigned letter = 0; letter < 4; ++letter) {
        for (unsigned row = 0; row < 7; ++row) {
            for (unsigned column = 0; column < 5; ++column) {
                if (!(logo[letter][row] & (16u >> column))) continue;
                rectangles[count++] = (VkClearRect) {
                    .rect = {{(width - 23 * pixel) / 2 + (int)(letter * 6 + column) * pixel,
                              height / 2 - 7 * pixel + (int)row * pixel}, {pixel, pixel}},
                    .layerCount = 1,
                };
            }
        }
    }
    for (int dot = -1; dot <= 1; ++dot) {
        rectangles[count++] = (VkClearRect) {
            .rect = {{width / 2 + 20 * dot - 3, height / 2 + 24}, {6, 6}},
            .layerCount = 1,
        };
    }
    const VkClearAttachment mark = {
        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
        .clearValue.color.float32 = {.76f, 1.f, .34f, 1.f},
    };
    u64 commands[IZ_MAX_IMAGES] = {0};
    u32 result = 0;
    for (unsigned i = 0; i < c->image_count; ++i) {
        result = command_allocate(c, &commands[i], 0);
        if (result) break;
        const VkCommandBuffer command = (VkCommandBuffer)(uintptr_t)commands[i];
        const VkCommandBufferBeginInfo begin = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
            .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        };
        result = vkBeginCommandBuffer(command, &begin);
        if (result) break;
        image_barrier(c, commands[i], c->images[i], VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 0,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        const VkRenderingAttachmentInfo color = {
            .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
            .imageView = (VkImageView)(uintptr_t)c->views[i],
            .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .clearValue.color.float32 = {.025f, .034f, .078f, 1.f},
        };
        const VkRenderingInfo rendering = {
            .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
            .renderArea.extent = {width, height},
            .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &color,
        };
        vkCmdBeginRendering(command, &rendering);
        vkCmdClearAttachments(command, 1, &mark, count, rectangles);
        vkCmdEndRendering(command);
        image_barrier(c, commands[i], c->images[i], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, 0, 0);
        result = vkEndCommandBuffer(command);
        if (result) break;
    }

    if (!result) {
        result = present_at(c, commands, c->controls, 0);
        if (result) {
            /* A failed present may still have submitted work. Do not release
             * its commands until the queue is known to be idle. */
            const u32 idle = VK(c, F_QUEUE_IDLE, c->queue, 0, 0, 0, 0, 0, 0, 0);
            if (idle) {
                c->poisoned = 1;
                return idle;
            }
        }
        *shown = result == 0;
    } else {
        /* Nothing was submitted. An unavailable splash can be skipped. */
        result = 0;
    }
    for (unsigned i = 0; i < c->image_count; ++i) {
        if (commands[i])
            CALL(c, F_FREE_COMMANDS, c->device, c->command_pool, 1, &commands[i], 0, 0, 0, 0);
    }
    return result;
}

#endif
