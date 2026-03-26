/***********************************************************************/
/*                                                                     */
/*                           Objective Caml                            */
/*                                                                     */
/*            Francois Pessaux, projet Cristal, INRIA Rocquencourt     */
/*            Pierre Weis, projet Cristal, INRIA Rocquencourt          */
/*            Jun Furuse, projet Cristal, INRIA Rocquencourt           */
/*                                                                     */
/*  Copyright 1999,2000                                                */
/*  Institut National de Recherche en Informatique et en Automatique.  */
/*  Distributed only by permission.                                    */
/*                                                                     */
/***********************************************************************/

#include "../config/config.h"
#include "compat.h"

#ifdef HAS_JPEG

#include <caml/mlvalues.h>
#include <caml/alloc.h>
#include <caml/memory.h>
#include <caml/fail.h>

#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>

/*
 * Include file for users of JPEG library.
 * You will need to have included system headers that define at least
 * the typedefs FILE and size_t before you can include jpeglib.h.
 * (stdio.h is sufficient on ANSI-conforming systems.)
 * You may also wish to include "jerror.h".
 */

#include "jpeglib.h"

/*
 * Sample routine for JPEG compression.  We assume that the target file name
 * and a compression quality factor are passed in.
 */

#ifdef DEBUG_JPEG
#  define DEBUGF(...) do{fprintf(stderr, __VA_ARGS__); fflush(stderr); }while(0)
#else
#  define DEBUGF(...) do{/*do nothing*/}while(0)
#endif

extern char jpg_error_message[JMSG_LENGTH_MAX];
struct my_error_mgr {
  struct jpeg_error_mgr pub;  /* "public" fields */

  jmp_buf setjmp_buffer;      /* for return to caller */
};
typedef struct my_error_mgr * my_error_ptr;
extern void my_error_exit (j_common_ptr);

typedef void (*jpeg_operation_fn)(void *ctx);
typedef void (*jpeg_error_cleanup_fn)(void *ctx);

static void jpeg_try_or_fail(struct my_error_mgr *jerrp,
                             jpeg_operation_fn op,
                             void *op_ctx,
                             jpeg_error_cleanup_fn on_error,
                             void *on_error_ctx)
{
  if (setjmp(jerrp->setjmp_buffer)) {
    if (on_error) on_error(on_error_ctx);
    failwith(jpg_error_message);
  }
  op(op_ctx);
}

struct jpeg_open_ctx {
  struct jpeg_compress_struct *cinfop;
  FILE *outfile;
  int image_width;
  int image_height;
  int quality;
  J_COLOR_SPACE colorspace;
  int created;
};

static void jpeg_open_op(void *ctxp)
{
  struct jpeg_open_ctx *ctx = (struct jpeg_open_ctx *)ctxp;
  jpeg_create_compress(ctx->cinfop);
  ctx->created = 1;
  jpeg_stdio_dest(ctx->cinfop, ctx->outfile);

  ctx->cinfop->image_width = ctx->image_width;
  ctx->cinfop->image_height = ctx->image_height;
  ctx->cinfop->input_components = (ctx->colorspace == JCS_RGB ? 3 : 4);
  ctx->cinfop->in_color_space = ctx->colorspace;
  jpeg_set_defaults(ctx->cinfop);
  jpeg_set_quality(ctx->cinfop, ctx->quality, TRUE);
  jpeg_start_compress(ctx->cinfop, TRUE);
}

struct jpeg_open_cleanup_ctx {
  struct jpeg_open_ctx *open_ctx;
  struct my_error_mgr *jerrp;
};

static void jpeg_open_cleanup(void *ctxp)
{
  struct jpeg_open_cleanup_ctx *ctx = (struct jpeg_open_cleanup_ctx *)ctxp;
  if (ctx->open_ctx->created) jpeg_destroy_compress(ctx->open_ctx->cinfop);
  free(ctx->open_ctx->cinfop);
  free(ctx->jerrp);
  fclose(ctx->open_ctx->outfile);
}

struct jpeg_marker_ctx {
  struct jpeg_compress_struct *cinfop;
  int code;
  const JOCTET *data;
  unsigned int len;
};

