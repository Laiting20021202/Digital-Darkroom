#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// RGB is scene-linear sRGB D65 until the final display or file conversion.
// References passed to a callback are valid only for that synchronous call.
typedef struct DDPhoto DDPhoto;
typedef struct DDRecipe DDRecipe;
typedef double (*DDRead)(void *context, const char *key, double fallback);
typedef void (*DDWrite)(void *context, const char *key, double value);

DDPhoto *dd_photo(int width, int height);
void dd_release_photo(DDPhoto *photo);
int dd_load(DDPhoto *photo, const float *rgba, int start, int count);
DDRecipe *dd_recipe(void *context, DDRead read);
void dd_release_recipe(DDRecipe *recipe);
int dd_curve(DDRecipe *recipe, int channel, const float *xy, int count);
int dd_guide(DDRecipe *recipe, double x, double y, double bx, double by);
int dd_mask(const DDPhoto *photo, DDRecipe *recipe, int child, void *context, DDRead read,
            const float *xy, int count);

int dd_size(const DDPhoto *photo, const DDRecipe *recipe, int *width, int *height);
// Apply the same geometry to original dimensions without decoding another image.
int dd_native_size(int sourceWidth, int sourceHeight, const DDRecipe *recipe, int *width, int *height);
int dd_position(const DDPhoto *photo, const DDRecipe *recipe, int toOutput,
                double x, double y, double *u, double *v);
// Normalized, uncropped coordinates. Returns three linear source channels.
int dd_sample(const DDPhoto *photo, double x, double y, float *rgb);
int dd_band(const DDPhoto *photo, const DDRecipe *recipe, double x, double y);
// Normalized output coordinates. Writes eight HSL weights, all zero for neutrals.
int dd_band_weights(const DDPhoto *photo, const DDRecipe *recipe, double x, double y, float *weights);
int dd_adjust(const DDPhoto *photo, const DDRecipe *recipe, const char *action,
              double amount, double x, double y, void *context, DDWrite write);

// Packed RGBA for a rectangle in edited, cropped output coordinates.
int dd_preview_region(const DDPhoto *photo,const DDRecipe *recipe,int x,int y,int w,int h,uint8_t *rgba);
// Buffers hold width * count packed RGBA pixels, starting at the requested row.
int dd_preview(const DDPhoto *photo, const DDRecipe *recipe, int start, int count, uint8_t *rgba);
int dd_rows(const DDPhoto *photo, const DDRecipe *recipe, int start, int count, int hdr, float *rgba);
// Output is packed RGB, native endian. Space 0/1/2 = sRGB/Display P3/Adobe RGB.
// 8 and 16 bit apply the output transfer curve. 32 bit remains scene-linear.
int dd_encode(const float *rgba, int pixels, int space, float ceiling, int bits, void *out);

#ifdef __cplusplus
}
#endif
