#ifndef PHOBOS_SCREENSHOT_H
#define PHOBOS_SCREENSHOT_H

/* Saves the current framebuffer as a 24-bit BMP file.
 * Returns 0 on success, -1 for invalid arguments or a missing framebuffer,
 * -2 when the temporary buffer cannot be allocated and -3 on a write error. */
int screenshot_save(const char *path);

/* Writes an unused SNAPnnnn.BMP name to path_out and saves the screenshot.
 * capacity must be large enough for at least 14 characters. */
int screenshot_save_auto(char *path_out, unsigned capacity);

/* Size of a screenshot for the current screen resolution in bytes. */
unsigned screenshot_file_size(void);

#endif
