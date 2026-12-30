/* The part of Chancel that opens movies the built-in player can't play (ProRes, HEVC, Photo-JPEG, Animation and others) and puts the
   result together again as MP4, or as Matroska when the picture is see-through. It uses FFmpeg's libraries (LGPL 2.1 or later) and runs
   as WebAssembly in a worker of a sandboxed page: it can only see the one file it is given. movie-worker.js drives it; build.sh builds it. */
#include <emscripten.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/display.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>

EM_JS(int, js_read, (double pos, uint8_t *p, int n), { return Module.cxRead(pos, p, n); });
EM_JS(void, js_write, (double pos, const uint8_t *p, int n), { Module.cxWrite(pos, p, n); });

/* ---- Reading: the file stays where it is and is read piece by piece ---- */
typedef struct { int64_t pos, size; } Src;
typedef struct { AVFormatContext *f; AVIOContext *io; Src s; } In;
static int64_t fsize;
static int rd(void *o, uint8_t *p, int n) { Src *s = o; if (s->pos >= s->size) return AVERROR_EOF; if (n > s->size - s->pos) n = s->size - s->pos; n = js_read((double)s->pos, p, n); if (n <= 0) return AVERROR(EIO); s->pos += n; return n; }
static int64_t sk(void *o, int64_t to, int w) { Src *s = o; w &= ~AVSEEK_FORCE; if (w == AVSEEK_SIZE) return s->size; if (w == SEEK_CUR) to += s->pos; else if (w == SEEK_END) to += s->size; if (to < 0) return AVERROR(EINVAL); return s->pos = to; }
static int in_open(In *i) {
  i->s.pos = 0; i->s.size = fsize; uint8_t *b = av_malloc(1 << 18); i->io = avio_alloc_context(b, 1 << 18, 0, &i->s, rd, NULL, sk); i->f = avformat_alloc_context(); if (!b || !i->io || !i->f) return AVERROR(ENOMEM);
  i->f->pb = i->io; i->f->flags |= AVFMT_FLAG_CUSTOM_IO; int r = avformat_open_input(&i->f, "", NULL, NULL); return r < 0 ? r : 0;
}

