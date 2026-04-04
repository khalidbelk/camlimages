/***********************************************************************/
/*                                                                     */
/*                             CamlImages                              */
/*                                                                     */
/*                     Jun Furuse, DaiLambda, Inc.                     */
/*                                                                     */
/*  Copyright 2024                                                     */
/*                                                                     */
/***********************************************************************/

#include "../config/config.h"
#include "compat.h"

#ifdef HAS_WEBP

#include <caml/mlvalues.h>
#include <caml/alloc.h>
#include <caml/memory.h>
#include <caml/fail.h>

#include "../include/oversized.h"

#include <string.h>
#include <stdlib.h>
#include <webp/decode.h>
#include <webp/encode.h>
#include <webp/types.h>
#include <webp/demux.h>
#include <webp/mux_types.h>

CAMLprim value camlimages_webp_get_header(value name)
{
    CAMLparam1(name);
    CAMLlocal1(res);

    FILE *infile;
    const char* filename = String_val(name);

    if ((infile = fopen(filename, "rb")) == NULL) {
        caml_failwith("failed to open webp file");
    }

    uint8_t *buffer = NULL;
    unsigned int bufsize = 0;
    unsigned int loaded = 0;
    VP8StatusCode ret;
    WebPBitstreamFeatures features;

    do {
        unsigned int new_bufsize = bufsize * 2;
        new_bufsize = new_bufsize > 256 ? new_bufsize : 256;

        uint8_t* new_buffer = (uint8_t*)malloc(new_bufsize);
        if (!new_buffer) {
            fclose(infile);
            if (buffer) { free(buffer); }
            caml_failwith("Failed to load WebP header");
        }
        memcpy((void*)new_buffer, (void*)buffer, loaded);
        if (buffer) { free(buffer); }
        buffer = new_buffer;
        bufsize = new_bufsize;
        unsigned int newly_loaded = fread(buffer + loaded, 1, bufsize - loaded, infile);
        if (newly_loaded == 0){
            fclose(infile);
            free(buffer);
            caml_failwith("Failed to load WebP header: short file");
        }
        loaded += newly_loaded;

        ret = WebPGetFeatures(buffer, loaded, &features);
    } while (ret == VP8_STATUS_NOT_ENOUGH_DATA);

    fclose(infile);
    if (buffer) { free(buffer); }

    if (ret != VP8_STATUS_OK) {
        caml_failwith("Invalid WebP header");
    }

    res = caml_alloc_tuple(5);
    Store_field(res, 0, Val_int(features.width));
    Store_field(res, 1, Val_int(features.height));
    Store_field(res, 2, Val_int(features.has_alpha));
    Store_field(res, 3, Val_int(features.has_animation));
    Store_field(res, 4, Val_int(features.format));

    CAMLreturn(res);
}

CAMLprim value camlimages_webp_read_first_frame(value name)
{
    CAMLparam1(name);
    CAMLlocal1(result);

    FILE *infile = NULL;
    uint8_t *data = NULL;
    WebPDemuxer* demux = NULL;
    WebPIterator iter;
    int have_iter = 0;

    const char* filename = String_val(name);
    infile = fopen(filename, "rb");
    if (!infile) {
        caml_failwith("failed to open webp file");
    }

    fseek(infile, 0, SEEK_END);
    long file_size = ftell(infile);
    if (file_size <= 0) {
        fclose(infile);
        caml_failwith("Failed to determine WebP file size");
    }
    size_t size = (size_t)file_size;
    fseek(infile, 0, SEEK_SET);

    data = (uint8_t*)malloc(size);
    if (!data) {
        fclose(infile);
        caml_failwith("Failed to allocate memory for WebP");
    }
    if (fread(data, 1, size, infile) != size) {
        fclose(infile);
        free(data);
        caml_failwith("Failed to read WebP file");
    }
    fclose(infile);
    infile = NULL;

    WebPBitstreamFeatures features;
    VP8StatusCode ret = WebPGetFeatures(data, size, &features);
    if (ret != VP8_STATUS_OK) {
        free(data);
        caml_failwith("Invalid WebP header");
    }

    if (oversized(features.width, features.height)) {
        free(data);
        failwith_oversized("webp");
    }
    int pixels = features.width * features.height;
    if (oversized(pixels, (features.has_alpha ? 4 : 3))) {
        free(data);
        failwith_oversized("webp");
    }

    size_t bytes_size = (size_t)pixels * (size_t)(features.has_alpha ? 4 : 3);
    result = caml_alloc_string(bytes_size);
    memset(Bytes_val(result), 0, bytes_size);

    if (features.has_animation) {
        WebPData webp_data = {data, size};
        demux = WebPDemux(&webp_data);
        if (!demux) {
            free(data);
            caml_failwith("Failed to create WebPDemux");
        }

        if (!WebPDemuxGetFrame(demux, 1, &iter)) {
            WebPDemuxDelete(demux);
            free(data);
            caml_failwith("Failed to get the first WebP frame");
        }
        have_iter = 1;

        if (features.has_alpha) {
            uint8_t* rgba = WebPDecodeRGBAInto(
                iter.fragment.bytes, iter.fragment.size,
                Bytes_val(result), bytes_size, features.width * 4
            );
            if (!rgba) {
                if (have_iter) WebPDemuxReleaseIterator(&iter);
                WebPDemuxDelete(demux);
                free(data);
                caml_failwith("Failed to decode first WebP animation frame");
            }
        } else {
            uint8_t* rgb = WebPDecodeRGBInto(
                iter.fragment.bytes, iter.fragment.size,
                Bytes_val(result), bytes_size, features.width * 3
            );
            if (!rgb) {
                if (have_iter) WebPDemuxReleaseIterator(&iter);
                WebPDemuxDelete(demux);
                free(data);
                caml_failwith("Failed to decode first WebP animation frame");
            }
        }

        if (have_iter) WebPDemuxReleaseIterator(&iter);
        WebPDemuxDelete(demux);
    } else {
        if (features.has_alpha) {
            uint8_t* rgba = WebPDecodeRGBAInto(
                data, size, Bytes_val(result), bytes_size, features.width * 4
            );
            if (!rgba) {
                free(data);
                caml_failwith("Failed to decode WebP image");
            }
        } else {
            uint8_t* rgb = WebPDecodeRGBInto(
                data, size, Bytes_val(result), bytes_size, features.width * 3
            );
            if (!rgb) {
                free(data);
                caml_failwith("Failed to decode WebP image");
            }
        }
    }

    free(data);
    CAMLreturn(result);
}

#else

CAMLprim value camlimages_webp_get_header(){ caml_failwith("unsupported"); }
CAMLprim value camlimages_webp_read_first_frame(){ caml_failwith("unsupported"); }

#endif
