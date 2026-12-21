/* Gzip-header regression test (see PORT.md, "Review pass"): exercise the
   deflateSetHeader write path -- name, comment, extra and hcrc set. This is
   the path the Safe C port's gz_header annotations got wrong (the name_max
   count is 0 on the write path, so the old annotation trapped at run time).
   Compresses with a large and a 16-byte output buffer (the latter splits the
   header write across many deflate() calls, exercising the gzindex resume
   path), prints the compressed bytes as hex (so the plain and Safe C builds
   can be compared byte-for-byte) and verifies both inflate round trips. */
#include <stdio.h>
#include <string.h>
#include <zlib.h>

#define N 4096
static char inbuf[N];
static char outbuf[N * 2];

int main(void) {
    unsigned long long i;
    gz_header head;
    z_stream strm;
    static char ref[N];
    static const char extra[] = "CAfe";
    unsigned long comp_len = 0;
    int r;

    for (i = 0; i < N; i++) { inbuf[i] = (char)(i * 7 + (i >> 3)); ref[i] = inbuf[i]; }

    memset(&head, 0, sizeof head);
    head.text = 1;
    head.time = 1234567890UL;
    head.os = 3;
    head.extra = (Bytef *)extra;
    head.extra_len = 4;
    head.name = (Bytef *)"safe-c-test-name";
    head.comment = (Bytef *)"safe-c-test-comment";
    head.hcrc = 1;

    memset(&strm, 0, sizeof strm);
    r = deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8,
                     Z_DEFAULT_STRATEGY);
    if (r != Z_OK) { printf("init %d\n", r); return 1; }
    r = deflateSetHeader(&strm, &head);
    if (r != Z_OK) { printf("setheader %d\n", r); return 1; }
    strm.next_in = (Bytef *)inbuf;
    strm.avail_in = N;
    strm.next_out = (Bytef *)outbuf;
    strm.avail_out = sizeof outbuf;
    r = deflate(&strm, Z_FINISH);
    if (r != Z_STREAM_END) { printf("deflate %d\n", r); return 1; }
    {
        unsigned long j, n = strm.total_out;
        for (j = 0; j < n; j++) printf("%02x", (unsigned char)outbuf[j]);
        printf("\n");
        comp_len = n;
    }
    deflateEnd(&strm);

    /* round trip: inflate the gzip stream back and compare */
    memset(&strm, 0, sizeof strm);
    if (inflateInit2(&strm, 15 + 16) != Z_OK) return 1;
    strm.next_in = (Bytef *)outbuf;
    strm.avail_in = (unsigned)comp_len;
    strm.next_out = (Bytef *)inbuf;  /* reuse as output buffer */
    strm.avail_out = N;
    r = inflate(&strm, Z_FINISH);
    if (r != Z_STREAM_END) { printf("inflate %d\n", r); return 1; }
    if (strm.total_out != N || memcmp(inbuf, ref, N) != 0) {
        printf("ROUNDTRIP MISMATCH\n");
        return 1;
    }
    inflateEnd(&strm);

    /* small-buffer case: the gzip header (name/comment) is written across
       many deflate() calls, exercising the gzindex resume path */
    {
        static char comp[16384];
        static char chunk[16];
        static char rt[N];
        z_stream st2, st3;
        unsigned long clen = 0, done = 0;
        memset(&st2, 0, sizeof st2);
        if (deflateInit2(&st2, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8,
                         Z_DEFAULT_STRATEGY) != Z_OK) return 1;
        if (deflateSetHeader(&st2, &head) != Z_OK) return 1;
        st2.next_in = (Bytef *)inbuf;
        st2.avail_in = N;
        r = Z_OK;
        while (r != Z_STREAM_END) {
            st2.next_out = (Bytef *)chunk;
            st2.avail_out = sizeof chunk;
            r = deflate(&st2, Z_FINISH);
            if (r != Z_OK && r != Z_STREAM_END) { printf("small deflate %d\n", r); return 1; }
            {
                unsigned long got = sizeof chunk - st2.avail_out;
                if (clen + got > sizeof comp) { printf("comp overflow\n"); return 1; }
                memcpy(comp + clen, chunk, got);
                clen += got;
            }
        }
        memset(&st3, 0, sizeof st3);
        if (inflateInit2(&st3, 15 + 16) != Z_OK) return 1;
        st3.next_in = (Bytef *)comp;
        st3.avail_in = (unsigned)clen;
        st3.next_out = (Bytef *)rt;
        st3.avail_out = N;
        do {
            r = inflate(&st3, Z_FINISH);
            done = st3.total_out;
            if (r == Z_STREAM_END) break;
            if (r != Z_OK && r != Z_BUF_ERROR) { printf("small inflate %d\n", r); return 1; }
            if (st3.avail_in == 0 && done < N) { printf("small inflate stalled\n"); return 1; }
        } while (done < N);
        if (done != N || memcmp(rt, ref, N) != 0) { printf("SMALL ROUNDTRIP MISMATCH\n"); return 1; }
        inflateEnd(&st3);
        deflateEnd(&st2);
    }
    printf("OK\n");
    return 0;
}