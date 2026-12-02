/*
 * Derived from the RSA Data Security, Inc. MD5 Message-Digest Algorithm
 * and modified slightly to be functionally identical but condensed into control
 * structures.
 */

#include "md5.h"

/*
 * Constants defined by the MD5 algorithm
 */
#define A 0x67452301
#define B 0xefcdab89
#define C 0x98badcfe
#define D 0x10325476

static const uint32_t S[] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7,
                             12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9,
                             14, 20, 5, 9, 14, 20, 4, 11, 16, 23, 4, 11, 16,
                             23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21,
                             6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

static const uint32_t K[] = {
  0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a,
  0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
  0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
  0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
  0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8,
  0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
  0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
  0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
  0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
  0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
  0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};

/*
 * Padding used to make the size (in bits) of the input congruent to 448 mod 512
 */
static uint8_t PADDING[] = {
  0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

/*
 * Bit-manipulation functions defined by the MD5 algorithm
 */
#define F(X, Y, Z) ((X & Y) | (~X & Z))
#define G(X, Y, Z) ((X & Z) | (Y & ~Z))
#define H(X, Y, Z) (X ^ Y ^ Z)
#define I(X, Y, Z) (Y ^ (X | ~Z))

/*
 * Rotates a 32-bit word left by n bits
 */
uint32_t rotateLeft(uint32_t x, uint32_t n) {
    return (x << n) | (x >> (32 - n));
}

/*
 * Initialize a context
 */
void md5Init(MD5Context* ctx) {
    ctx->size = (uint64_t)0;

    ctx->buffer[0] = (uint32_t)A;
    ctx->buffer[1] = (uint32_t)B;
    ctx->buffer[2] = (uint32_t)C;
    ctx->buffer[3] = (uint32_t)D;
}

/*
 * Add some amount of input to the context
 *
 * If the input fills out a block of 512 bits, apply the algorithm (md5Step)
 * and save the result in the buffer. Also updates the overall size.
 */
static void md5Block(MD5Context* ctx, const uint8_t* data) {
    uint32_t input[16];
    for (unsigned int j = 0; j < 16; ++j) {
        input[j] = (uint32_t)data[j * 4] |
                   (uint32_t)data[j * 4 + 1] << 8 |
                   (uint32_t)data[j * 4 + 2] << 16 |
                   (uint32_t)data[j * 4 + 3] << 24;
    }
    md5Step(ctx->buffer, input);
}

void md5Update(MD5Context* ctx, const uint8_t* input_buffer, size_t input_len) {
    size_t offset = (size_t)(ctx->size % 64);
    ctx->size += (uint64_t)input_len;
    if (input_len == 0) {
        return;
    }
    if (offset) {
        size_t count = 64 - offset;
        if (count > input_len) {
            count = input_len;
        }
        memcpy(ctx->input + offset, input_buffer, count);
        input_buffer += count;
        input_len -= count;
        if (offset + count < 64) {
            return;
        }
        md5Block(ctx, ctx->input);
    }
    /* Decode complete blocks directly; buffer only the incomplete tail.
     Byte loads preserve little-endian semantics and allow unaligned input. */
    while (input_len >= 64) {
        md5Block(ctx, input_buffer);
        input_buffer += 64;
        input_len -= 64;
    }
    if (input_len) {
        memcpy(ctx->input, input_buffer, input_len);
    }
}

/*
 * Pad the current input to get to 448 bytes, append the size in bits to the
 * very end, and save the result of the final iteration into digest.
 */
void md5Finalize(MD5Context* ctx) {
    uint32_t     input[16];
    unsigned int offset = ctx->size % 64;
    unsigned int padding_length = offset < 56 ? 56 - offset : (56 + 64) - offset;

    // Fill in the padding and undo the changes to size that resulted from the
    // update
    md5Update(ctx, PADDING, padding_length);
    ctx->size -= (uint64_t)padding_length;

    // Do a final update (internal to this function)
    // Last two 32-bit words are the two halves of the size (converted from bytes
    // to bits)
    for (unsigned int j = 0; j < 14; ++j) {
        input[j] = (uint32_t)(ctx->input[(j * 4) + 3]) << 24 |
                   (uint32_t)(ctx->input[(j * 4) + 2]) << 16 |
                   (uint32_t)(ctx->input[(j * 4) + 1]) << 8 |
                   (uint32_t)(ctx->input[(j * 4)]);
    }
    input[14] = (uint32_t)(ctx->size * 8);
    input[15] = (uint32_t)((ctx->size * 8) >> 32);

    md5Step(ctx->buffer, input);

    // Move the result into digest (convert from little-endian)
    for (unsigned int i = 0; i < 4; ++i) {
        ctx->digest[(i * 4) + 0] = (uint8_t)((ctx->buffer[i] & 0x000000FF));
        ctx->digest[(i * 4) + 1] = (uint8_t)((ctx->buffer[i] & 0x0000FF00) >> 8);
        ctx->digest[(i * 4) + 2] = (uint8_t)((ctx->buffer[i] & 0x00FF0000) >> 16);
        ctx->digest[(i * 4) + 3] = (uint8_t)((ctx->buffer[i] & 0xFF000000) >> 24);
    }
}

/*
 * Step on 512 bits of input with the main MD5 algorithm.
 */
void md5Step(uint32_t* buffer, uint32_t* input) {
    uint32_t AA = buffer[0];
    uint32_t BB = buffer[1];
    uint32_t CC = buffer[2];
    uint32_t DD = buffer[3];

    /* Fixed rounds expose constant message indices and immediate rotations. */
#define MD5_ROUND(fn, a, b, c, d, word, step) \
    a = b + rotateLeft(a + fn(b, c, d) + K[step] + input[word], S[step])

    MD5_ROUND(F, AA, BB, CC, DD, 0, 0);
    MD5_ROUND(F, DD, AA, BB, CC, 1, 1);
    MD5_ROUND(F, CC, DD, AA, BB, 2, 2);
    MD5_ROUND(F, BB, CC, DD, AA, 3, 3);
    MD5_ROUND(F, AA, BB, CC, DD, 4, 4);
    MD5_ROUND(F, DD, AA, BB, CC, 5, 5);
    MD5_ROUND(F, CC, DD, AA, BB, 6, 6);
    MD5_ROUND(F, BB, CC, DD, AA, 7, 7);
    MD5_ROUND(F, AA, BB, CC, DD, 8, 8);
    MD5_ROUND(F, DD, AA, BB, CC, 9, 9);
    MD5_ROUND(F, CC, DD, AA, BB, 10, 10);
    MD5_ROUND(F, BB, CC, DD, AA, 11, 11);
    MD5_ROUND(F, AA, BB, CC, DD, 12, 12);
    MD5_ROUND(F, DD, AA, BB, CC, 13, 13);
    MD5_ROUND(F, CC, DD, AA, BB, 14, 14);
    MD5_ROUND(F, BB, CC, DD, AA, 15, 15);

    MD5_ROUND(G, AA, BB, CC, DD, 1, 16);
    MD5_ROUND(G, DD, AA, BB, CC, 6, 17);
    MD5_ROUND(G, CC, DD, AA, BB, 11, 18);
    MD5_ROUND(G, BB, CC, DD, AA, 0, 19);
    MD5_ROUND(G, AA, BB, CC, DD, 5, 20);
    MD5_ROUND(G, DD, AA, BB, CC, 10, 21);
    MD5_ROUND(G, CC, DD, AA, BB, 15, 22);
    MD5_ROUND(G, BB, CC, DD, AA, 4, 23);
    MD5_ROUND(G, AA, BB, CC, DD, 9, 24);
    MD5_ROUND(G, DD, AA, BB, CC, 14, 25);
    MD5_ROUND(G, CC, DD, AA, BB, 3, 26);
    MD5_ROUND(G, BB, CC, DD, AA, 8, 27);
    MD5_ROUND(G, AA, BB, CC, DD, 13, 28);
    MD5_ROUND(G, DD, AA, BB, CC, 2, 29);
    MD5_ROUND(G, CC, DD, AA, BB, 7, 30);
    MD5_ROUND(G, BB, CC, DD, AA, 12, 31);

    MD5_ROUND(H, AA, BB, CC, DD, 5, 32);
    MD5_ROUND(H, DD, AA, BB, CC, 8, 33);
    MD5_ROUND(H, CC, DD, AA, BB, 11, 34);
    MD5_ROUND(H, BB, CC, DD, AA, 14, 35);
    MD5_ROUND(H, AA, BB, CC, DD, 1, 36);
    MD5_ROUND(H, DD, AA, BB, CC, 4, 37);
    MD5_ROUND(H, CC, DD, AA, BB, 7, 38);
    MD5_ROUND(H, BB, CC, DD, AA, 10, 39);
    MD5_ROUND(H, AA, BB, CC, DD, 13, 40);
    MD5_ROUND(H, DD, AA, BB, CC, 0, 41);
    MD5_ROUND(H, CC, DD, AA, BB, 3, 42);
    MD5_ROUND(H, BB, CC, DD, AA, 6, 43);
    MD5_ROUND(H, AA, BB, CC, DD, 9, 44);
    MD5_ROUND(H, DD, AA, BB, CC, 12, 45);
    MD5_ROUND(H, CC, DD, AA, BB, 15, 46);
    MD5_ROUND(H, BB, CC, DD, AA, 2, 47);

    MD5_ROUND(I, AA, BB, CC, DD, 0, 48);
    MD5_ROUND(I, DD, AA, BB, CC, 7, 49);
    MD5_ROUND(I, CC, DD, AA, BB, 14, 50);
    MD5_ROUND(I, BB, CC, DD, AA, 5, 51);
    MD5_ROUND(I, AA, BB, CC, DD, 12, 52);
    MD5_ROUND(I, DD, AA, BB, CC, 3, 53);
    MD5_ROUND(I, CC, DD, AA, BB, 10, 54);
    MD5_ROUND(I, BB, CC, DD, AA, 1, 55);
    MD5_ROUND(I, AA, BB, CC, DD, 8, 56);
    MD5_ROUND(I, DD, AA, BB, CC, 15, 57);
    MD5_ROUND(I, CC, DD, AA, BB, 6, 58);
    MD5_ROUND(I, BB, CC, DD, AA, 13, 59);
    MD5_ROUND(I, AA, BB, CC, DD, 4, 60);
    MD5_ROUND(I, DD, AA, BB, CC, 11, 61);
    MD5_ROUND(I, CC, DD, AA, BB, 2, 62);
    MD5_ROUND(I, BB, CC, DD, AA, 9, 63);

#undef MD5_ROUND

    buffer[0] += AA;
    buffer[1] += BB;
    buffer[2] += CC;
    buffer[3] += DD;
}

/*
 * Functions that run the algorithm on the provided input and put the digest
 * into result. result should be able to store 16 bytes.
 */
void md5String(char* input, uint8_t* result) {
    MD5Context ctx;
    md5Init(&ctx);
    md5Update(&ctx, (uint8_t*)input, strlen(input));
    md5Finalize(&ctx);

    memcpy(result, ctx.digest, 16);
}

void calculate_md5(char* input, size_t input_length, uint8_t* result) {
    MD5Context ctx;
    md5Init(&ctx);
    md5Update(&ctx, (uint8_t*)input, input_length);
    md5Finalize(&ctx);

    memcpy(result, ctx.digest, 16);
}

void md5File(FILE* file, uint8_t* result) {
    char*  input_buffer = malloc(1024);
    size_t input_size = 0;

    MD5Context ctx;
    md5Init(&ctx);

    while ((input_size = fread(input_buffer, 1, 1024, file)) > 0) {
        md5Update(&ctx, (uint8_t*)input_buffer, input_size);
    }

    md5Finalize(&ctx);

    free(input_buffer);

    memcpy(result, ctx.digest, 16);
}