/* ---- What is in it ---- */
static In V, A; static int vi = -1, ai = -1, W, H, alpha, inter; static AVCodecContext *vd, *ad; static AVFrame *fr; static AVPacket *pk; static struct SwsContext *sws; static uint8_t *pic[4]; static int ls[4]; static char info[2048];
static int cmat, cprim, ctrc; static AVRational vtb, fps;
static int dec(In *i, int s, AVCodecContext **c) {
  const AVCodec *k = avcodec_find_decoder(i->f->streams[s]->codecpar->codec_id); if (!k) return AVERROR_DECODER_NOT_FOUND; avcodec_free_context(c); *c = avcodec_alloc_context3(k);
  avcodec_parameters_to_context(*c, i->f->streams[s]->codecpar); (*c)->pkt_timebase = i->f->streams[s]->time_base; (*c)->thread_count = 1; return avcodec_open2(*c, k, NULL);
}
static double angle(const AVStream *s) { const AVPacketSideData *d = av_packet_side_data_get(s->codecpar->coded_side_data, s->codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX); return d && d->size >= 36 ? av_display_rotation_get((int32_t *)d->data) : 0; }
/* Opens the file and describes it as JSON. An empty answer means that it isn't a movie this can read. */
EMSCRIPTEN_KEEPALIVE const char *cx_open(double size) {
  av_log_set_level(AV_LOG_QUIET); fsize = (int64_t)size; info[0] = 0; fr = av_frame_alloc(); pk = av_packet_alloc(); if (in_open(&V) < 0) return info; avformat_find_stream_info(V.f, NULL);
  int any = -1; for (unsigned n = 0; n < V.f->nb_streams; n++) { AVStream *s = V.f->streams[n]; AVCodecParameters *p = s->codecpar; if (s->disposition & AV_DISPOSITION_ATTACHED_PIC) continue;
    if (p->codec_type == AVMEDIA_TYPE_VIDEO && p->width > 0) { if (any < 0) any = n; if (vi < 0 && dec(&V, n, &vd) >= 0) vi = n; } else if (p->codec_type == AVMEDIA_TYPE_AUDIO && ai < 0 && avcodec_find_decoder(p->codec_id)) ai = n; }
  int i = vi >= 0 ? vi : any; if (i < 0) return info; AVStream *s = V.f->streams[i]; AVCodecParameters *p = s->codecpar; vtb = s->time_base; const AVCodecDescriptor *cd = avcodec_descriptor_get(p->codec_id); const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(p->format);
  for (unsigned n = 0; n < V.f->nb_streams; n++) if ((int)n != i) V.f->streams[n]->discard = AVDISCARD_ALL;
  fps = av_guess_frame_rate(V.f, s, NULL); if (fps.num <= 0 || fps.den <= 0 || av_q2d(fps) > 240) fps = (AVRational){30, 1};
  double w = p->width, h = p->height; AVRational sar = av_guess_sample_aspect_ratio(V.f, s, NULL); if (sar.num > 0 && sar.den > 0) { double q = av_q2d(sar); if (q > .2 && q < 5) w *= q; }
  double big = FFMAX(w, h) / 3840, small = FFMIN(w, h) / 2160, k = FFMAX(1, FFMAX(big, small)); W = FFMAX(16, (int)lrint(w / k / 2) * 2); H = FFMAX(16, (int)lrint(h / k / 2) * 2);
  alpha = d && (d->flags & AV_PIX_FMT_FLAG_ALPHA) ? 1 : 0; double du = s->duration > 0 ? s->duration * av_q2d(vtb) : V.f->duration > 0 ? V.f->duration / 1e6 : 0; int64_t n = avformat_index_get_entries_count(s); if (n < 2) n = s->nb_frames > 0 ? s->nb_frames : (int64_t)(du * av_q2d(fps));
  char tag[5] = {0}; for (int q = 0; q < 4; q++) { int c = p->codec_tag >> (8 * q) & 255; tag[q] = c > 32 && c < 127 && c != '"' && c != '\\' ? c : '.'; }
  snprintf(info, sizeof info, "{\"ok\":%d,\"codec\":\"%s\",\"tag\":\"%s\",\"w\":%d,\"h\":%d,\"fps\":%.4f,\"dur\":%.4f,\"frames\":%.0f,\"alpha\":%d,\"sound\":%d,\"intra\":%d}", vi >= 0, cd ? cd->name : "", tag, W, H, av_q2d(fps), du, (double)n, alpha, ai >= 0, cd && (cd->props & AV_CODEC_PROP_INTRA_ONLY) ? 1 : 0); return info;
}
/* Where the work can be cut: the times of the pictures that stand on their own, at least "every" pictures apart. */
static double *cuts; static int ncut;
EMSCRIPTEN_KEEPALIVE double *cx_cuts(int every) {
  AVStream *s = V.f->streams[vi]; int n = avformat_index_get_entries_count(s), last = -(1 << 30); free(cuts); cuts = malloc(sizeof(double) * (n + 2)); ncut = 0;
  for (int i = 0; i < n; i++) { const AVIndexEntry *e = avformat_index_get_entry(s, i); if ((e->flags & AVINDEX_KEYFRAME) && !(e->flags & AVINDEX_DISCARD_FRAME) && i - last >= every) { cuts[ncut++] = (double)e->timestamp; last = i; } } return cuts;
}
EMSCRIPTEN_KEEPALIVE int cx_ncuts(void) { return ncut; }