static void jpeg_write_marker_op(void *ctxp)
{
  struct jpeg_marker_ctx *ctx = (struct jpeg_marker_ctx *)ctxp;
  jpeg_write_marker(ctx->cinfop, ctx->code, ctx->data, ctx->len);
}

struct jpeg_scanline_ctx {
  struct jpeg_compress_struct *cinfop;
  JSAMPROW row[1];
};

static void jpeg_write_scanline_op(void *ctxp)
{
  struct jpeg_scanline_ctx *ctx = (struct jpeg_scanline_ctx *)ctxp;
  jpeg_write_scanlines(ctx->cinfop, ctx->row, 1);
}

struct jpeg_close_ctx {
  struct jpeg_compress_struct *cinfop;
  int complete;
};

static void jpeg_close_op(void *ctxp)
{
  struct jpeg_close_ctx *ctx = (struct jpeg_close_ctx *)ctxp;
  if (ctx->complete) {
    jpeg_finish_compress(ctx->cinfop);
  } else {
    jpeg_abort_compress(ctx->cinfop);
  }
  jpeg_destroy_compress(ctx->cinfop);
}

struct jpeg_close_cleanup_ctx {
  struct jpeg_compress_struct *cinfop;
  struct my_error_mgr *jerrp;
  FILE *outfile;
};

static void jpeg_close_cleanup(void *ctxp)
{
  struct jpeg_close_cleanup_ctx *ctx = (struct jpeg_close_cleanup_ctx *)ctxp;
  free(ctx->cinfop);
  free(ctx->jerrp);
  fclose(ctx->outfile);
}

value open_jpeg_file_for_write_colorspace( name, width, height, qual, colorspace )
     value name;
     value width;
     value height;
     value qual;
     J_COLOR_SPACE colorspace;
{
  CAMLparam0();
  CAMLlocal1(res);
  const char *filename;
  int image_height;
  int image_width;
  int quality;

  struct jpeg_compress_struct* cinfop;
  struct my_error_mgr *jerrp;
  /* More stuff */
  FILE * outfile;    /* source file */

  image_width= Int_val( width );
  image_height= Int_val( height );
  filename= String_val( name );
  quality= Int_val(qual);

  if ((outfile = fopen(filename, "wb")) == NULL) {
    failwith("failed to open jpeg file");
  }

  cinfop = malloc(sizeof (struct jpeg_compress_struct));
  jerrp = malloc(sizeof (struct my_error_mgr));
  if (cinfop == NULL || jerrp == NULL) {
    free(cinfop);
    free(jerrp);
    fclose(outfile);
    failwith("failed to allocate jpeg encoder");
  }
  cinfop->err = jpeg_std_error(&jerrp->pub);
  jerrp->pub.error_exit = my_error_exit;

  {
    struct jpeg_open_ctx op_ctx;
    struct jpeg_open_cleanup_ctx cleanup_ctx;
    op_ctx.cinfop = cinfop;
    op_ctx.outfile = outfile;
    op_ctx.image_width = image_width;
    op_ctx.image_height = image_height;
    op_ctx.quality = quality;
    op_ctx.colorspace = colorspace;
    op_ctx.created = 0;

    cleanup_ctx.open_ctx = &op_ctx;
    cleanup_ctx.jerrp = jerrp;

    jpeg_try_or_fail(jerrp, jpeg_open_op, &op_ctx,
                     jpeg_open_cleanup, &cleanup_ctx);
  }

  res = alloc_small(3,0);
  Field(res, 0) = Val_ptr(cinfop);
  Field(res, 1) = Val_ptr(outfile);
  Field(res, 2) = Val_ptr(jerrp);

  CAMLreturn(res);
}

value open_jpeg_file_for_write( name, width, height, qual )
     value name;
     value width;
     value height;
     value qual;
{
  return
    open_jpeg_file_for_write_colorspace( name, width, height, qual, JCS_RGB );
}

value open_jpeg_file_for_write_cmyk( name, width, height, qual )
     value name;
     value width;
     value height;
     value qual;
{
  return
    open_jpeg_file_for_write_colorspace( name, width, height, qual, JCS_CMYK );
}

