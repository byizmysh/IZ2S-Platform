#ifndef IZ_SPLIT_ENGINE_PREPARE_H
#define IZ_SPLIT_ENGINE_PREPARE_H

/* The SDK assigns a new address for every code reservation. A verified
 * image can be valid but outside the reach of its data segment (E606).
 * Retry one clean placement per poll, without ever changing the checks
 * in the loader. The outer watchdog and cancellation still apply. */
enum { IZ_SPLIT_OUT_OF_REACH = 0xe606, IZ_SPLIT_PLACEMENTS = 256 };

typedef struct {
    unsigned attempts;
    bool open;
} IzSplitPreparation;

static inline uint32_t split_prepare_image(IzSplitPreparation *prep, IzFs *files,
                                          IzImage *image, const char *path,
                                          uint32_t budget, bool *complete)
{
    *complete = false;
    if (!prep->open) {
        const uint32_t rc = iz_image_begin(files, image, path, NULL);
        if (rc) return rc;
        prep->open = true;
        ++prep->attempts;
    }
    uint32_t done = 0;
    const uint32_t rc = iz_image_step(image, budget, &done);
    if (rc == IZ_SPLIT_OUT_OF_REACH && done && image->stage == IZ_IMAGE_FAILED &&
        image->reach.restricted && !files->c->poisoned && !image->pending &&
        !image->operation && !image->fs && !image->file && !image->platform_code &&
        !image->source && !image->destination && !image->mapped && !image->data &&
        !image->ready) {
        prep->open = false;
        if (prep->attempts < IZ_SPLIT_PLACEMENTS) return 0;
    }
    *complete = done != 0;
    return rc;
}

#endif
