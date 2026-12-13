#ifndef RAN_VK_PAM_H
#define RAN_VK_PAM_H

#include <stdint.h>
#include <stdio.h>

/* Read the 8-bit RGB_ALPHA subset of PAM. Caller frees returned pixels. */
uint8_t *rn_pam_read_rgba(FILE *f, uint32_t *width, uint32_t *height);

#endif
