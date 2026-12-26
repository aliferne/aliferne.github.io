#ifndef WAV_PARSER_H
#define WAV_PARSER_H

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

/*
 * @author: Ferne (github.com@aliferne)
 * @date:   2026-12-25(last update time)
 *
 * usage: 
 *  ```c
 *  #define PARSE_WAV_IMPLEMENTATION
 *  #include "wav_parser.h"
 *  ```
 *  
 * these are the basic introductions of wave file, 
 * please refer to wikipedia or blogs for more infos.
 *
 * the basic wave file is formatted like:
 *
 *  +----------------------+
 *  |      RIFF CHUNK      |
 *  +----------------------+
 *  |     FORMAT CHUNK     |
 *  +----------------------+
 *  |      FACT CHUNK      |
 *  |      (Optional)      |
 *  +----------------------+
 *  |   CUE POINTS CHUNK   |
 *  |      (Optional)      |
 *  +----------------------+
 *  |      LIST CHUNK      |
 *  |      (Optional)      |
 *  +----------------------+
 *  |      PEAK CHUNK      |
 *  |      (Optional)      |
 *  +----------------------+
 *  |      DATA CHUNK      |
 *  +----------------------+
 *
 * each chunk has its own id and size description, besides that,
 * especially in RIFF CHUNCK, fields like `chunk_id` and `fmt` is fixed:
 *
 *      `wav_t.riff.chunk_id == {'R', 'I', 'F', 'F'}`
 *      `wav_t.riff.fmt == {'W', 'A', 'V', 'E'}`
 *
 * each chunk is usually splitted by the name of itself, 
 * the hex content below may give you some inspects:
 *
 * ```
 * 00000000: 5249 4646 46dc 4802 5741 5645 666d 7420  RIFFF.H.WAVEfmt 
 * 00000010: 1000 0000 0100 0200 44ac 0000 10b1 0200  ........D.......
 * 00000020: 0400 1000 4c49 5354 1a00 0000 494e 464f  ....LIST....INFO
 * 00000030: 4953 4654 0d00 0000 4c61 7666 3631 2e37  ISFT....Lavf61.7
 * 00000040: 2e31 3033 0000 6461 7461 00dc 4802 0000  .103..data..H...
 * ```
 *
 * notice that except those fields declared with 4-element-length array, wav data is basically little endian.
 *
 * DO NOT simply change the sequence fields of wav chunk structs, since file io relys on the sequence.
 * This parser assumes you are using LITTLE-ENDIAN machines, it may not working in big-endian machines.
 *
 * still, it based on 16bits(little-edian) & 44.1kHz assumption, you can check for `main` function to see more
 */

typedef struct _riff_chunk{
  uint8_t  chunk_id[4];
  uint32_t chunk_size;
  uint8_t  fmt[4];
} riff_t;

typedef struct _fmt_chunk {
  uint8_t   chunk_id[4];
  uint32_t  chunk_size;
  uint16_t  audio_fmt,
            num_channels;
  uint32_t  sample_rate,
            byte_rate;
  /* `block_align` tells the software how many bytes it should handle per time
     `block_align = bits_per_sample * num_channels / 8` */
  uint16_t  block_align,
            bits_per_sample;
} fmt_t;

/* the raw content should be parsed outside the struct,
   this struct is just used for parsing the header of data chunk */
typedef struct _data_chunk{
  uint8_t   chunk_id[4];
  uint32_t  chunk_size;
} data_t;

typedef struct _wav {
  /***** some metadata of a wav file *****/
  void      *fp;            // pointer of wav file
  uint32_t  file_size;
  bool      is_pcm_fmt;
  bool      is_stereo;
  uint16_t  block_align;    // equals to `wav_t.fmt.block_align`
  float     audio_duration; // length of the song in seconds
  uint32_t  data_remaining;
  float     volume;
  /***** wav file structure related *****/
  riff_t    riff;
  fmt_t     fmt;
  data_t    data;
} wav_t;

bool wav_init(wav_t *w, const char *fname);
bool wav_deinit(wav_t *w);
size_t wav_read_stream(wav_t *w, uint8_t *buf, uint32_t bytes_to_read);

