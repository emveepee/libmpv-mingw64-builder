/* ac4test: decode the first audio stream with libavcodec, report errors and bad samples per packet */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>

int main(int argc, char **argv)
{
	AVFormatContext *fc = NULL;
	if (argc < 2 || avformat_open_input(&fc, argv[1], NULL, NULL) < 0) { fprintf(stderr, "open failed\n"); return 1; }
	srand(getenv("SEED") ? atoi(getenv("SEED")) : 1);
	int pres = argc > 2 ? atoi(argv[2]) : -1;
	avformat_find_stream_info(fc, NULL);
	int si = av_find_best_stream(fc, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
	const AVCodec *c = avcodec_find_decoder(fc->streams[si]->codecpar->codec_id);
	AVCodecContext *cc = avcodec_alloc_context3(c);
	avcodec_parameters_to_context(cc, fc->streams[si]->codecpar);
	AVDictionary *o = NULL;
	if (pres >= 0) { char b[16]; snprintf(b, sizeof b, "%d", pres); av_dict_set(&o, "presentation", b, 0); }
	if (avcodec_open2(cc, c, &o) < 0) { fprintf(stderr, "codec open failed\n"); return 1; }
	AVPacket *pk = av_packet_alloc(); AVFrame *fr = av_frame_alloc();
	long npk = 0, nfr = 0, nerr = 0, nbad = 0, nsamp = 0; double peak = 0, sumsq = 0;
	FILE *raw = getenv("RAW") ? fopen(getenv("RAW"), "wb") : NULL;
	while (av_read_frame(fc, pk) >= 0) {
		if (pk->stream_index != si) { av_packet_unref(pk); continue; }
		npk++;
		if (getenv("SKIP") && npk <= atol(getenv("SKIP"))) { av_packet_unref(pk); continue; }
		if (getenv("DAMAGE") && (rand() % 1000) < atoi(getenv("RATE") ? getenv("RATE") : "20")) {
			av_packet_make_writable(pk);
			const char *m = getenv("DAMAGE");
			if (!strcmp(m, "zero")) {            /* lost IP packet inside a ROUTE object, zero-filled */
				int len = 1 + rand() % 400, off = rand() % pk->size;
				if (off + len > pk->size) len = pk->size - off;
				memset(pk->data + off, 0, len);
			} else if (!strcmp(m, "flip")) {     /* residual bit errors */
				for (int k = 0; k < 1 + rand() % 8; k++) pk->data[rand() % pk->size] ^= 1 << (rand() % 8);
			} else if (!strcmp(m, "trunc")) {
				pk->size = 1 + rand() % pk->size;
				memset(pk->data + pk->size, 0, AV_INPUT_BUFFER_PADDING_SIZE);   /* as demuxers guarantee */
			} else if (!strcmp(m, "noise")) {    /* whole packet garbage */
				for (int k = 0; k < pk->size; k++) pk->data[k] = rand();
			}
		}
		int r = avcodec_send_packet(cc, pk);
		if (r < 0) { nerr++; if (nerr <= 10) fprintf(stderr, "packet %ld (pts %.3fs, %d bytes): send error %s\n", npk, pk->pts * av_q2d(fc->streams[si]->time_base), pk->size, av_err2str(r)); }
		while (avcodec_receive_frame(cc, fr) >= 0) {
			nfr++;
			int bad = 0;
			for (int ch = 0; ch < fr->ch_layout.nb_channels; ch++) {
				const float *s = (const float *)fr->extended_data[ch];
				for (int i = 0; i < fr->nb_samples; i++) {
					float v = s[i];
					if (!isfinite(v) || fabsf(v) > 1.5f) bad = 1;
					else { if (fabsf(v) > peak) peak = fabsf(v); sumsq += (double)v * v; nsamp++; }
				}
			}
			if (bad) { nbad++; if (nbad <= 10) fprintf(stderr, "frame %ld: NaN/out-of-range samples\n", nfr); }
			if (raw && fr->ch_layout.nb_channels >= 2)          /* interleave first 2 channels as f32 */
				for (int i = 0; i < fr->nb_samples; i++) for (int ch = 0; ch < 2; ch++) fwrite(&((float *)fr->extended_data[ch])[i], 4, 1, raw);
		}
		av_packet_unref(pk);
	}
	if (raw) fclose(raw);
	printf("format %s, channels %d, rate %d\n", av_get_sample_fmt_name(cc->sample_fmt), cc->ch_layout.nb_channels, cc->sample_rate);
	printf("packets %ld, frames %ld, decode errors %ld, bad frames %ld, peak %.3f, rms %.4f\n",
	       npk, nfr, nerr, nbad, peak, nsamp ? sqrt(sumsq / nsamp) : 0);
	return 0;
}
