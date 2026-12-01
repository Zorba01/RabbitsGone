// Lists the game's threads and where each is waiting. Set WII_RECOMP_DUMP_AFTER to a
// number of seconds to get this report once, while the game runs.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE  // For dladdr and a timer aimed at one thread (the slow frames' samples).
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#if defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__))
#define SLOW_SAMPLES 1
#include <dlfcn.h>
#include <sched.h>
#include <signal.h>
#include <stdatomic.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#endif

#include "audio.h"
#include "cpu.h"
#include "debug.h"
#include "diag.h"
#include "gaps.h"
#include "gx.h"
#include "hardware.h"

// The game's OS keeps its live threads in a list from ACTIVE_THREADS, and the one running in
// CURRENT_THREAD. A thread is its saved context, then the OS's own fields.
enum {
  ACTIVE_THREADS = 0x800000dc, CURRENT_THREAD = 0x800000e4, THREAD_STATE = 0x2c8, THREAD_PRIORITY = 0x2d0,
  THREAD_BASE_PRIORITY = 0x2d4, THREAD_NEXT_ACTIVE = 0x2fc, CONTEXT_LR = 0x84, CONTEXT_SRR0 = 0x198, STACK_DEPTH = 20,
  MAX_THREADS = 32,
};

static int is_guest(uint32_t address) { return (address >= 0x80000000u && address < 0x81800000u) || (address >= 0x90000000u && address < 0x94000000u); }

void debug_threads_to(FILE *out) {
  uint32_t thread = rd32(ACTIVE_THREADS);
  if (out == stderr) gx_stream_report();
  fprintf(out, "interrupts: cause %08x mask %08x msr %08x decrementer %d os masks %08x %08x pe status %04x\n", hw_read(0xcc003000u, 4),
          hw_read(0xcc003004u, 4), cpu.msr, (int)decrementer_get(), rd32(0x800000c4), rd32(0x800000c8), hw_read(0xcc00100au, 2));
  for (int n = 0; n < MAX_THREADS && is_guest(thread); n++) {
    // The thread running now has its registers in the processor, not in its context.
    int running = thread == rd32(CURRENT_THREAD);
    uint32_t stack = running ? cpu.r[1] : rd32(thread + 4);
    fprintf(out, "thread %08x%s state %u priority %d (base %d) pc %08x link %08x calls:", thread, running ? " (running)" : "", rd16(thread + THREAD_STATE),
            (int)rd32(thread + THREAD_PRIORITY), (int)rd32(thread + THREAD_BASE_PRIORITY), rd32(thread + CONTEXT_SRR0), rd32(thread + CONTEXT_LR));
    for (int depth = 0; depth < STACK_DEPTH && is_guest(stack); depth++) {
      fprintf(out, " %08x", rd32(stack + 4));
      stack = rd32(stack);
    }
    fprintf(out, " waits on queue %08x\n", rd32(thread + 0x2dc));
    thread = rd32(thread + THREAD_NEXT_ACTIVE);
  }
  if (cpu.lr) fprintf(out, "processor now: lr %08x r1 %08x r3 %08x\n", cpu.lr, cpu.r[1], cpu.r[3]);
}

void debug_threads(void) { debug_threads_to(stderr); }

// Linear, as this is only ever reached on the way to something unusual.
void debug_unsupported(const char *id, const char *what, uint32_t value) {
  enum { REMEMBERED = 256 };
  static struct { const char *what; uint32_t value; } seen[REMEMBERED];
  static int count;
  gap_note(id, value);
  for (int i = 0; i < count; i++) {
    if (seen[i].value == value && !strcmp(seen[i].what, what)) return;
  }
  if (count == REMEMBERED) return;
  seen[count].what = what;
  seen[count++].value = value;
  fprintf(stderr, "unsupported graphics: %s = 0x%x (%s)\n", what, value, id);
}

static void report_activity(uint64_t second) {
  static uint64_t last;
  static int enabled = -1;
  if (enabled < 0) enabled = getenv("WII_RECOMP_ACTIVITY") != 0;
  if (second == last || !enabled) return;
  last = second;
  fprintf(stderr, "second %llu: %u draws, %u copies, %u to screen, %u draw done, %u new shaders, slowest %.1f ms, worst frame %.1f ms, passes %u, new pipelines %u, drains %u, waited reads %u\n",
          (unsigned long long)second, gx_stats.draws, gx_stats.copies, gx_stats.to_screen, gx_stats.draw_done,
          gx_stats.new_shaders, (double)gx_stats.slowest_shader_ms, (double)gx_stats.worst_frame_ms, gx_stats.passes,
          gx_stats.new_pipelines, gx_stats.drains, gx_stats.waited_reads);
  gx_stats = (GxStats){0};
}

