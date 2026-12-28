#pragma once
/* Keep tile hints and the launcher's IZA eligibility check identical. */
static bool split_iza_eligible(const Entry *entry)
{
    if (entry->host) return false;
    const IzAppHeader *header = &entry->h;
    if (!header->id[0] || header->repeat || !header->private_bytes) return false;
    /* Pure Vulkan apps have no native lifecycle or process-wide services. */
    if (!(header->flags & ~IZ_APP_PRIVATE_128))
        return header->version == 1 || header->version == 2;

    /* Native modules must have a known, cooperative service contract. */
    const u32 flags = IZ_APP_NATIVE | IZ_APP_AUDIO_OUT | IZ_APP_ASSETS |
        IZ_APP_ENGINE_IMAGE | IZ_APP_COOPERATIVE | IZ_APP_SB4_COMPAT;
    return header->flags == flags && header->version == 2 &&
           (!strcmp(header->id, "iztwins2") || !strcmp(header->id, "izpsx"));
}
