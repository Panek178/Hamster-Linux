/* Wideo MP4 przez okrojony FFmpeg (demuxer mov/mp4, dekodery H.264 i MPEG-4,
 * koder MPEG-4 Part 2). Bez FFmpeg (HAVE_FFMPEG niezdefiniowane) MP4 jest wylaczone. */
#include "hm.h"
#include <stdlib.h>
#include <string.h>

#ifndef HAVE_FFMPEG
int video_available(void) { return 0; }
Video *video_open(const char *p, char *err) { (void)p; strcpy(err, "MP4 support is not available in this build"); return NULL; }
void video_size(Video *v, int *w, int *h, double *par, double *fps, double *dur) { (void)v; *w = *h = 1; *par = *fps = 1; *dur = 0; }
int video_next(Video *v, int dw, int dh, Rgb **o, double *pts, int fast) { (void)v; (void)dw; (void)dh; (void)o; (void)pts; (void)fast; return -1; }
int video_seek(Video *v, double t) { (void)v; (void)t; return -1; }
void video_close(Video *v) { (void)v; }
VEnc *venc_open(const char *p, int w, int h, char *err) { (void)p; (void)w; (void)h; strcpy(err, "MP4 support is not available in this build"); return NULL; }
int venc_frame(VEnc *e, const Rgb *i, int64_t ms) { (void)e; (void)i; (void)ms; return -1; }
int venc_close(VEnc *e, int64_t endms, char *err) { (void)e; (void)endms; strcpy(err, "MP4 support is not available"); return -1; }
#else
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>

int video_available(void) { return 1; }

/* wolna pamiec (MemAvailable) w bajtach, -1 gdy nie wiadomo */
static double mem_available(void)
{
    FILE *f = fopen("/proc/meminfo", "r");
    char l[128]; double kb = -1;
    if (!f) return -1;
    while (fgets(l, sizeof l, f)) if (!strncmp(l, "MemAvailable:", 13)) { kb = atof(l + 13); break; }
    fclose(f);
    return kb < 0 ? -1 : kb * 1024;
}

struct Video {
    AVFormatContext *fc; AVCodecContext *cc; AVFrame *fr; AVPacket *pk;
    int si, eof, sent_eof;
    Scaler *sc; uint8_t *row;
    double tb;
};