// Once a second, what the sound ring went through (audio.h): always in a second where
// sound was lost, and every second with WII_RECOMP_ACTIVITY set. A game's sound that
// stutters with nothing printed here stuttered before it reached the ring.
static void report_sound(uint64_t second) {
  static uint64_t last;
  static int every = -1;
  if (every < 0) every = getenv("WII_RECOMP_ACTIVITY") != 0;
  if (second == last) return;
  last = second;
  AudioCounts counts;
  audio_take_counts(&counts);
  int lost = counts.ran_dry || counts.dropped || counts.let_go;
  if (!lost && (!every || counts.fill_low == UINT32_MAX)) return;
  fprintf(stderr, "sound: second %llu, the ring held %u to %u samples, ran dry %u times (%u samples of silence), %u samples dropped as it was full, "
          "the clock let time go %u times\n", (unsigned long long)second, counts.fill_low == UINT32_MAX ? 0 : counts.fill_low, counts.fill_high,
          counts.ran_dry, counts.silence, counts.dropped, counts.let_go);
}

static uint64_t stage_ticks[STAGE_COUNT];
static uint64_t longest_idle;
// Counted on the game's thread and read on the graphics thread, a frame at a time: a count
// that lands in the next frame's line now and then doesn't matter for what they are for.
static unsigned notes[NOTE_COUNT];
void stage_note(int kind) { notes[kind]++; }

void stage_add(int stage, uint64_t ticks) {
  stage_ticks[stage] += ticks;
  if (stage == STAGE_IDLE && ticks > longest_idle) longest_idle = ticks;
}