/* ---- Pictures: one stretch at a time, each picture as 4:2:0 with 8 bits ---- */
static int64_t from, to, first, stop; static int eof;
/* A stretch goes from one of the cuts up to the next one (NAN: from the start, up to the end). Pictures that belong to a neighbour are left out, so stretches can be read in any order, by several workers. */
EMSCRIPTEN_KEEPALIVE int cx_part(double a, double b) {
  from = isnan(a) ? AV_NOPTS_VALUE : (int64_t)a; to = isnan(b) ? AV_NOPTS_VALUE : (int64_t)b; first = AV_NOPTS_VALUE; stop = AV_NOPTS_VALUE; eof = 0; avcodec_flush_buffers(vd); if (from == AV_NOPTS_VALUE) return 0;
  return av_seek_frame(V.f, vi, from, AVSEEK_FLAG_BACKWARD);
}
static int feed(void) {
  for (;;) { int r = av_read_frame(V.f, pk); if (r < 0) { eof = 1; return avcodec_send_packet(vd, NULL); } if (pk->stream_index != vi) { av_packet_unref(pk); continue; }
    int64_t d = pk->dts != AV_NOPTS_VALUE ? pk->dts : pk->pts, p = pk->pts != AV_NOPTS_VALUE ? pk->pts : d; if (from != AV_NOPTS_VALUE && first == AV_NOPTS_VALUE) { if (d < from) { av_packet_unref(pk); continue; } first = p; }
    if (to != AV_NOPTS_VALUE && stop == AV_NOPTS_VALUE && d >= to) { stop = p; const AVCodecDescriptor *c = avcodec_descriptor_get(vd->codec_id); if (c && (c->props & AV_CODEC_PROP_INTRA_ONLY)) { av_packet_unref(pk); eof = 1; return avcodec_send_packet(vd, NULL); } }
    r = avcodec_send_packet(vd, pk); av_packet_unref(pk); if (r == AVERROR(EAGAIN) || r == AVERROR(ENOMEM)) return r; return 0; }
}
/* Lines of two moments mixed together (interlaced video) show as a comb where something moves. Only there a line is made from its neighbours. */
static void uncomb(uint8_t *p, int l, int w, int h) { for (int y = 1; y < h - 1; y += 2) { uint8_t *a = p + (y - 1) * l, *b = p + y * l, *c = p + (y + 1) * l; for (int x = 0; x < w; x++) { int u = a[x] - b[x], v = c[x] - b[x]; if ((u > 9 && v > 9) || (u < -9 && v < -9)) b[x] = (a[x] + c[x] + 1) >> 1; } } }
static int draw(void) {
  enum AVPixelFormat in = fr->format; int full = fr->color_range == AVCOL_RANGE_JPEG; const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(in); if (!d) return -1; int rgb = !!(d->flags & AV_PIX_FMT_FLAG_RGB) || (d->flags & AV_PIX_FMT_FLAG_PAL);
  switch (in) { case AV_PIX_FMT_YUVJ420P: in = AV_PIX_FMT_YUV420P; full = 1; break; case AV_PIX_FMT_YUVJ422P: in = AV_PIX_FMT_YUV422P; full = 1; break; case AV_PIX_FMT_YUVJ444P: in = AV_PIX_FMT_YUV444P; full = 1; break; case AV_PIX_FMT_YUVJ440P: in = AV_PIX_FMT_YUV440P; full = 1; break; case AV_PIX_FMT_YUVJ411P: in = AV_PIX_FMT_YUV411P; full = 1; break; default: break; }
  int hd = FFMIN(W, H) >= 720, m = fr->colorspace, p = fr->color_primaries, t = fr->color_trc; if (rgb || m == AVCOL_SPC_UNSPECIFIED || m == AVCOL_SPC_RGB || m == AVCOL_SPC_RESERVED) m = rgb || hd ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M; if (m == AVCOL_SPC_BT470BG) m = AVCOL_SPC_SMPTE170M;
  if (p == AVCOL_PRI_UNSPECIFIED || p == AVCOL_PRI_RESERVED) p = m == AVCOL_SPC_SMPTE170M ? AVCOL_PRI_SMPTE170M : AVCOL_PRI_BT709; if (t == AVCOL_TRC_UNSPECIFIED || t == AVCOL_TRC_RESERVED) t = AVCOL_TRC_BT709; cmat = m; cprim = p; ctrc = t;
  if (!pic[0]) { for (int i = 0; i < 4; i++) { int c = i == 1 || i == 2; ls[i] = FFALIGN(c ? W / 2 : W, 32); if (i < 3 || alpha) { pic[i] = av_mallocz(ls[i] * (c ? H / 2 : H) + 64); if (!pic[i]) return AVERROR(ENOMEM); } } }
  int same = fr->width == W && fr->height == H; sws = sws_getCachedContext(sws, fr->width, fr->height, in, W, H, alpha ? AV_PIX_FMT_YUVA420P : AV_PIX_FMT_YUV420P, same ? SWS_BILINEAR : SWS_BICUBIC | SWS_ACCURATE_RND, NULL, NULL, NULL); if (!sws) return -1;
  const int *co = sws_getCoefficients(m == AVCOL_SPC_SMPTE170M ? SWS_CS_ITU601 : m == AVCOL_SPC_BT2020_NCL ? SWS_CS_BT2020 : SWS_CS_ITU709); sws_setColorspaceDetails(sws, co, rgb || full, co, 0, 0, 1 << 16, 1 << 16);
  int r = sws_scale(sws, (const uint8_t *const *)fr->data, fr->linesize, 0, fr->height, pic, ls); inter = !!(fr->flags & AV_FRAME_FLAG_INTERLACED); if (inter && same) uncomb(pic[0], ls[0], W, H); return r < 0 ? r : 0;
}
static double now;
/* Makes the next picture. 1: there is one, 0: this stretch is done, below 0: something is wrong. Damaged pictures are skipped. */
EMSCRIPTEN_KEEPALIVE int cx_next(void) {
  for (int bad = 0; bad < 500;) { int r = avcodec_receive_frame(vd, fr);
    if (r == AVERROR(EAGAIN)) { if (eof) return 0; r = feed(); if (r < 0 && r != AVERROR_EOF) bad++; continue; } if (r == AVERROR_EOF) return 0; if (r == AVERROR(ENOMEM)) return r; if (r < 0) { bad++; continue; }
    int64_t t = fr->best_effort_timestamp; if (first != AV_NOPTS_VALUE && t < first) { av_frame_unref(fr); continue; } if (stop != AV_NOPTS_VALUE && t >= stop) { av_frame_unref(fr); return 0; }
    r = draw(); av_frame_unref(fr); if (r == AVERROR(ENOMEM)) return r; if (r < 0) { bad++; continue; } now = t == AV_NOPTS_VALUE ? NAN : t * av_q2d(vtb) * 1e6; return 1; }
  return -1;
}
EMSCRIPTEN_KEEPALIVE double cx_time(void) { return now; }
EMSCRIPTEN_KEEPALIVE uint8_t *cx_plane(int i) { return pic[i]; }
EMSCRIPTEN_KEEPALIVE int cx_stride(int i) { return ls[i]; }
EMSCRIPTEN_KEEPALIVE const char *cx_colour(int k) { const char *s = k == 0 ? av_color_space_name(cmat) : k == 1 ? av_color_primaries_name(cprim) : av_color_transfer_name(ctrc); return s ? s : ""; }
/* Is any of the picture see-through? Many files have room for it and never use it. */
EMSCRIPTEN_KEEPALIVE int cx_clear(void) { if (!pic[3]) return 0; int n = 0; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (pic[3][y * ls[3] + x] < 250 && ++n > W * H / 20000) return 1; return 0; }