Video *video_open(const char *path, char *err)
{
    Video *v = calloc(1, sizeof *v);
    const AVCodec *codec = NULL;
    AVDictionary *o = NULL;
    av_log_set_level(AV_LOG_QUIET);
    /* 16 MB RAM: maly bufor probkowania i bez drugiego dekodera z find_stream_info,
     * jesli naglowek MP4 juz podaje rozmiar obrazu */
    av_dict_set(&o, "probesize", "65536", 0);
    if (avformat_open_input(&v->fc, path, NULL, &o) < 0) { av_dict_free(&o); strcpy(err, "Cannot open the video file"); free(v); return NULL; }
    av_dict_free(&o);
    int need = 1;
    for (unsigned i = 0; i < v->fc->nb_streams; i++) {
        AVCodecParameters *cp = v->fc->streams[i]->codecpar;
        if (cp->codec_type == AVMEDIA_TYPE_VIDEO && cp->width > 0 && cp->height > 0) need = 0;
    }
    if (need) {
        v->fc->max_analyze_duration = AV_TIME_BASE / 2;
        if (avformat_find_stream_info(v->fc, NULL) < 0) { strcpy(err, "Cannot read the video file"); goto fail; }
    }
    v->si = av_find_best_stream(v->fc, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (v->si < 0 || !codec) { strcpy(err, v->si == AVERROR_DECODER_NOT_FOUND ? "Video codec not supported (only H.264 and MPEG-4)" : "No video in this file"); goto fail; }
    {
        /* dekoder trzyma kilka klatek w pamieci; na 16 MB lepiej odmowic niz zostac zabitym */
        AVCodecParameters *cp = v->fc->streams[v->si]->codecpar;
        double need = (double)(cp->width + 64) * (cp->height + 64) * 1.5 * (cp->codec_id == AV_CODEC_ID_H264 ? 8 : 4) + 1.5e6;
        double avail = mem_available();
        if (avail > 0 && need > avail) {
            snprintf(err, 120, "Video %dx%d needs ~%.0f MB of free memory, only %.1f MB free. Try 320x240.",
                     cp->width, cp->height, need / 1048576 + 0.5, avail / 1048576);
            goto fail;
        }
    }
    v->cc = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(v->cc, v->fc->streams[v->si]->codecpar);
    v->cc->thread_count = 1;
    v->cc->flags2 |= AV_CODEC_FLAG2_FAST;
    if (avcodec_open2(v->cc, codec, NULL) < 0) { strcpy(err, "Cannot start the video decoder"); goto fail; }
    v->fr = av_frame_alloc(); v->pk = av_packet_alloc();
    v->tb = av_q2d(v->fc->streams[v->si]->time_base);
    return v;
fail:
    video_close(v);
    return NULL;
}

void video_size(Video *v, int *w, int *h, double *par, double *fps, double *dur)
{
    *w = v->cc->width; *h = v->cc->height;
    AVRational sar = av_guess_sample_aspect_ratio(v->fc, v->fc->streams[v->si], NULL);
    *par = (sar.num > 0 && sar.den > 0) ? (double)sar.den / sar.num : 1.0;
    AVRational fr = av_guess_frame_rate(v->fc, v->fc->streams[v->si], NULL);
    *fps = (fr.num > 0 && fr.den > 0) ? av_q2d(fr) : 25.0;
    *dur = v->fc->duration > 0 ? v->fc->duration / (double)AV_TIME_BASE : 0;
}

static inline uint8_t clip(int x) { return x < 0 ? 0 : x > 255 ? 255 : x; }

static void convert(Video *v, AVFrame *f, int dw, int dh)
{
    int w = f->width, h = f->height, fmt = f->format;
    int full = fmt == AV_PIX_FMT_YUVJ420P || fmt == AV_PIX_FMT_YUVJ422P || fmt == AV_PIX_FMT_YUVJ444P || f->color_range == AVCOL_RANGE_JPEG;
    int cx = 1, cy = 1;   /* podprobkowanie chrominancji */
    if (fmt == AV_PIX_FMT_YUV422P || fmt == AV_PIX_FMT_YUVJ422P) cy = 0;
    else if (fmt == AV_PIX_FMT_YUV444P || fmt == AV_PIX_FMT_YUVJ444P) cx = cy = 0;
    int gray = fmt == AV_PIX_FMT_GRAY8;
    if (!v->sc || v->sc->sw != w || v->sc->sh != h || v->sc->dw != dw || v->sc->dh != dh) {
        sc_free(v->sc); free(v->row);
        v->sc = sc_new(w, h, dw, dh); v->row = malloc((size_t)w * 3);
    } else sc_reset(v->sc);
    int rstep = h / dh / 2; if (rstep < 1) rstep = 1;
    int xstep = w / dw / 4; if (xstep < 1) xstep = 1;
    for (int y = 0; y < h; y += rstep) {
        const uint8_t *Y = f->data[0] + (size_t)y * f->linesize[0];
        const uint8_t *U = gray ? NULL : f->data[1] + (size_t)(y >> cy) * f->linesize[1];
        const uint8_t *V = gray ? NULL : f->data[2] + (size_t)(y >> cy) * f->linesize[2];
        uint8_t *o = v->row;
        for (int x = 0; x < w; x += xstep) {
            int yy = Y[x];
            if (gray) { o[x * 3] = o[x * 3 + 1] = o[x * 3 + 2] = yy; continue; }
            int u = U[x >> cx] - 128, vv = V[x >> cx] - 128;
            int c = full ? yy * 256 : (yy - 16) * 298;
            int r = (c + (full ? 359 : 409) * vv + 128) >> 8;
            int g = (c - (full ? 88 : 100) * u - (full ? 183 : 208) * vv + 128) >> 8;
            int b = (c + (full ? 454 : 516) * u + 128) >> 8;
            o[x * 3] = clip(r); o[x * 3 + 1] = clip(g); o[x * 3 + 2] = clip(b);
        }
        sc_row(v->sc, y, v->row);
    }
}

int video_next(Video *v, int dw, int dh, Rgb **out, double *pts, int fast)
{
    v->cc->skip_frame = fast ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
    v->cc->skip_loop_filter = fast ? AVDISCARD_ALL : AVDISCARD_DEFAULT;
    for (;;) {
        int r = avcodec_receive_frame(v->cc, v->fr);
        if (r == 0) {
            int fmt = v->fr->format;
            if (fmt != AV_PIX_FMT_YUV420P && fmt != AV_PIX_FMT_YUVJ420P && fmt != AV_PIX_FMT_YUV422P && fmt != AV_PIX_FMT_YUVJ422P &&
                fmt != AV_PIX_FMT_YUV444P && fmt != AV_PIX_FMT_YUVJ444P && fmt != AV_PIX_FMT_GRAY8) return -1;
            int64_t t = v->fr->best_effort_timestamp;
            *pts = t == AV_NOPTS_VALUE ? 0 : t * v->tb;
            if (v->fc->start_time != AV_NOPTS_VALUE) *pts -= v->fc->start_time / (double)AV_TIME_BASE;
            convert(v, v->fr, dw, dh);
            *out = sc_finish(v->sc, *out);
            av_frame_unref(v->fr);
            return 1;
        }
        if (r == AVERROR_EOF) return 0;
        if (r != AVERROR(EAGAIN)) return -1;
        if (v->sent_eof) return 0;
        for (;;) {
            r = av_read_frame(v->fc, v->pk);
            if (r < 0) { avcodec_send_packet(v->cc, NULL); v->sent_eof = 1; break; }
            if (v->pk->stream_index == v->si) { avcodec_send_packet(v->cc, v->pk); av_packet_unref(v->pk); break; }
            av_packet_unref(v->pk);
        }
    }
}

int video_seek(Video *v, double t)
{
    if (t < 0) t = 0;
    int64_t ts = (int64_t)(t / v->tb);
    if (v->fc->streams[v->si]->start_time != AV_NOPTS_VALUE) ts += v->fc->streams[v->si]->start_time;
    if (av_seek_frame(v->fc, v->si, ts, AVSEEK_FLAG_BACKWARD) < 0) return -1;
    avcodec_flush_buffers(v->cc);
    v->sent_eof = 0;
    return 0;
}

void video_close(Video *v)
{
    if (!v) return;
    av_frame_free(&v->fr); av_packet_free(&v->pk);
    avcodec_free_context(&v->cc);
    avformat_close_input(&v->fc);
    sc_free(v->sc); free(v->row); free(v);
}

/* ---------------- koder ---------------- */
struct VEnc {
    AVFormatContext *fc; AVCodecContext *cc; AVStream *st; AVFrame *fr; AVPacket *pk;
    int64_t last; int have;
};

static int drain(VEnc *e)
{
    for (;;) {
        int r = avcodec_receive_packet(e->cc, e->pk);
        if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return 0;
        if (r < 0) return -1;
        av_packet_rescale_ts(e->pk, e->cc->time_base, e->st->time_base);
        e->pk->stream_index = e->st->index;
        if (av_interleaved_write_frame(e->fc, e->pk) < 0) return -1;
    }
}

VEnc *venc_open(const char *path, int w, int h, char *err)
{
    VEnc *e = calloc(1, sizeof *e);
    av_log_set_level(AV_LOG_QUIET);
    const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_MPEG4);
    if (avformat_alloc_output_context2(&e->fc, NULL, "mp4", path) < 0 || !codec) { strcpy(err, "Cannot create MP4"); free(e); return NULL; }
    e->cc = avcodec_alloc_context3(codec);
    e->cc->width = w & ~1; e->cc->height = h & ~1;
    e->cc->pix_fmt = AV_PIX_FMT_YUV420P;
    e->cc->time_base = (AVRational){ 1, 1000 };
    e->cc->gop_size = 25; e->cc->max_b_frames = 0;
    e->cc->flags |= AV_CODEC_FLAG_QSCALE;
    e->cc->global_quality = FF_QP2LAMBDA * 3;
    e->cc->thread_count = 1;
    if (e->fc->oformat->flags & AVFMT_GLOBALHEADER) e->cc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (avcodec_open2(e->cc, codec, NULL) < 0) { strcpy(err, "Cannot start the MPEG-4 encoder"); goto fail; }
    e->st = avformat_new_stream(e->fc, NULL);
    avcodec_parameters_from_context(e->st->codecpar, e->cc);
    e->st->time_base = e->cc->time_base;
    if (avio_open(&e->fc->pb, path, AVIO_FLAG_WRITE) < 0) { strcpy(err, "Cannot create the file"); goto fail; }
    if (avformat_write_header(e->fc, NULL) < 0) { strcpy(err, "Cannot write MP4 header"); goto fail; }
    e->fr = av_frame_alloc();
    e->fr->format = AV_PIX_FMT_YUV420P; e->fr->width = e->cc->width; e->fr->height = e->cc->height;
    if (av_frame_get_buffer(e->fr, 0) < 0) { strcpy(err, "Not enough memory"); goto fail; }
    e->pk = av_packet_alloc();
    return e;
fail:
    if (e->fc && e->fc->pb) avio_closep(&e->fc->pb);
    avcodec_free_context(&e->cc);
    avformat_free_context(e->fc);
    free(e);
    return NULL;
}