void caml_jpeg_write_marker( value jpegh, value raw )
{
    struct jpeg_compress_struct *cinfop;
    struct my_error_mgr *jerrp;
    cinfop = (struct jpeg_compress_struct *) Ptr_val(Field( jpegh, 0 ));
    jerrp = (struct my_error_mgr *) Ptr_val(Field( jpegh, 2 ));

    // EXTERN(void) jpeg_write_marker
    // JPP((j_compress_ptr cinfo, int marker,
    // const JOCTET * dataptr, unsigned int datalen));

    {
      struct jpeg_marker_ctx ctx;
      ctx.cinfop = cinfop;
      ctx.code = Int_val(Field(raw,0));
      ctx.data = (const JOCTET*)String_val(Field(raw,1));
      ctx.len = caml_string_length(Field(raw,1));
      jpeg_try_or_fail(jerrp, jpeg_write_marker_op, &ctx, NULL, NULL);
    }
}

// You can write special markers immediately following the datastream header by
// calling jpeg_write_marker() after jpeg_start_compress() and before the first
// call to jpeg_write_scanlines().  When you do this, the markers appear after
// the SOI and the JFIF APP0 and Adobe APP14 markers (if written), but before
// all else.  Specify the marker type parameter as "JPEG_COM" for COM or
// "JPEG_APP0 + n" for APPn.  (Actually, jpeg_write_marker will let you write
// any marker type, but we don't recommend writing any other kinds of marker.)
// For example, to write a user comment string pointed to by comment_text:
//   jpeg_write_marker(cinfo, JPEG_COM, comment_text, strlen(comment_text));

value write_jpeg_scanline( jpegh, buf )
value jpegh, buf;
{
  struct jpeg_compress_struct *cinfop;
  struct my_error_mgr *jerrp;

  cinfop = (struct jpeg_compress_struct *) Ptr_val(Field( jpegh, 0 ));
  jerrp = (struct my_error_mgr *) Ptr_val(Field( jpegh, 2 ));

  {
    struct jpeg_scanline_ctx ctx;
    ctx.cinfop = cinfop;
    ctx.row[0] = Bytes_val( buf );
    jpeg_try_or_fail(jerrp, jpeg_write_scanline_op, &ctx, NULL, NULL);
  }
  return Val_unit;
}

value close_jpeg_file_for_write( jpegh )
     value jpegh;
{
  struct jpeg_compress_struct *cinfop;
  struct my_error_mgr *jerrp;
  FILE *outfile;

  DEBUGF( "closing\n");

  cinfop = (struct jpeg_compress_struct *) Ptr_val(Field( jpegh, 0 ));
  outfile = (FILE *) Ptr_val( Field( jpegh, 1 ) );
  jerrp = (struct my_error_mgr *) Ptr_val( Field( jpegh, 2 ) );

  DEBUGF("cinfop= %p outfile= %p %u %u \n",
         (void *)cinfop, (void *)outfile,
         (unsigned int)cinfop->next_scanline,
         (unsigned int)cinfop->image_height);

  {
    int complete = (cinfop->next_scanline >= cinfop->image_height);
    struct jpeg_close_ctx op_ctx = { cinfop, complete };
    struct jpeg_close_cleanup_ctx cleanup_ctx = { cinfop, jerrp, outfile };

    jpeg_try_or_fail(jerrp, jpeg_close_op, &op_ctx,
                     jpeg_close_cleanup, &cleanup_ctx);

    free(cinfop);
    free(jerrp);
    DEBUGF( "file close\n");
    fclose(outfile);

    if (!complete) failwith("jpeg output is incomplete: not enough scanlines written");
  }

  return Val_unit;
}

#else

#include <caml/mlvalues.h>
#include <caml/alloc.h>
#include <caml/memory.h>
#include <caml/fail.h>

CAMLprim value open_jpeg_file_for_write_colorspace(){ failwith("unsupported"); }
CAMLprim value open_jpeg_file_for_write(){ failwith("unsupported"); }
CAMLprim value open_jpeg_file_for_write_cmyk(){ failwith("unsupported"); }
CAMLprim value write_jpeg_scanline(){ failwith("unsupported"); }
CAMLprim value close_jpeg_file_for_write(){ failwith("unsupported"); }
CAMLprim void caml_jpeg_write_marker(){ failwith("unsupported"); }

#endif // HAS_JPEG