/* ---- Writing ---- */
static AVFormatContext *of; static int64_t opos; static AVStream *ov, *oa; static AVCodecContext *ae; static AVFrame *af; static AVPacket *ap; static SwrContext *swr; static AVAudioFifo *fifo; static int64_t asent, agot, at0; static int adone, aeof;
static int wr(void *o, const uint8_t *p, int n) { js_write((double)opos, p, n); opos += n; return n; }
static int64_t osize; static int64_t wsk(void *o, int64_t t, int w) { if (opos > osize) osize = opos; w &= ~AVSEEK_FORCE; if (w == AVSEEK_SIZE) return osize; if (w == SEEK_CUR) t += opos; else if (w == SEEK_END) t += osize; return opos = t; }
static int push(const float *const *d, int n) { if (av_audio_fifo_write(fifo, (void *const *)d, n) < n) return -1; agot += n; return 0; }
static int hush(int64_t n) { static float z[1024]; const float *d[2] = {z, z}; while (n > 0) { int k = FFMIN(n, 1024); if (push(d, k) < 0) return -1; n -= k; } return 0; }
static int aout(int last) {
  while (av_audio_fifo_size(fifo) >= 1024 || (last && av_audio_fifo_size(fifo) > 0)) { int n = FFMIN(1024, av_audio_fifo_size(fifo)); af->nb_samples = n; af->format = AV_SAMPLE_FMT_FLTP; af->sample_rate = ae->sample_rate; av_channel_layout_copy(&af->ch_layout, &ae->ch_layout);
    if (av_frame_get_buffer(af, 0) < 0) return -1; av_audio_fifo_read(fifo, (void **)af->data, n); af->pts = asent; asent += n; avcodec_send_frame(ae, af); av_frame_unref(af); while (avcodec_receive_packet(ae, ap) >= 0) { ap->stream_index = oa->index; av_packet_rescale_ts(ap, ae->time_base, oa->time_base); if (av_interleaved_write_frame(of, ap) < 0) return -1; } }
  if (last) { avcodec_send_frame(ae, NULL); while (avcodec_receive_packet(ae, ap) >= 0) { ap->stream_index = oa->index; av_packet_rescale_ts(ap, ae->time_base, oa->time_base); av_interleaved_write_frame(of, ap); } } return 0;
}
static int aframe(AVFrame *f) { /* keeps the sound in step with the picture: gaps are filled with silence, what comes before the first picture is left out */
  if (!swr) { AVChannelLayout in; if (f->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC || !f->ch_layout.nb_channels) av_channel_layout_default(&in, FFMAX(1, f->ch_layout.nb_channels)); else { memset(&in, 0, sizeof in); av_channel_layout_copy(&in, &f->ch_layout); } int r = swr_alloc_set_opts2(&swr, &ae->ch_layout, AV_SAMPLE_FMT_FLTP, ae->sample_rate, &in, f->format, f->sample_rate, 0, NULL); if (r < 0 || swr_init(swr) < 0) { swr_free(&swr); return -2; } }
  int cap = swr_get_out_samples(swr, f->nb_samples) + 16; uint8_t *b[2]; int l; if (av_samples_alloc(b, &l, 2, cap, AV_SAMPLE_FMT_FLTP, 0) < 0) return -1; int n = swr_convert(swr, b, cap, (const uint8_t **)f->extended_data, f->nb_samples), r = 0, cut = 0;
  if (n > 0) { if (f->pts != AV_NOPTS_VALUE) { int64_t want = av_rescale_q(f->pts, A.f->streams[ai]->time_base, (AVRational){1, ae->sample_rate}) - at0, d = want - agot; if (agot == 0 ? d > 0 : d > ae->sample_rate / 20) r = hush(FFMIN(d, (int64_t)ae->sample_rate * 3600)); else if (agot == 0 ? d < 0 : d < -ae->sample_rate / 20) cut = FFMIN(n, -d); } const float *d[2] = {(float *)b[0] + cut, (float *)b[1] + cut}; if (r >= 0 && n > cut) r = push(d, n - cut); }
  av_freep(&b[0]); return r;
}
static int audio(double until) { /* sound up to this moment, in seconds */
  if (!oa || adone) return 0; int64_t lim = until < 0 ? INT64_MAX : (int64_t)(until * ae->sample_rate);
  while (agot < lim && !aeof) { int r = av_read_frame(A.f, pk); if (r < 0) { avcodec_send_packet(ad, NULL); aeof = 1; } else { if (pk->stream_index != ai) { av_packet_unref(pk); continue; } avcodec_send_packet(ad, pk); av_packet_unref(pk); }
    while (avcodec_receive_frame(ad, fr) >= 0) { r = aframe(fr); av_frame_unref(fr); if (r == -1) return -1; } if (aout(0) < 0) return -1; }
  if (aeof) { adone = 1; return aout(1); } return 0;
}
/* Starts the new file. t0: the time of the first picture in the old one, in millionths of a second. */
EMSCRIPTEN_KEEPALIVE int cx_begin(int see, uint8_t *extra, int nextra, double t0) {
  avformat_alloc_output_context2(&of, NULL, see ? "matroska" : "mp4", NULL); uint8_t *b = av_malloc(1 << 18); if (!of || !b) return -1; of->pb = avio_alloc_context(b, 1 << 18, 1, NULL, NULL, wr, wsk); of->flags |= AVFMT_FLAG_CUSTOM_IO | AVFMT_FLAG_BITEXACT; of->max_interleave_delta = 0;
  AVStream *s = V.f->streams[vi]; ov = avformat_new_stream(of, NULL); AVCodecParameters *p = ov->codecpar; p->codec_type = AVMEDIA_TYPE_VIDEO; p->codec_id = see ? AV_CODEC_ID_VP9 : AV_CODEC_ID_H264; p->width = W; p->height = H; p->format = AV_PIX_FMT_YUV420P; ov->time_base = (AVRational){1, see ? 1000 : 90000}; ov->avg_frame_rate = fps;
  p->color_range = AVCOL_RANGE_MPEG; p->color_space = cmat; p->color_primaries = cprim; p->color_trc = ctrc; if (nextra) { p->extradata = av_mallocz(nextra + AV_INPUT_BUFFER_PADDING_SIZE); memcpy(p->extradata, extra, nextra); p->extradata_size = nextra; } if (see) av_dict_set(&ov->metadata, "alpha_mode", "1", 0);
  const AVPacketSideData *d = av_packet_side_data_get(s->codecpar->coded_side_data, s->codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX); if (d && fabs(angle(s)) > 1) { AVPacketSideData *q = av_packet_side_data_new(&p->coded_side_data, &p->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX, d->size, 0); if (q) memcpy(q->data, d->data, d->size); }
  if (ai >= 0 && in_open(&A) >= 0) { avformat_find_stream_info(A.f, NULL); if ((int)A.f->nb_streams > ai && dec(&A, ai, &ad) >= 0) { for (unsigned n = 0; n < A.f->nb_streams; n++) if ((int)n != ai) A.f->streams[n]->discard = AVDISCARD_ALL;
      ae = avcodec_alloc_context3(avcodec_find_encoder(AV_CODEC_ID_AAC)); ae->sample_rate = ad->sample_rate == 44100 ? 44100 : 48000; ae->sample_fmt = AV_SAMPLE_FMT_FLTP; av_channel_layout_default(&ae->ch_layout, 2); ae->bit_rate = 192000; ae->time_base = (AVRational){1, ae->sample_rate}; if (of->oformat->flags & AVFMT_GLOBALHEADER) ae->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
      if (avcodec_open2(ae, NULL, NULL) >= 0) { oa = avformat_new_stream(of, NULL); avcodec_parameters_from_context(oa->codecpar, ae); oa->time_base = ae->time_base; fifo = av_audio_fifo_alloc(AV_SAMPLE_FMT_FLTP, 2, 8192); af = av_frame_alloc(); at0 = (int64_t)(t0 / 1e6 * ae->sample_rate); } } }
  ap = av_packet_alloc(); return avformat_write_header(of, NULL) < 0 ? -1 : oa ? 2 : 1;
}
/* Adds one finished picture, and the sound that goes with it. */
EMSCRIPTEN_KEEPALIVE int cx_add(uint8_t *d, int n, double t, double dur, int key, uint8_t *a, int na) {
  if (audio(t / 1e6 + .5) < 0) return -1; if (av_new_packet(ap, n) < 0) return AVERROR(ENOMEM); memcpy(ap->data, d, n); AVRational us = {1, 1000000}; ap->stream_index = ov->index; ap->pts = ap->dts = av_rescale_q((int64_t)t, us, ov->time_base); ap->duration = av_rescale_q((int64_t)dur, us, ov->time_base); if (key) ap->flags |= AV_PKT_FLAG_KEY;
  if (na) { uint8_t *s = av_packet_new_side_data(ap, AV_PKT_DATA_MATROSKA_BLOCKADDITIONAL, na + 8); if (!s) return AVERROR(ENOMEM); memset(s, 0, 8); s[7] = 1; memcpy(s + 8, a, na); } return av_interleaved_write_frame(of, ap);
}
EMSCRIPTEN_KEEPALIVE int cx_end(void) { if (audio(-1) < 0) return -1; int r = av_write_trailer(of); avio_flush(of->pb); return r; }
EMSCRIPTEN_KEEPALIVE int cx_width(void) { return W; }
EMSCRIPTEN_KEEPALIVE int cx_height(void) { return H; }