#ifdef PARSE_WAV_IMPLEMENTATION

#define WAV_OPEN(fname)              fopen((fname), "rb")
#define WAV_CLOSE(fp)                fclose((fp))
#define WAV_EOF(fp)                  feof((fp))
#define WAV_SEEK(fp, offset, whence) fseek((fp), (offset), (whence))
/* now using the standard lib, btr == read size per time, br == read times */
#define WAV_READ(fp, buf, btr, br) fread((buf), (btr), (br), (fp))

#ifdef PARSE_WAV_LOG_IMPL
    #define WAV_LOG(fmt, ...) fprintf(stderr, fmt, ##__VA_ARGS__)
#else
    #define WAV_LOG(fmt, ...)
#endif

typedef FILE *wav_fp;

/*
 * since wav contains big/little endian, we need to check it first
 * if not big endian, directly fill in, if is, fill bytes into arrays.
 *
 * notice that most machines are big endian, this may not work so well on PC
 * when using `<field-little-endian> == <value-big-endian>`
 *
 * basically we need a func to read the header, then parse data into buffer...
 * Hmm, a wav parser should be composed of 3 functions I guess.
 *
 * in addition, we hope to get 2 bytes per reading operation.
 * we need to seperate two sound channels (L/R),
 * when the `num_channels` is 1,
 * these 2 bytes is in a sample, so we make L == R == sample and transfer it,
 * when the `num_channels` is 2,
 * a sample contains 4 bytes, each 2 bytes is for one channel, we just send them
 * seperately.
 *
 * some useful references:
 *  - https://zhuanlan.zhihu.com/p/1899435737633490578
 *  - https://www.runoob.com/cprogramming/c-file-io.html
 *  - https://doc.embedfire.com/mcu/stm32/f429tiaozhanzhe/std/zh/latest/book/I2S.html
 *  - https://doc.embedfire.com/mcu/stm32/f103badao/std/zh/latest/book/SD_FatFs.html
 */

/* pass array / string literal is fine, 
   just ensure the length is equal or larger than 4,
   spec_chunk is the value you expect chunk_id to equal */
static inline bool is_spec_chunk(uint8_t *chunk_id, const uint8_t *spec_chunk) {
    return (bool)(memcmp(chunk_id, spec_chunk, 4) == 0);
}

/* make sure the pointer w & w->fp is not NULL */
static bool parse_header(wav_t *w) {
    // parse riff chunk
    wav_fp fp = w->fp;
    riff_t *r = &(w->riff);
    if (WAV_READ(fp, r, sizeof(riff_t), 1) != 1) {
        WAV_LOG("Error occurred while parsing riff chunk!\n");
        return false;
    }
    w->file_size = r->chunk_size + 8;

    // parse fmt chunk
    fmt_t *f = &(w->fmt);
    if (WAV_READ(fp, f, sizeof(fmt_t), 1) != 1) {
        WAV_LOG("Error occurred while parsing fmt chunk!\n");
        return false;
    }
    // skip fmt that's larger than 16 + 8 bytes
    WAV_SEEK(fp, f->chunk_size - 16, SEEK_CUR);

    if (f->bits_per_sample != 16) {
        WAV_LOG("[WARN] You may need to notice that the bitdepth: %u is not 16"
                "this parser may not support your wav file.\n", f->bits_per_sample);
    }

    w->is_stereo = (bool)(f->num_channels == 2);
    w->is_pcm_fmt = (bool)(f->chunk_size == 16 && f->audio_fmt == 1);
    w->block_align = f->block_align;

    // parse data chunk
    uint8_t  *data_chunk_id = w->data.chunk_id;
    uint32_t *data_chunk_sz = &(w->data.chunk_size);

    // skip all chunks until data chunk is found
    // at that time `w->data.chunk_id` is filled with "data"
    while (true) {
        uint8_t  id[4]; 
        uint32_t sz; 
        
        if (WAV_READ(fp, id, sizeof(id), 1) != 1) break;
        if (WAV_READ(fp, &sz, sizeof(sz), 1) != 1) break;

        if (memcmp(id, "data", 4) == 0) {
            memcpy(data_chunk_id, id, 4);
            *data_chunk_sz = sz;
            break;
        }

        // make offset always an even number
        WAV_SEEK(fp, sz + (sz & 1), SEEK_CUR); 
    }

    // it should never happen, otherwise wav file is destroyed
    if (!is_spec_chunk(data_chunk_id, "data")) {
        WAV_LOG("Error occurred while parsing the header of data chunk!\n");
        return false;
    }

    if (f->byte_rate != 0)
        w->audio_duration = (float)(*data_chunk_sz) / f->byte_rate;

    w->data_remaining = *data_chunk_sz;

    return true;
}