// A function built with WII_RECOMP_EMIT_TRACE calls this as it starts: who called it, with
// what, on which of the game's threads, and when (milliseconds). The first 4,000 calls
// from the count in WII_RECOMP_TRACE_FROM on are printed.
static uint32_t stuck_trig, pivot_obj;
uint32_t store_watch;
void store_watch_hit(uint32_t a, uint32_t v) {
  static int n;
  if (n++ < 40) fprintf(stderr, "storewatch %08x = %08x lr %08x thread %08x at %.2f\n", a, v, cpu.lr, rd32(CURRENT_THREAD), (double)time_base() / 60750.0);
}
static uint32_t armed;
static void keywrite(uint32_t off) { if (((off ^ armed) & 0xfff000u) == 0) { static int w; if (w++ < 60) fprintf(stderr, "keywrite off %08x lr %08x\n", off, cpu.lr); } }
void debug_trace_call(unsigned address) {
  if (address == 0x801c7d48u || address == 0x80136974u) {  // SCR_New / SCR_TaskAdd_C: who creates script objects, counted per caller.
    static uint32_t key[256]; static long cnt[256]; static int nk; static long total;
    uint32_t id = address ^ cpu.lr; int k;
    for (k = 0; k < nk; k++) if (key[k] == id) break;
    if (k == nk && nk < 256) key[nk++] = id;
    if (k < 256) cnt[k]++;
    if (++total % 50 == 0 || total < 6) { fprintf(stderr, "scrnew total %ld:", total); for (int q = 0; q < nk; q++) fprintf(stderr, " %08x=%ld", key[q], cnt[q]); fprintf(stderr, "\n"); }
    return;
  }
  if (address == 0x8010587cu || address == 0x801058b8u || address == 0x801058e4u || address == 0x8010839cu || address == 0x80106558u) {  // SCR universe create/destroy/apply/reinit.
    fprintf(stderr, "universe %08x args %08x %08x lr %08x at %.2f\n", address, cpu.r[3], cpu.r[4], cpu.lr, (double)time_base() / 60750.0);
    return;
  }
  if (address == 0x8016fae8u || address == 0x8016fbb4u) {  // WOR_MDFGetByID_C / WOR_MDFGet_C: distinct (args, caller) once.
    static uint32_t seen[256][3]; static int sn;
    for (int k = 0; k < sn; k++) if (seen[k][0] == cpu.r[3] && seen[k][1] == cpu.r[4] && seen[k][2] == address) return;
    if (sn < 256) { seen[sn][0] = cpu.r[3]; seen[sn][1] = cpu.r[4]; seen[sn][2] = address; sn++; }
    fprintf(stderr, "mdfget %08x args %08x %08x lr %08x at %.2f\n", address, cpu.r[3], cpu.r[4], cpu.lr, (double)time_base() / 60750.0);
    return;
  }
  if (address == 0x8016be68u) {  // WOR_GetKey_C: each distinct key once.
    static uint32_t seen[32]; static int sn;
    extern void (*watch_trace_hook)(uint32_t); extern uint64_t watch_range(uint32_t, uint32_t);
    uint32_t keyobj = rd32(rd32(cpu.r[13] - 25900) + 12), key = rd32(keyobj);
    armed = keyobj; watch_trace_hook = keywrite; watch_range(keyobj & ~0xfffu, 4096);
    for (int k = 0; k < sn; k++) if (seen[k] == key) return;
    if (sn < 32) seen[sn++] = key;
    fprintf(stderr, "worgetkey %08x lr %08x at %.2f\n", key, cpu.lr, (double)time_base() / 60750.0);
    return;
  }
  if (address == 0x8009cd3cu || address == 0x8009d1a0u || address == 0x8009c30cu || address == 0x8009d90cu || address == 0x8009bb18u || address == 0x8009d774u || address == 0x8009b4c4u) {  // ViD load-list steps.
    static int ln; if (ln++ < 200) fprintf(stderr, "vidload %08x args %08x %08x %08x %08x lr %08x\n", address, cpu.r[3], cpu.r[4], cpu.r[5], cpu.r[6], cpu.lr);
    return;
  }
  if (address == 0x8016ad28u || address == 0x8016ac24u || address == 0x8016af4cu || address == 0x8016bd84u) {  // WOR_LoadGroup/LoadList/LoadGroupMask/FlushList natives.
    fprintf(stderr, "worload %08x args %08x %08x %08x %08x lr %08x at %.2f\n", address, cpu.r[3], cpu.r[4], cpu.r[5], cpu.r[6], cpu.lr, (double)time_base() / 60750.0);
    return;
  }
  if (address == 0x80116004u) {  // SCR::Apply: the name of each script object, the first time it runs.
    static uint32_t known[512];
    static int known_count;
    for (int k = 0; k < known_count; k++) if (known[k] == cpu.r[3]) return;
    if (known_count < 512) known[known_count++] = cpu.r[3];
    char name[40] = {0};
    for (int k = 0; k < 39; k++) { name[k] = (char)rd8(cpu.r[3] + 8 + k); if (!name[k]) break; }
    char n2[40] = {0}; uint32_t pp = rd32(cpu.r[3] + 8); if (pp > 0x80000000u && pp < 0x84000000u) for (int k = 0; k < 39; k++) { n2[k] = (char)rd8(pp + k); if (!n2[k]) break; }
    fprintf(stderr, "script %08x [%s] [%s] w %08x %08x %08x\n", cpu.r[3], name, n2, rd32(cpu.r[3]), rd32(cpu.r[3] + 4), pp);
    { uint32_t q = rd32(cpu.r[3] + 24); char n3[48] = {0}; for (int k = 0; k < 47 && q > 0x80000000u && q < 0x84000000u; k++) { n3[k] = (char)rd8(q + k); if (!n3[k]) break; }
      uint32_t rt = rd32(cpu.r[3] + 200); fprintf(stderr, "  name24 [%s] q %08x rules %08x flags", n3, q, rt); for (int k = 0; k < 6 && rt > 0x80000000u && rt < 0x84000000u; k++) fprintf(stderr, " %08x", rd32(rt + k * 4)); fprintf(stderr, "\n"); }
    return;
  }
  if (address == 0x80115d34u && getenv("WII_RECOMP_TRACE_RUNS")) {  // SCR_u32_Run: each distinct (function, rule) once, with its first words.
    static uint32_t seenf[1024], seenr[1024];
    static int nseen;
    static long cnt[1024]; static uint64_t lastc;
    for (int k = 0; k < nseen; k++) if (seenf[k] == cpu.r[3] && seenr[k] == cpu.r[5]) cnt[k]++;
    uint64_t nowc = time_base();
    if (!lastc) lastc = nowc;
    if (nowc - lastc > 1215000000ull) {  // Every 20 seconds: how often each distinct script function ran.
      lastc = nowc;
      for (int k = 0; k < nseen; k++) if (seenf[k] > 0x80000000u) { char nm[17] = {0}; for (int q = 0; q < 16; q++) nm[q] = (char)(rd32(seenf[k] + 8 + (q & ~3)) >> (24 - 8 * (q & 3))); fprintf(stderr, "runcount %s %ld\n", nm, cnt[k]); }
    }
    for (int k = 0; k < nseen; k++) if (seenf[k] == cpu.r[3] && seenr[k] == cpu.r[5]) return;
    if (nseen < 1024) { seenf[nseen] = cpu.r[3]; seenr[nseen++] = cpu.r[5]; }
    fprintf(stderr, "run func %08x proc %08x rule %08x ruleflags %08x lr %08x words", cpu.r[3], cpu.r[4], cpu.r[5], cpu.r[5] ? rd32(cpu.r[5]) : 0, cpu.lr);
    for (int k = 0; k < 8 && cpu.r[3] > 0x80000000u; k++) fprintf(stderr, " %08x", rd32(cpu.r[3] + k * 4));
    fprintf(stderr, "\n");
    return;
  }
  if (address == 0xc00fedbcu && getenv("WII_RECOMP_TRACE_RUNS")) {  // The module's script-hash switch: each distinct hash once.
    static uint32_t hs[4096];
    static int nh;
    for (int k = 0; k < nh; k++) if (hs[k] == cpu.r[3]) return;
    if (nh < 4096) hs[nh++] = cpu.r[3];
    fprintf(stderr, "hash %08x lr %08x at %.2f\n", cpu.r[3], cpu.lr, (double)time_base() / 60750.0);
    return;
  }
  if (address == 0xc0104524u) {  // A script hash the module's switch does not know.
    static unsigned ms[2048];
    static int nm;
    for (int k = 0; k < nm; k++) if (ms[k] == cpu.r[3]) return;
    if (nm < 2048) ms[nm++] = cpu.r[3];
    fprintf(stderr, "hashmiss %08x lr %08x\n", cpu.r[3], cpu.lr);
    return;
  }
  if (getenv("WII_RECOMP_TRACE_CAMOBJ")) {  // Who writes the object the camera script follows.
    static uint32_t camobj;
    static long hits[16];
    if (address == 0x801213d0u) { static uint32_t last; camobj = cpu.r[4]; { static long n; if (n++ % 3000 == 0) { fprintf(stderr, "sda r13 %08x time %08x dt %08x factor %08x\n", cpu.r[13], rd32(cpu.r[13] - 26348), rd32(cpu.r[13] - 26336), rd32(cpu.r[13] - 32748)); fprintf(stderr, "camdump %08x:", camobj); for (int k = 0; k < 96; k++) fprintf(stderr, " %08x", rd32(camobj + k * 4)); fprintf(stderr, "\n"); uint32_t base[2] = {rd32(camobj), rd32(camobj + 12)}; for (int b = 0; b < 2; b++) { fprintf(stderr, "camptr%d %08x:", b, base[b]); for (int k = 0; k < 32 && base[b] > 0x80000000u; k++) fprintf(stderr, " %08x", rd32(base[b] + k * 4)); fprintf(stderr, "\n"); } } } if (last != camobj) { last = camobj; fprintf(stderr, "camobj now %08x lr %08x\n", camobj, cpu.lr); } return; }
    if (address == 0x80170650u) { static uint32_t seen[128][3]; static int sn; int f = 0; for (int k = 0; k < sn; k++) if (seen[k][0] == cpu.lr && seen[k][1] == cpu.r[4] && seen[k][2] == cpu.r[5]) f = 1; if (!f && sn < 128) { seen[sn][0] = cpu.lr; seen[sn][1] = cpu.r[4]; seen[sn][2] = cpu.r[5]; sn++; float v = (float)cpu.f[1]; fprintf(stderr, "mdfsetf mdf %08x key %d idx %d val %g lr %08x camobj %08x\n", cpu.r[3], (int)cpu.r[4], (int)cpu.r[5], v, cpu.lr, camobj); } }
    if (address == 0x8016372cu) { static int hn; if (hn++ < 80) fprintf(stderr, "hiefather child %08x father %08x lr %08x camobj %08x\n", cpu.r[3], cpu.r[4], cpu.lr, camobj); }
      if (camobj && (cpu.r[3] == camobj || cpu.r[4] == camobj || cpu.r[5] == camobj || cpu.r[3] == rd32(camobj) || cpu.r[3] == rd32(camobj + 12) || cpu.r[3] == rd32(camobj + 4) || cpu.r[3] == rd32(camobj + 8))) {
        static int pn; if (address == 0x80162744u && pn++ < 3) fprintf(stderr, "posset r3 %08x camobj +0 %08x +4 %08x +8 %08x +12 %08x\n", cpu.r[3], rd32(camobj), rd32(camobj + 4), rd32(camobj + 8), rd32(camobj + 12));
      long h = hits[address & 15]++;
      if (h < 6) fprintf(stderr, "camobj %08x written by native %08x lr %08x r4 %08x\n", camobj, address, cpu.lr, cpu.r[4]);
    }
    return;
  }
  static long seen, from = -1;
  if (from < 0) from = getenv("WII_RECOMP_TRACE_FROM") ? atol(getenv("WII_RECOMP_TRACE_FROM")) : 0;
  // WII_RECOMP_TRACE_TALLY=1: no per-call lines, a count of each traced function every ten seconds.
  static int tally = -1;
  if (tally < 0) tally = getenv("WII_RECOMP_TRACE_TALLY") != NULL;
  if (tally) {
    static unsigned addrs[64];
    static long counts[64];
    static int n;
    static uint64_t last;
    int i = 0;
    while (i < n && addrs[i] != address) i++;
    if (i == n && n < 64) addrs[n++] = address;
    if (i < 64) counts[i]++;
    uint64_t now = time_base();
    if (!last) last = now;
    if (now - last > 607500000ull) {
      last = now;
      fprintf(stderr, "tally");
      for (int j = 0; j < n; j++) fprintf(stderr, " %08x=%ld", addrs[j], counts[j]);
      fprintf(stderr, "\n");
    }
    return;
  }
  if (address == 0xc010e350u) {
    static long pn;
    if (pn++ % 3000 < 5) {
      uint32_t c = rd32(cpu.r[3] + 16);
      if (rd32(c + 1128) == 1 && !stuck_trig) stuck_trig = c + 1132;
    }
  }
  if (address == 0x80162744u || address == 0x80162840u || address == 0x801623f0u || address == 0x80162658u || address == 0x80161fa8u || address == 0x801616acu) {
    static int sn;
    if (pivot_obj && cpu.r[3] == pivot_obj && sn++ < 20) {
      union { uint32_t u; float f; } x, y, z; x.u = rd32(cpu.r[4]); y.u = rd32(cpu.r[4] + 4); z.u = rd32(cpu.r[4] + 8);
      fprintf(stderr, "pivotset %08x lr %08x pos %g %g %g\n", address, cpu.lr, x.f, y.f, z.f);
    }
  }
  if (address == 0x803e13c0u || address == 0x803e17e0u || address == 0x803e1430u) {
    static long gn[3];
    int w = address == 0x803e13c0u ? 0 : address == 0x803e17e0u ? 1 : 2;
    if (gn[w]++ % 600 == 599) {
      union { uint32_t u; float f; } v;
      if (w == 0) {
        fprintf(stderr, "GXSetProjection lr %08x type %u:", cpu.lr, cpu.r[4]);
        for (int k = 0; k < 16; k++) { v.u = rd32(cpu.r[3] + k * 4); fprintf(stderr, " %g", v.f); }
        fprintf(stderr, "\n");
      } else if (w == 1) {
        fprintf(stderr, "GXSetViewport lr %08x x %g y %g w %g h %g near %g far %g\n", cpu.lr, cpu.f[1], cpu.f[2], cpu.f[3], cpu.f[4], cpu.f[5], cpu.f[6]);
      } else {
        fprintf(stderr, "GXSetProjectionv lr %08x:", cpu.lr);
        for (int k = 0; k < 7; k++) { v.u = rd32(cpu.r[3] + k * 4); fprintf(stderr, " %g", v.f); }
        fprintf(stderr, "\n");
      }
    }
  }
  if (address == 0x80382390u) {
    static long wn;
    if (wn++ % 2000 == 0) fprintf(stderr, "WPADRead chan %u buf %08x lr %08x tb %.2fs\n", cpu.r[3], cpu.r[4], cpu.lr, (double)time_base() / 60750000.0);
  }
  if (address == 0xc022c810u) {
    pivot_obj = rd32(cpu.r[5]);
    if (!store_watch) store_watch = rd32(pivot_obj) + 128;
    static int pfn;
    if (pfn++ % 3000 == 7) {
      uint32_t a = rd32(cpu.r[5]), b = rd32(cpu.r[6]);
      fprintf(stderr, "pivotfn A %08x B %08x flags %u %u %u\n", a, b, cpu.r[7], cpu.r[8], cpu.r[9]);
      { uint32_t t = rd32(a); union { uint32_t u; float f; } x, y, z; x.u = rd32(t + 128); y.u = rd32(t + 132); z.u = rd32(t + 136); fprintf(stderr, " posdata %08x flag24 %08x pos %g %g %g\n", t, rd32(a + 24), x.f, y.f, z.f); }
      for (int k = 0; k < 0; k++) {
        uint32_t o = k ? b : a;
        fprintf(stderr, " %s:", k ? "B" : "A");
        for (int d = 0; d < 0x100; d += 4) { union { uint32_t u; float f; } v; v.u = rd32(o + d); fprintf(stderr, " %02x:%g", d, v.f); }
        fprintf(stderr, "\n");
      }
    }
  }
  if (address == 0xc010e350u) {  // The five objects polling an event track: what they hold.
    static uint32_t done[8];
    static int dn;
    int f = 0;
    for (int k = 0; k < dn; k++) if (done[k] == cpu.r[3]) f = 1;
    if (!f && dn < 8) {
      done[dn++] = cpu.r[3];
      fprintf(stderr, "evepoll %08x:", cpu.r[3]);
      for (int k = 0; k < 24; k++) fprintf(stderr, " %08x", rd32(cpu.r[3] + k * 4));
      uint32_t ctx = rd32(cpu.r[3] + 16);
      fprintf(stderr, " | ctx %08x t5624 %08x f1128 %08x f2704 %08x\n", ctx, rd32(ctx + 5624), rd32(ctx + 1128), rd32(ctx + 2704));
      fprintf(stderr, "evevol %08x vol:", cpu.r[3]);
      for (int k = 0; k < 56; k++) fprintf(stderr, " %08x", rd32(ctx + 1132 + k * 4 - 4));
      fprintf(stderr, "\n");
    }
  }
  if (address == 0x80117168u) {  // Which handler a called trigger runs.
    static uint32_t hs[16];
    static int hn;
    uint32_t trig = cpu.r[3], h = rd32(trig + 80);
    int f = 0;
    for (int k = 0; k < hn; k++) if (hs[k] == h) f = 1;
    if (!f && hn < 16) {
      hs[hn++] = h;
      fprintf(stderr, "trigcall trig %08x owner %08x handler %08x arg %08x lr %08x\n", trig, rd32(trig + 76), h, cpu.r[4], cpu.lr);
    }
    if (stuck_trig && trig == stuck_trig) { static long cn; if (cn++ % 200 < 1) fprintf(stderr, "stuckcall n %ld trig %08x handler %08x arg %08x lr %08x\n", cn, trig, h, cpu.r[4], cpu.lr); }
    static int tn;
    if (h == 0x80a92ec8u && tn++ < 5) fprintf(stderr, "trigtest trig %08x arg %08x lr %08x\n", trig, cpu.r[4], cpu.lr);
    if (0) {
    }
  }
  static uint32_t pg_obj, pg_dst;
  if (address == 0x80161bb4u) { pg_obj = cpu.r[3]; pg_dst = cpu.r[4]; }
  if (address == 0x80155514u) {
    static long zn;
    if (zn++ % 2000 == 5) {
      fprintf(stderr, "pivotobj %08x dst %08x r4 %08x:", pg_obj, pg_dst, cpu.r[4]);
      for (int o = 0; o < 0x100; o += 4) { union { uint32_t u; float f; } v; v.u = rd32(pg_obj + o); fprintf(stderr, " %02x:%g", o, v.f); }
      fprintf(stderr, "\n");
    }
    if (0) {
      union { uint32_t u; float f; } a, b, c;
      a.u = rd32(cpu.r[4]); b.u = rd32(cpu.r[4] + 4); c.u = rd32(cpu.r[4] + 8);
      fprintf(stderr, "zde n %ld zde %08x pos %g %g %g lr %08x\n", zn, cpu.r[3], a.f, b.f, c.f, cpu.lr);
      for (int o = 0; o < 0x60; o += 4) { union { uint32_t u; float f; } v; v.u = rd32(cpu.r[3] + o); fprintf(stderr, " %02x:%g/%08x", o, v.f, v.u); }
      fprintf(stderr, "\n");
    }
  }
  if (seen++ < from || seen > from + 4000) return;
  fprintf(stderr, "call %08x from %08x r3 %08x r4 %08x thread %08x at %.2f\n", address, cpu.lr, cpu.r[3], cpu.r[4], rd32(CURRENT_THREAD),
          (double)time_base() / 60750.0);
  if (address == 0x801213d0u) {  // The matrix a script hands to the camera.
    uint32_t m = rd32(cpu.r[4]);
    fprintf(stderr, "  matrix at %08x:", m);
    for (int k = 0; k < 12; k++) fprintf(stderr, " %08x", rd32(m + k * 4));
    fprintf(stderr, "\n");
  }
}