/* ---- Live streaming: sound as it comes in, 1024 samples at a time, left and right, to AAC ---- */
static AVCodecContext *sc; static AVFrame *sf; static AVPacket *sp; static int64_t spts;
EMSCRIPTEN_KEEPALIVE int cx_aac_open(int rate, int bits) {
  const AVCodec *c = avcodec_find_encoder(AV_CODEC_ID_AAC); if (!c || !(sc = avcodec_alloc_context3(c))) return -1;
  sc->sample_rate = rate; sc->sample_fmt = AV_SAMPLE_FMT_FLTP; sc->bit_rate = bits; sc->time_base = (AVRational){1, rate}; sc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER; av_channel_layout_default(&sc->ch_layout, 2);
  if (avcodec_open2(sc, c, NULL) < 0 || sc->frame_size != 1024 || !(sf = av_frame_alloc()) || !(sp = av_packet_alloc())) return -1;
  sf->nb_samples = 1024; sf->format = sc->sample_fmt; sf->sample_rate = rate; if (av_channel_layout_copy(&sf->ch_layout, &sc->ch_layout) < 0 || av_frame_get_buffer(sf, 0) < 0) return -1; spts = 0; return sc->extradata_size;
}
EMSCRIPTEN_KEEPALIVE uint8_t *cx_aac_head(void) { return sc->extradata; }
/* Gives a piece of AAC, or nothing yet: the first one comes a moment later. */
EMSCRIPTEN_KEEPALIVE uint8_t *cx_aac(const float *l, const float *r) {
  av_packet_unref(sp); if (av_frame_make_writable(sf) < 0) return NULL; for (int i = 0; i < 1024; i++) { float a = l[i], b = r[i]; ((float *)sf->data[0])[i] = a > 1 ? 1 : a < -1 ? -1 : a == a ? a : 0; ((float *)sf->data[1])[i] = b > 1 ? 1 : b < -1 ? -1 : b == b ? b : 0; }
  sf->pts = spts; spts += 1024; if (avcodec_send_frame(sc, sf) < 0) return NULL; return avcodec_receive_packet(sc, sp) < 0 ? NULL : sp->data;
}
EMSCRIPTEN_KEEPALIVE int cx_aac_len(void) { return sp->size; }