static bool parse_wav_header(wav_t *w) {
    if (w == NULL || w->fp == NULL) {
        return false;
    }

    if (parse_header(w) == false) {
        WAV_LOG("Parse wav header failed!\n");
        goto err_parse_header;
    }
    
    if ((!is_spec_chunk(w->riff.chunk_id, "RIFF")) ||
        (!is_spec_chunk(w->riff.fmt, "WAVE")) ||
        (!is_spec_chunk(w->fmt.chunk_id, "fmt ")))
    {
        WAV_LOG("Not a valid wave file!");
        goto err_invalid_fmt;
    }

    return true;

err_parse_header:
err_invalid_fmt:
    wav_deinit(w);
    return false;
}

bool wav_init(wav_t *w, const char *fname) {
    /* check if filename ended with `.wav`,
       optional maybe since recheck while parsing */
    if (w == NULL || fname == NULL) {
        WAV_LOG("invalid wav_t: %p or fname: %s\n", w, fname);
        return false;
    }
    memset(w, 0, sizeof(*w));

    wav_fp fp;
    if ((fp = WAV_OPEN(fname)) == NULL) {
        WAV_LOG("cannot open file: %s\n", fname);
        return false;
    }
    w->fp = fp;

    return parse_wav_header(w);
}

bool wav_deinit(wav_t *w) {
    if (w && w->fp != NULL) {
        WAV_CLOSE(w->fp);
        w->fp = NULL;
    }

    return true;
}

/* return read bytes when there's still data chunk for it to parse, otherwise 0 
   you can specify bytes to read into the buffer, just ensure the size */
size_t wav_read_stream(wav_t *w, uint8_t *buf, uint32_t bytes_to_read) {
    if (w == NULL || w->fp == NULL) {
        WAV_LOG("invalid wav_t: %p or fp: %p\n", w, w->fp);
        return 0;
    }
    
    if (w->data_remaining == 0) {
        WAV_LOG("all data in stream is read out\n");
        return 0;
    }

    if (bytes_to_read > w->data_remaining) {
        bytes_to_read = w->data_remaining;
    }

    size_t n = WAV_READ(w->fp, buf, sizeof(uint8_t), bytes_to_read);
    // if that happens, basically the file is broken
    w->data_remaining -= n;
    return n;
}

static int16_t clamp16(int32_t v)
{
    if (v > 32767) v = 32767;
    else if (v < -32768) v = -32768;
    return (int16_t)v;
}

/*
 * for a 16-bit depth PCM raw data:
 * dBFS = 20 * lg (signal / 0xFFFF)
 *
 * => signal = 10 ^ (dBFS / 20) * 0xFFFF
 *
 * basically dBFS is from a minus number to 0(dB)
 * since aplay requires data in (u)int8_t?
 * (NOTE: I tested that, if using a uint16_t buffer, it won't play anything)
 * we may need to concat the high bit and the low bit, 
 * then process it, finally break it down
 *
 * so this is kinda like changing the dBFS to get different signals
 * the formula upon is based on the maxiumn volume 0xFFFF in 16-bit depth PCM data
 * so if we want to express how much volumn is in/decreased than now,
 * we need to base on the original value:
 *
 *                       (dBFS)
 * => new_signal = 10 ^ (volume / 20) * old_signal
 *
 * but we may still need some ways to support [min, max] adjustment of the music,
 * we now just cut off the loop-back bytes.
 */