// With the frame log on, the time since the last picture reached the window: what the
// eye gets, where "frame" is when the game finished each.
void stage_shown(void) {
  static uint64_t last;
  static int frame_log = -1;
  if (frame_log < 0) frame_log = getenv("WII_RECOMP_FRAME_LOG") ? atoi(getenv("WII_RECOMP_FRAME_LOG")) : 0;
  if (!frame_log) return;
  uint64_t now = time_base();
  if (last) fprintf(stderr, "shown %.2f\n", (double)(now - last) / 60750.0);
  last = now;
}

#ifdef SLOW_SAMPLES
// Where the game's thread was, sampled by a timer's signal on that thread (see debug.h).
// Samples are kept for one frame. A slow frame's are printed in the order they were taken,
// as runs of one of the game's own threads (its system's "current thread"): how many
// samples, then the places most of them fell in, a place being 64 bytes of code. So the
// line says which of the game's threads had the processor when, and what it was doing.
enum { MOST_SAMPLES = 2048, SAMPLE_NANOSECONDS = 100000, PLACES_SHOWN = 4, PLACE_SHIFT = 6, SHORT_RUN = 3 };
static uintptr_t samples[MOST_SAMPLES];
static uint32_t sample_threads[MOST_SAMPLES];
enum { CHAIN_DEPTH = 7, CHAIN_RUN = 20 };
static uint32_t sample_chains[MOST_SAMPLES][CHAIN_DEPTH];  // The game's callers: its link register, then up its stack.
static _Atomic unsigned samples_taken;
enum { YIELD_BYTES = 48 };
static uintptr_t yield_start = 1;  // The C library's sched_yield.
static int samples_all;  // Every frame's samples are counted too (see count_all).

