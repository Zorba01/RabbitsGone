// Texture packs: pictures the player made from their own copy of the game (see
// docs/enhanced-pack.md) drawn in place of the originals. A texture is known by a hash of
// its bytes in memory, its format and its size, so the name stays the same from run to
// run and from machine to machine.
//
//   WII_RECOMP_TEXTURE_PACK=<folder>  draws <folder>/<name>.png where one exists
//   WII_RECOMP_TEXTURE_DUMP=<folder>  writes every texture drawn as <name>.png
//
// <name> is <width>x<height>_<format>_<hash>. A replacement can be any size, and gets
// its smaller sizes made here. Nothing of the game is kept in the repo: the folders hold
// only what the player generated.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gx.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

enum { SLOTS = 8192, MAX_NAME = 512 };

typedef struct {
  uint64_t key;      // 0 when free.
  uint8_t *rgba;     // Every level, each half the last, or NULL when there is no file.
  uint32_t width, height, levels;
} Replacement;

static Replacement table[SLOTS];
static const char *pack_folder, *dump_folder;
static int started;
static uint32_t replaced_count, dumped_count;

static void start(void) {
  started = 1;
  pack_folder = getenv("WII_RECOMP_TEXTURE_PACK");
  dump_folder = getenv("WII_RECOMP_TEXTURE_DUMP");
  if (pack_folder && !*pack_folder) pack_folder = NULL;
  if (dump_folder && !*dump_folder) dump_folder = NULL;
}

int gx_texture_pack_active(void) {
  if (!started) start();
  return pack_folder || dump_folder;
}

// The whole of the bytes, not a sample: a name has to belong to one picture only.
uint64_t gx_texture_pack_hash(const uint8_t *data, uint32_t bytes, int format, uint32_t width, uint32_t height, uint64_t palette) {
  uint64_t value = 1469598103934665603ull;
  for (uint32_t i = 0; i < bytes; i++) value = (value ^ data[i]) * 1099511628211ull;
  value = (value ^ (uint64_t)format) * 1099511628211ull;
  value = (value ^ ((uint64_t)width << 16 | height)) * 1099511628211ull;
  return (value ^ palette) * 1099511628211ull;
}

static void name_of(char *out, size_t size, const char *folder, uint32_t width, uint32_t height, int format, uint64_t hash) {
  snprintf(out, size, "%s/%ux%u_%d_%016llx.png", folder, width, height, format, (unsigned long long)hash);
}

// Each level is the average of 2x2 of the one before.
static uint8_t *with_levels(const uint8_t *base, uint32_t width, uint32_t height, uint32_t *levels_out) {
  uint32_t levels = 1, total = width * height;
  for (uint32_t w = width, h = height; w > 1 || h > 1;) {
    w = w > 1 ? w / 2 : 1;
    h = h > 1 ? h / 2 : 1;
    total += w * h;
    levels++;
  }
  uint8_t *out = malloc((size_t)total * 4);
  if (!out) return NULL;
  memcpy(out, base, (size_t)width * height * 4);
  uint8_t *from = out, *to = out + (size_t)width * height * 4;
  for (uint32_t w = width, h = height; w > 1 || h > 1;) {
    uint32_t nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
    for (uint32_t y = 0; y < nh; y++) {
      for (uint32_t x = 0; x < nw; x++) {
        uint32_t x1 = w > 1 ? x * 2 + 1 : 0, y1 = h > 1 ? y * 2 + 1 : 0, x0 = w > 1 ? x * 2 : 0, y0 = h > 1 ? y * 2 : 0;
        for (int c = 0; c < 4; c++) {
          uint32_t sum = from[(y0 * w + x0) * 4 + c] + from[(y0 * w + x1) * 4 + c] + from[(y1 * w + x0) * 4 + c] + from[(y1 * w + x1) * 4 + c];
          to[(y * nw + x) * 4 + c] = (uint8_t)((sum + 2) / 4);
        }
      }
    }
    from = to;
    to += (size_t)nw * nh * 4;
    w = nw;
    h = nh;
  }
  *levels_out = levels;
  return out;
}

// Fills `texture` from the pack and returns 1, or returns 0 and leaves it alone.
int gx_texture_pack_replace(uint64_t hash, uint32_t width, uint32_t height, int format, DecodedTexture *texture) {
  if (!pack_folder) return 0;
  Replacement *slot = &table[hash % SLOTS];
  if (slot->key != hash) {
    if (slot->key) {  // A collision or a full table: the older entry goes.
      free(slot->rgba);
      memset(slot, 0, sizeof *slot);
    }
    slot->key = hash;
    char path[MAX_NAME];
    name_of(path, sizeof path, pack_folder, width, height, format, hash);
    int w, h, channels;
    uint8_t *image = stbi_load(path, &w, &h, &channels, 4);
    if (image) {
      slot->rgba = with_levels(image, (uint32_t)w, (uint32_t)h, &slot->levels);
      slot->width = (uint32_t)w;
      slot->height = (uint32_t)h;
      stbi_image_free(image);
      if (slot->rgba && !replaced_count++) fprintf(stderr, "texture pack: drawing %s\n", path);
    }
  }
  if (!slot->rgba) return 0;
  texture->width = slot->width;
  texture->height = slot->height;
  texture->levels = slot->levels;
  texture->rgba = slot->rgba;
  return 1;
}

// A size and format that keeps producing new pictures is not a texture from the disc but
// something drawn each frame (a copy of the screen, a video frame): past this many it is
// not dumped, so the dump holds what can be replaced.
enum { DYNAMIC_AFTER = 24, CLASSES = 256 };
static struct { uint32_t width, height; int format; uint32_t seen; } classes[CLASSES];

static int looks_dynamic(uint32_t width, uint32_t height, int format) {
  for (int i = 0; i < CLASSES; i++) {
    if (!classes[i].seen) {
      classes[i].width = width, classes[i].height = height, classes[i].format = format, classes[i].seen = 1;
      return 0;
    }
    if (classes[i].width == width && classes[i].height == height && classes[i].format == format) return ++classes[i].seen > DYNAMIC_AFTER;
  }
  return 1;
}

// Writes the picture once, from its first level.
void gx_texture_pack_dump(uint64_t hash, uint32_t width, uint32_t height, int format, const uint8_t *rgba) {
  if (!dump_folder) return;
  char path[MAX_NAME];
  name_of(path, sizeof path, dump_folder, width, height, format, hash);
  FILE *exists = fopen(path, "rb");
  if (exists) {
    fclose(exists);
    return;
  }
  if (looks_dynamic(width, height, format)) return;
  if (stbi_write_png(path, (int)width, (int)height, 4, rgba, (int)width * 4)) dumped_count++;
}

void gx_texture_pack_counts(uint32_t *replaced, uint32_t *dumped) {
  *replaced = replaced_count;
  *dumped = dumped_count;
}
