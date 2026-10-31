// Outil de test : ouvre un flux, decode quelques secondes et affiche codec + titre.
// Usage : probe.exe <url> [secondes]
#include <stdio.h>
#include <stdlib.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libavutil/opt.h>

static void print_title(AVFormatContext *fmt, char *last, size_t n)
{
    char *pkt = NULL;
    const char *title = NULL;
    if (av_opt_get(fmt, "icy_metadata_packet", AV_OPT_SEARCH_CHILDREN, (uint8_t **)&pkt) >= 0 && pkt && *pkt) {
        const char *s = strstr(pkt, "StreamTitle='");
        if (s) {
            static char buf[512];
            s += 13;
            const char *e = strstr(s, "';");
            size_t len = e ? (size_t)(e - s) : strlen(s);
            if (len >= sizeof buf) len = sizeof buf - 1;
            memcpy(buf, s, len); buf[len] = 0;
            title = buf;
        }
    }
    if (!title) {
        AVDictionaryEntry *t = av_dict_get(fmt->metadata, "StreamTitle", NULL, 0);
        if (!t) t = av_dict_get(fmt->metadata, "title", NULL, 0);
        if (t) title = t->value;
    }
    if (title && strcmp(title, last) != 0) {
        snprintf(last, n, "%s", title);
        printf("Titre : %s\n", title);
    }
    av_free(pkt);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: probe <url> [secondes]\n"); return 1; }
    double seconds = argc > 2 ? atof(argv[2]) : 5.0;
    av_log_set_level(AV_LOG_ERROR);
    avformat_network_init();

    AVDictionary *opts = NULL;
    av_dict_set(&opts, "icy", "1", 0);
    AVFormatContext *fmt = NULL;
    int r = avformat_open_input(&fmt, argv[1], NULL, &opts);
    av_dict_free(&opts);
    if (r < 0) { fprintf(stderr, "ouverture impossible : %s\n", av_err2str(r)); return 2; }
    if ((r = avformat_find_stream_info(fmt, NULL)) < 0) { fprintf(stderr, "find_stream_info : %s\n", av_err2str(r)); return 3; }

    int si = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (si < 0) { fprintf(stderr, "pas de piste audio\n"); return 4; }
    AVStream *st = fmt->streams[si];
    const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!codec) { fprintf(stderr, "decodeur absent : %s\n", avcodec_get_name(st->codecpar->codec_id)); return 5; }
    AVCodecContext *dec = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(dec, st->codecpar);
    if ((r = avcodec_open2(dec, codec, NULL)) < 0) { fprintf(stderr, "avcodec_open2 : %s\n", av_err2str(r)); return 6; }

    printf("Format : %s | Codec : %s | %d Hz | %d canaux\n",
           fmt->iformat->name, codec->name, dec->sample_rate, dec->ch_layout.nb_channels);
    AVDictionaryEntry *name = av_dict_get(fmt->metadata, "icy-name", NULL, 0);
    if (name) printf("Radio : %s\n", name->value);

    SwrContext *swr = NULL;
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_S16, 48000,
                        &dec->ch_layout, dec->sample_fmt, dec->sample_rate, 0, NULL);
    swr_init(swr);

    AVPacket *pkt = av_packet_alloc();
    AVFrame *frm = av_frame_alloc();
    uint8_t *out = NULL; int out_cap = 0;
    long long total = 0;
    char last[512] = "";
    while (total < (long long)(seconds * 48000) && av_read_frame(fmt, pkt) >= 0) {
        print_title(fmt, last, sizeof last);
        if (pkt->stream_index == si && avcodec_send_packet(dec, pkt) >= 0) {
            while (avcodec_receive_frame(dec, frm) >= 0) {
                int max = swr_get_out_samples(swr, frm->nb_samples);
                av_fast_malloc(&out, (unsigned *)&out_cap, max * 4);
                int n = swr_convert(swr, &out, max, (const uint8_t **)frm->extended_data, frm->nb_samples);
                if (n > 0) total += n;
            }
        }
        av_packet_unref(pkt);
    }
    printf("Decode : %.1f s d'audio PCM\n", total / 48000.0);

    av_free(out); av_frame_free(&frm); av_packet_free(&pkt);
    swr_free(&swr); avcodec_free_context(&dec); avformat_close_input(&fmt);
    return total > 0 ? 0 : 7;
}