volatile int stage_samples_paused;

static void take_sample(int signal_number, siginfo_t *info, void *context) {
  (void)signal_number, (void)info;
  if (stage_samples_paused) return;
  ucontext_t *thread = context;
  unsigned at = atomic_fetch_add_explicit(&samples_taken, 1, memory_order_relaxed);
  if (at >= MOST_SAMPLES) return;
#ifdef __x86_64__
  samples[at] = (uintptr_t)thread->uc_mcontext.gregs[REG_RIP];
  // Inside the C library's sched_yield, which keeps nothing on the stack, the place it was
  // called from says more: that is what the thread is spinning on.
  if (samples[at] - yield_start < YIELD_BYTES) samples[at] = *(const uintptr_t *)thread->uc_mcontext.gregs[REG_RSP];
  // With the graphics thread sampled, the same goes for any place outside the console's own code
  // whose caller is on top of the stack: the C library's copying and comparing keep nothing
  // there either, and "memcpy" alone doesn't say whose copying it is.
  extern char __executable_start, etext;
  if (samples_all == 2 && (samples[at] < (uintptr_t)&__executable_start || samples[at] >= (uintptr_t)&etext)) {
    uintptr_t caller = *(const uintptr_t *)thread->uc_mcontext.gregs[REG_RSP];
    if (caller >= (uintptr_t)&__executable_start && caller < (uintptr_t)&etext) samples[at] = caller;
  }
#else
  samples[at] = (uintptr_t)thread->uc_mcontext.pc;
#endif
  sample_threads[at] = rd32(CURRENT_THREAD);
  uint32_t frame = cpu.r[1];
  sample_chains[at][0] = cpu.lr;
  for (int depth = 1; depth < CHAIN_DEPTH; depth++) {
    frame = is_guest(frame) ? rd32(frame) : 0;
    sample_chains[at][depth] = is_guest(frame) ? rd32(frame + 4) : 0;
  }
}

