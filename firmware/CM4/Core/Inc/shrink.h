/**
  ******************************************************************************
  * @file    shrink.h
  * @brief   Shrink a decoded JPEG to a 160x120 grayscale slot (DESIGN.md 7.3):
  *          4:3 centre crop + area averaging of the Y (brightness) pixels,
  *          fed with the JPEG codec's MCU output as it is produced.
  *          tools/shrink.py is the Python copy used to check the result.
  ******************************************************************************
  */
#ifndef SHRINK_H
#define SHRINK_H

#include <stdint.h>

typedef enum { SHRINK_OK = 0, SHRINK_FORMAT, SHRINK_TOO_LARGE } shrink_status_t;

/* Prepare for an image (from the codec's header info): checks the format,
   computes the crop, builds xmap/ymap and clears the accumulators.
   colorspace / subsampling are the HAL JPEG_..._COLORSPACE / _SUBSAMPLING values. */
shrink_status_t shrink_begin(uint32_t width, uint32_t height,
                             uint32_t colorspace, uint32_t subsampling);

/* Add one codec output buffer (whole MCUs, in order) to the accumulators. */
void shrink_feed(const uint8_t *mcu_data, uint32_t len);

/* Write the 160x120 result (sum / count, rounded) to dst (19200 bytes). */
void shrink_finish(uint8_t *dst);

#endif /* SHRINK_H */