int venc_frame(VEnc *e, const Rgb *img, int64_t ms)
{
    if (av_frame_make_writable(e->fr) < 0) return -1;
    int w = e->fr->width, h = e->fr->height;
    for (int y = 0; y < h; y++) {
        uint8_t *Y = e->fr->data[0] + (size_t)y * e->fr->linesize[0];
        const uint8_t *p = img->p + (size_t)(y < img->h ? y : img->h - 1) * img->w * 3;
        for (int x = 0; x < w; x++) {
            const uint8_t *q = p + (x < img->w ? x : img->w - 1) * 3;
            Y[x] = (uint8_t)((66 * q[0] + 129 * q[1] + 25 * q[2] + 128) >> 8) + 16;
            if (!(x & 1) && !(y & 1)) {
                e->fr->data[1][(y / 2) * e->fr->linesize[1] + x / 2] = (uint8_t)((-38 * q[0] - 74 * q[1] + 112 * q[2] + 128) >> 8) + 128;
                e->fr->data[2][(y / 2) * e->fr->linesize[2] + x / 2] = (uint8_t)((112 * q[0] - 94 * q[1] - 18 * q[2] + 128) >> 8) + 128;
            }
        }
    }
    e->fr->pts = ms;
    if (avcodec_send_frame(e->cc, e->fr) < 0) return -1;
    e->last = ms; e->have = 1;
    return drain(e);
}

int venc_close(VEnc *e, int64_t endms, char *err)
{
    int bad = 0;
    /* ostatnia klatka trwa do konca filmu: powtorz ja tuz przed koncem */
    if (e->have && endms - 1 > e->last) {
        e->fr->pts = endms - 1;
        if (avcodec_send_frame(e->cc, e->fr) < 0 || drain(e)) bad = 1;
    }
    avcodec_send_frame(e->cc, NULL);
    if (drain(e)) bad = 1;
    if (av_write_trailer(e->fc) < 0) bad = 1;
    if (avio_closep(&e->fc->pb) < 0) bad = 1;
    av_frame_free(&e->fr); av_packet_free(&e->pk);
    avcodec_free_context(&e->cc);
    avformat_free_context(e->fc);
    free(e);
    if (bad) { strcpy(err, "Error while writing MP4 (disk full?)"); return -1; }
    return 0;
}
#endif