void stage_sample_thread(int graphics) {
  const char *asked = getenv("WII_RECOMP_SLOW_SAMPLES");
  if (!asked || graphics != !strcmp(asked, "graphics")) return;
  samples_all = graphics ? 2 : !strcmp(asked, "all");
  yield_start = (uintptr_t)sched_yield;
  struct sigaction action = {0};
  action.sa_sigaction = take_sample;
  action.sa_flags = SA_SIGINFO | SA_RESTART;
  sigaction(SIGPROF, &action, 0);
  struct sigevent event = {0};
  event.sigev_notify = SIGEV_THREAD_ID;
  event.sigev_signo = SIGPROF;
  event._sigev_un._tid = (pid_t)syscall(SYS_gettid);
  timer_t timer;
  struct itimerspec every = {{0, SAMPLE_NANOSECONDS}, {0, SAMPLE_NANOSECONDS}};
  if (timer_create(CLOCK_MONOTONIC, &event, &timer) || timer_settime(timer, 0, &every, 0)) {
    fprintf(stderr, "slow samples: no timer for the game's thread, so there are none\n");
  }
}

static int by_place(const void *a, const void *b) {
  uintptr_t x = *(const uintptr_t *)a, y = *(const uintptr_t *)b;
  return x < y ? -1 : x > y;
}