void change_vol(uint8_t *buf, size_t n, float volume)
{
    float dB = (1.0f - (volume) / 100.0f) * (-96.0f);
    float gain = powf(10, dB / 20);
    size_t samples = n / 2;

    for (size_t i = 0; i < samples; i++) {
        size_t even_idx = 2 * i;
        size_t odd_idx = even_idx + 1;

        int16_t old_signal = (int16_t)(buf[even_idx]) | (buf[odd_idx] << 8);
        int32_t new_signal = (int32_t)(old_signal * gain);
        new_signal = clamp16(new_signal);

        buf[even_idx] = new_signal & 0xFF;
        buf[odd_idx] = (new_signal >> 8) & 0xFF;
    }
}

/************************ test modules **************************/
#ifdef PARSE_WAV_TEST_IMPL

#define ASSERT(cond, msg, ...)               \
    do {                                     \
      if (!(cond)) {                         \
        WAV_LOG(msg, ##__VA_ARGS__);         \
      }                                      \
    } while (0)

static void test_parse_header(const char *wav_file)
{
    wav_t w;
    wav_init(&w, wav_file);

    ASSERT(w.is_pcm_fmt,
            "This wav file is PCM-Format!\n");
    ASSERT(w.is_stereo,
            "This wav file is stereo!\n");
    ASSERT(w.fmt.sample_rate == 44100,
            "The sample rate of this wav file should be 44.1kHz!\n");
    ASSERT(w.data.chunk_size == 0x0248dc00,
            "The chunk size(data chunk) of this wav file should be 0x0248dc00!\n");

    wav_deinit(&w);
}

static void test_parse_wav(const char *wav_file)
{
    wav_t w;
    wav_init(&w, wav_file);
    uint8_t buf[w.block_align];

    for (uint32_t read_count = 1;
         read_count < 3 && wav_read_stream(&w, buf, w.block_align) != 0;
         read_count++) { 
        WAV_LOG("\n");
        WAV_LOG("[DEBUG] The %lu read time:\n"
                "  data_remaining: %lu\n"
                "  buf: ",
                read_count,
                w.data_remaining,
                buf);
        for (int i = 0; i < w.block_align; i++) {
            WAV_LOG("%x ", buf[i]);
        }
        WAV_LOG("\n");
    }

    wav_deinit(&w);
}

static void test_wav_play(const char *wav_file, float volume)
{
    wav_t w;
    wav_init(&w, wav_file);

    uint8_t buf[w.block_align * 10];
    size_t n;
    float i = 0;
    bool use_add = false;
    while ((n = wav_read_stream(&w, buf, sizeof(buf))) > 0) {
        change_vol(buf, n, volume);
        fwrite(buf, sizeof(uint8_t), n, stdout);
    }

    wav_deinit(&w);
}

/* 
 * run this test by:
 * !cc -x c wav_parser.h -DPARSE_WAV_IMPLEMENTATION -DPARSE_WAV_TEST_IMPL -DPARSE_WAV_LOG_IMPL -lm -o test.out && ./test.out | aplay -r 44100 -c 2 -f S16_LE -t raw
 *
 * `-x c` flag forces gcc to regard the header file as a source file
 */
int main(void)
{
    WAV_LOG("<=== Start testing\n");
#ifndef WAV_FILE
    // NOTE: please put a random music here by yourself or just
    // compile with -DWAV_FILE="\"/path/to/wav\""
    #define WAV_FILE "Middlewares/wav_parser/output.wav"
    // this file is mono, so you should assign -c to 1
    // #define WAV_FILE "Middlewares/wav_parser/output2.wav"
    // #define WAV_FILE "output.wav"
#endif // WAV_FILE

#ifndef VOLUME
    #define VOLUME 95
#endif

#if 0
    test_parse_header(WAV_FILE);
    test_parse_wav(WAV_FILE);
#elif 1
    test_wav_play(WAV_FILE, VOLUME);
#else
    #warning "No test opened."
#endif
    // NOTICE that stdout is for aplay
    WAV_LOG("===> Done\n");
}

#endif // PARSE_WAV_TEST_IMPL

#endif // PARSE_WAV_IMPLEMENTATION

#endif // WAV_PARSER_H