// A place as " <file>+<offset> <count>": the program or the title's library, and how far in.
static void print_place(uintptr_t address, unsigned count) {
  Dl_info where = {0};
  const char *file = dladdr((void *)address, &where) && where.dli_fname ? where.dli_fname : "?";
  const char *name = strrchr(file, '/');
  fprintf(stderr, " %s+%lx %u", name ? name + 1 : file, (unsigned long)(address - (uintptr_t)where.dli_fbase), count);
}

// The places most of the samples from first up to last fell in.
static void print_places(unsigned first, unsigned last) {
  static uintptr_t places[MOST_SAMPLES];
  static struct { uintptr_t place; unsigned count; } counted[MOST_SAMPLES];
  unsigned kept = last - first, different = 0;
  for (unsigned i = 0; i < kept; i++) places[i] = samples[first + i] >> PLACE_SHIFT;
  qsort(places, kept, sizeof *places, by_place);
  for (unsigned i = 0; i < kept; i++) {
    if (different && counted[different - 1].place == places[i]) counted[different - 1].count++;
    else counted[different].place = places[i], counted[different++].count = 1;
  }
  for (int shown = 0; shown < PLACES_SHOWN; shown++) {
    unsigned most = 0;
    for (unsigned i = 1; i < different; i++) if (counted[i].count > counted[most].count) most = i;
    if (!different || !counted[most].count) break;
    uintptr_t address = counted[most].place << PLACE_SHIFT;
    print_place(address, counted[most].count);
    counted[most].count = 0;
  }
}

// WII_RECOMP_SLOW_SAMPLES=all also counts every frame's samples by place, and every ten
// seconds of frames prints the places most of them fell in: where the time of an ordinary
// frame goes.
enum { TABLE_PLACES = 1 << 15, ALL_SHOWN = 240, ALL_EVERY_FRAMES = 600 };
static struct { uintptr_t place; unsigned count; } table[TABLE_PLACES];
static void count_all(unsigned kept) {
  static unsigned frames, total, lost;
  for (unsigned i = 0; i < kept; i++) {
    uintptr_t place = samples[i] >> PLACE_SHIFT;
    unsigned at = (unsigned)(place * 0x9e3779b97f4a7c15ull >> 49), tries = 0;
    while (table[at].count && table[at].place != place && ++tries < 64) at = (at + 1) & (TABLE_PLACES - 1);
    if (table[at].count && table[at].place != place) { lost++; continue; }
    table[at].place = place, table[at].count++;
  }
  total += kept;
  if (++frames < ALL_EVERY_FRAMES) return;
  fprintf(stderr, "all samples: %u in %u frames (%u not counted):", total, frames, lost);
  for (int shown = 0; shown < ALL_SHOWN; shown++) {
    unsigned most = 0;
    for (unsigned i = 1; i < TABLE_PLACES; i++) if (table[i].count > table[most].count) most = i;
    if (!table[most].count) break;
    uintptr_t address = table[most].place << PLACE_SHIFT;
    print_place(address, table[most].count);
    table[most].count = 0;
  }
  fprintf(stderr, "\n");
  memset(table, 0, sizeof table);
  frames = total = lost = 0;
}

// A frame is over. A slow one's samples are printed.
static void samples_frame(int slow) {
  unsigned taken = atomic_exchange_explicit(&samples_taken, 0, memory_order_relaxed);
  if (samples_all && taken) count_all(taken < MOST_SAMPLES ? taken : MOST_SAMPLES);
  if (!slow || !taken) return;
  unsigned kept = taken < MOST_SAMPLES ? taken : MOST_SAMPLES;
  fprintf(stderr, "slow samples: %u", taken);
  for (unsigned first = 0; first < kept;) {
    unsigned last = first + 1;
    while (last < kept && sample_threads[last] == sample_threads[first]) last++;
    fprintf(stderr, " | thread %08x %u:", sample_threads[first], last - first);
    if (last - first >= SHORT_RUN) print_places(first, last);
    if (last - first >= CHAIN_RUN) {  // The callers seen most often in this run.
      unsigned best = first, best_count = 0;
      for (unsigned i = first; i < last; i++) {
        unsigned count = 0;
        for (unsigned j = first; j < last; j++) count += !memcmp(sample_chains[i] + 1, sample_chains[j] + 1, sizeof sample_chains[i] - sizeof sample_chains[i][0]);
        if (count > best_count) best = i, best_count = count;
      }
      fprintf(stderr, " callers(%u)", best_count);
      for (int depth = 0; depth < CHAIN_DEPTH; depth++) fprintf(stderr, " %08x", sample_chains[best][depth]);
    }
    first = last;
  }
  fprintf(stderr, "\n");
}
#else
volatile int stage_samples_paused;
void stage_sample_thread(int graphics) { (void)graphics; }
static void samples_frame(int slow) { (void)slow; }
#endif

// WII_RECOMP_FRAME_LOG=1 prints the time since the last frame shown, for each frame, so a
// tool can tell an even 60 from frames that come in fits (recomp/tools/race_bench.py).
void stage_frame(float gap_ms) {
  diag_frame();
  static int frame_log = -1, slow_samples = -1;
  // WII_RECOMP_FRAME_LOG=2 adds how long the game's thread waited with nothing to do in
  // that frame: what's left of a capped frame, so machines can be compared under the cap.
  // And the longest single wait among them, which shows a sleep that ran over.
  if (frame_log < 0) frame_log = getenv("WII_RECOMP_FRAME_LOG") ? atoi(getenv("WII_RECOMP_FRAME_LOG")) : 0;
  if (frame_log == 2) {
    fprintf(stderr, "frame %.2f idle %.2f present %.2f longest %.2f", (double)gap_ms, stage_ticks[STAGE_IDLE] / 60750.0,
            stage_ticks[STAGE_PRESENT] / 60750.0, longest_idle / 60750.0);
    // For a title that counts its work: what the frame's code would take on the console,
    // in milliseconds of a GameCube's 486 MHz. Over a field's 16.7, the console needs two.
    if (title_counts_work) fprintf(stderr, " work %.2f", (double)work_cycles_taken() / 486000.0);
    fprintf(stderr, " token reads %u\n", notes[NOTE_TOKEN_READ]);
  }
  // 3 adds the game's thread about then (its system's "current thread"), for a game
  // whose pictures come from more than one.
  else if (frame_log == 3) fprintf(stderr, "frame %.2f thread %08x\n", (double)gap_ms, rd32(CURRENT_THREAD));
  else if (frame_log) fprintf(stderr, "frame %.2f\n", (double)gap_ms);
  static long switches_before;
  struct rusage usage;
  getrusage(RUSAGE_SELF, &usage);
  if (gap_ms > 20) {
    double ms = 1 / 60750.0;
    fprintf(stderr, "slow frame %.1f ms: stream %.1f, present %.1f, disc %.1f, audio %.1f, idle %.1f (longest %.1f), preempted %ld, "
            "waited for graphics %.1f (%u peeks, %u pokes, %u box reads, %u copies touched)\n",
            (double)gap_ms, stage_ticks[STAGE_STREAM] * ms, stage_ticks[STAGE_PRESENT] * ms, stage_ticks[STAGE_DISC] * ms,
            stage_ticks[STAGE_AUDIO] * ms, stage_ticks[STAGE_IDLE] * ms, longest_idle * ms, usage.ru_nivcsw - switches_before,
            stage_ticks[STAGE_HANDED] * ms, notes[NOTE_PEEK], notes[NOTE_POKE], notes[NOTE_BOX], notes[NOTE_TOUCH]);
  }
  if (slow_samples < 0) slow_samples = getenv("WII_RECOMP_SLOW_SAMPLES") != 0;
  if (slow_samples) {  // With WII_RECOMP_SLOW_SAMPLES, the waits for the graphics thread over ten seconds of frames.
    static uint64_t waited;
    static unsigned kinds[NOTE_COUNT], frames;
    waited += stage_ticks[STAGE_HANDED];
    for (int kind = 0; kind < NOTE_COUNT; kind++) kinds[kind] += notes[kind];
    if (++frames == 600) {
      fprintf(stderr, "waits for graphics in 600 frames: %.1f ms (%u peeks, %u pokes, %u box reads, %u copies touched)\n", waited / 60750.0,
              kinds[NOTE_PEEK], kinds[NOTE_POKE], kinds[NOTE_BOX], kinds[NOTE_TOUCH]);
      waited = 0, frames = 0;
      memset(kinds, 0, sizeof kinds);
    }
  }
  memset(notes, 0, sizeof notes);
  samples_frame(gap_ms > 20);
  switches_before = usage.ru_nivcsw;
  memset(stage_ticks, 0, sizeof stage_ticks);
  longest_idle = 0;
}

volatile int debug_threads_now;

void debug_poll(uint64_t seconds_running) {
  static int done;
  diag_start();
  if (debug_threads_now) {
    debug_threads_now = 0;
    debug_threads();
  }
  guest_memory_report();
  gap_flush();
  report_activity(seconds_running);
  report_sound(seconds_running);
  static const char *after;
  static int looked;
  if (!looked) { looked = 1; after = getenv("WII_RECOMP_DUMP_AFTER"); }
  if (done || !after || seconds_running < (uint64_t)atoi(after)) return;
  done = 1;
  debug_threads();
}
