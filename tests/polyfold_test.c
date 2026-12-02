/*
 * Polyfold - LV2 test harness.
 *
 * Loads the LV2 DSP with the raw C API and checks measured behaviour:
 *   - the dry voice passes audio at the expected level and is centred;
 *   - -2 / -1 / +5th / +1 / +2 voices land on the right frequency;
 *   - panning places a voice in the requested channel;
 *   - bypass is sample-exact dry after the crossfade;
 *   - the reported latency is the shifter window midpoint;
 *   - the multimode filter attenuates as expected;
 *   - the attack swells the wet voice;
 *   - the freeze keeps the wet signal alive with the input removed.
 *
 * Usage: ./polyfold_test /path/to/polyfold.lv2/polyfold_dsp.so
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <dlfcn.h>

#include "lv2host.h"
#include <lv2/atom.h>

typedef struct _LV2_Descriptor LV2_Descriptor;
typedef void *LV2_Handle;

struct _LV2_Descriptor {
  const char *plugin_uri;
  LV2_Handle (*instantiate)(const LV2_Descriptor *, double, const char *,
                            const void *const *);
  void (*connect_port)(LV2_Handle, unsigned int, void *);
  void (*activate)(LV2_Handle);
  void (*run)(LV2_Handle, unsigned int);
  void (*deactivate)(LV2_Handle);
  void (*cleanup)(LV2_Handle);
  void *reserved;
};

/* DPF port layout: audio in 0, out_l 1, out_r 2, events 3, latency 4,
   the 77 parameters (37 visible + 40 hidden XFD snapshots) at 5..81,
   lv2_enabled 82. */
enum {
  P_DRY, P_SUB2, P_SUB1, P_FIFTH, P_OCT1, P_OCT2,
  P_DRY_PAN, P_SUB2_PAN, P_SUB1_PAN, P_FIFTH_PAN, P_OCT1_PAN, P_OCT2_PAN,
  P_INPUT, P_MASTER, P_ATTACK, P_FILTER, P_Q, P_ENV, P_DETUNE, P_SPREAD,
  P_DRY_ATTACK, P_DRY_FILTER, P_DRY_DETUNE, P_FOCUS,
  P_FILTER_MODE, P_ENV_ATTACK, P_ENV_DECAY, P_TRIGGER,
  P_EXP_ON, P_EXP_MODE, P_EXP_VALUE, P_EXP_REVERSE, P_EXP_HEEL, P_EXP_TOE,
  P_QUALITY, P_LEFT_OUT, P_RIGHT_OUT,
  P_COUNT
};

#define P_CTRL0   5
#define P_ENABLED 82
#define P_TOTAL   77
#define P_HEEL0   37
#define P_TOE0    57

enum { EXP_VOL = 0, EXP_WRP = 1, EXP_FIL = 2, EXP_FRG = 3, EXP_FRV = 4,
       EXP_XFD = 5 };

#define BLOCK 512
#define SR 48000.0

static int failures = 0;
static const LV2_Descriptor *desc;
static float ctrl[P_TOTAL];
static float enabled = 1.0f;
static float latency = 0.0f;
static float in[BLOCK], outL[BLOCK], outR[BLOCK];

/* DPF requires the atom input port to be connected. The buffer starts as
   an empty sequence and can carry one MIDI CC event. */
typedef struct {
  LV2_Atom_Sequence seq;
  LV2_Atom_Event ev;
  uint8_t data[3];
} MidiSeq;
static uint8_t atomBuf[2048];

static MidiSeq *midi_seq(void) { return (MidiSeq *)atomBuf; }

static void init_atom(void)
{
  MidiSeq *m = midi_seq();
  memset(atomBuf, 0, sizeof(atomBuf));
  m->seq.atom.type = host_map(NULL, LV2_ATOM__Sequence);
  m->seq.atom.size = sizeof(LV2_Atom_Sequence_Body);
  m->seq.body.unit = 0;
  m->seq.body.pad = 0;
  m->ev.body.type = host_map(NULL, "http://lv2plug.in/ns/ext/midi#MidiEvent");
  m->ev.body.size = 3;
  m->ev.time.frames = 0;
}

static void send_cc(LV2_Handle h, int cc, int val)
{
  MidiSeq *m = midi_seq();
  m->data[0] = 0xB0;
  m->data[1] = (uint8_t)cc;
  m->data[2] = (uint8_t)val;
  m->seq.atom.size = (uint32_t)(sizeof(LV2_Atom_Sequence_Body) +
                                sizeof(LV2_Atom_Event) + 3);
  memset(in, 0, sizeof(in));
  desc->run(h, BLOCK);
  m->seq.atom.size = sizeof(LV2_Atom_Sequence_Body);
}

static void check(int ok, const char *msg)
{
  printf("%s: %s\n", ok ? "PASS" : "FAIL", msg);
  if (!ok)
    ++failures;
}

static void defaults(void)
{
  for (int i = 0; i < P_COUNT; ++i)
    ctrl[i] = 0.0f;
  ctrl[P_DRY] = 5.0f;
  for (int i = P_DRY_PAN; i <= P_OCT2_PAN; ++i)
    ctrl[i] = 5.0f;
  ctrl[P_INPUT] = 4.0f;
  ctrl[P_MASTER] = 5.0f;
  ctrl[P_FILTER] = 10.0f;
  ctrl[P_ENV_ATTACK] = 50.0f;
  ctrl[P_ENV_DECAY] = 50.0f;
  ctrl[P_TRIGGER] = 64.0f;
  ctrl[P_EXP_VALUE] = 1.0f;
  ctrl[P_EXP_TOE] = 1.0f;
  ctrl[P_QUALITY] = 1.0f;
  ctrl[P_LEFT_OUT] = 1.0f;
  ctrl[P_RIGHT_OUT] = 1.0f;
  enabled = 1.0f;

  /* the XFD snapshots default to the current knob/fader state */
  const float snap[20] = {
    ctrl[P_MASTER],
    ctrl[P_DRY_PAN], ctrl[P_SUB2_PAN], ctrl[P_SUB1_PAN],
    ctrl[P_FIFTH_PAN], ctrl[P_OCT1_PAN], ctrl[P_OCT2_PAN],
    ctrl[P_Q], ctrl[P_ENV], ctrl[P_SPREAD], ctrl[P_INPUT],
    ctrl[P_DRY], ctrl[P_SUB2], ctrl[P_SUB1], ctrl[P_FIFTH],
    ctrl[P_OCT1], ctrl[P_OCT2], ctrl[P_ATTACK], ctrl[P_FILTER],
    ctrl[P_DETUNE]
  };
  for (int k = 0; k < 20; ++k) {
    ctrl[P_HEEL0 + k] = snap[k];
    ctrl[P_TOE0 + k] = snap[k];
  }
}

static LV2_Handle open_plugin(double sr)
{
  LV2_Handle h = desc->instantiate(desc, sr, NULL,
                                   (const void *const *)host_get_features(2048));
  if (!h)
    return NULL;
  for (int i = 0; i < P_TOTAL; ++i)
    desc->connect_port(h, P_CTRL0 + i, &ctrl[i]);
  desc->connect_port(h, P_ENABLED, &enabled);
  desc->connect_port(h, 0, in);
  desc->connect_port(h, 1, outL);
  desc->connect_port(h, 2, outR);
  desc->connect_port(h, 3, atomBuf);
  desc->connect_port(h, 4, &latency);
  desc->activate(h);
  return h;
}

static void close_plugin(LV2_Handle h)
{
  desc->deactivate(h);
  desc->cleanup(h);
}

/* Render `total` samples of `sig` through `h` in fixed BLOCK chunks
   (pat == NULL) or in the repeating block-size pattern `pat`. A host may
   run in freewheeling/offline mode and pick any block size, so the output
   must not depend on the chunking. */
static void render_blockpattern(LV2_Handle h, const float *sig, float *dstL,
                                float *dstR, int total, const int *pat,
                                int npat)
{
  int pos = 0, k = 0;
  while (pos < total) {
    int n = pat ? pat[k++ % npat] : BLOCK;
    if (n > total - pos)
      n = total - pos;
    memcpy(in, sig + pos, (size_t)n * sizeof(float));
    desc->run(h, (uint32_t)n);
    init_atom();
    memcpy(dstL + pos, outL, (size_t)n * sizeof(float));
    memcpy(dstR + pos, outR, (size_t)n * sizeof(float));
    pos += n;
  }
}

static double db(double x) { return 20.0 * log10(x + 1e-30); }

/* Render `secs` seconds of a continuous-phase sine. The last block is left
   in outL/outR. */
static double render_sine(LV2_Handle h, double freq, double amp, double secs)
{
  static double phase = 0.0;
  const double inc = 2.0 * 3.14159265358979323846 * freq / SR;
  const int nblocks = (int)(secs * SR / BLOCK);
  double acc = 0.0;
  long n = 0;
  for (int b = 0; b < nblocks; ++b) {
    for (int i = 0; i < BLOCK; ++i) {
      in[i] = (float)(amp * sin(phase));
      phase += inc;
      if (phase > 2.0 * 3.14159265358979323846)
        phase -= 2.0 * 3.14159265358979323846;
    }
    desc->run(h, BLOCK);
    if (b >= nblocks / 2) {
      for (int i = 0; i < BLOCK; ++i) {
        acc += (double)outL[i] * outL[i] + (double)outR[i] * outR[i];
        ++n;
      }
    }
  }
  return sqrt(acc / (2.0 * (double)(n > 0 ? n : 1)));
}

/* Two continuous-phase sines; the second may be 0 for a single tone. */
static double render_two(LV2_Handle h, double f1, double a1,
                         double f2, double a2, double secs)
{
  static double p1 = 0.0, p2 = 0.0;
  const double i1 = 2.0 * 3.14159265358979323846 * f1 / SR;
  const double i2 = 2.0 * 3.14159265358979323846 * f2 / SR;
  const int nblocks = (int)(secs * SR / BLOCK);
  double acc = 0.0;
  long n = 0;
  for (int b = 0; b < nblocks; ++b) {
    for (int i = 0; i < BLOCK; ++i) {
      in[i] = (float)(a1 * sin(p1) + a2 * sin(p2));
      p1 += i1;
      p2 += i2;
    }
    desc->run(h, BLOCK);
    if (b >= nblocks / 2) {
      for (int i = 0; i < BLOCK; ++i) {
        acc += (double)outL[i] * outL[i] + (double)outR[i] * outR[i];
        ++n;
      }
    }
  }
  return sqrt(acc / (2.0 * (double)(n > 0 ? n : 1)));
}

static double render_silence(LV2_Handle h, double secs)
{
  const int nblocks = (int)(secs * SR / BLOCK);
  double acc = 0.0;
  long n = 0;
  for (int b = 0; b < nblocks; ++b) {
    memset(in, 0, sizeof(in));
    desc->run(h, BLOCK);
    if (b < nblocks / 2)
      continue;
    for (int i = 0; i < BLOCK; ++i) {
      acc += (double)outL[i] * outL[i] + (double)outR[i] * outR[i];
      ++n;
    }
  }
  return sqrt(acc / (2.0 * (double)(n > 0 ? n : 1)));
}

/* Magnitude of `freq` over the last block (rectangular window, integer
   periods preferred). */
static double goertzel_block(double freq)
{
  const double w = 2.0 * 3.14159265358979323846 * freq / SR;
  const double coeff = 2.0 * cos(w);
  double s0 = 0.0, s1 = 0.0, s2 = 0.0;
  for (int i = 0; i < BLOCK; ++i) {
    s0 = (double)outL[i] + coeff * s1 - s2;
    s2 = s1;
    s1 = s0;
  }
  return sqrt(s1 * s1 + s2 * s2 - coeff * s1 * s2) / (BLOCK * 0.5);
}

static void silence_in(void)
{
  memset(in, 0, sizeof(in));
}

int main(int argc, char **argv)
{
  if (argc != 2) {
    fprintf(stderr, "usage: %s polyfold_dsp.so\n", argv[0]);
    return 2;
  }
  void *lib = dlopen(argv[1], RTLD_NOW);
  if (!lib) {
    fprintf(stderr, "dlopen: %s\n", dlerror());
    return 2;
  }
  typedef const LV2_Descriptor *(*DescFn)(unsigned);
  DescFn getdesc = (DescFn)dlsym(lib, "lv2_descriptor");
  if (!getdesc || !(desc = getdesc(0))) {
    fprintf(stderr, "no descriptor\n");
    return 2;
  }

  defaults();
  init_atom();
  LV2_Handle h = open_plugin(SR);
  check(h != NULL, "instantiate");
  if (!h)
    return 1;

  /* ---- dry level and centre ---- */
  defaults();
  ctrl[P_DRY] = 10.0f;
  render_sine(h, 440.0, 0.3, 1.5);
  double rms = render_sine(h, 440.0, 0.3, 0.5);
  check(rms > 0.10 && rms < 0.30, "dry voice passes audio");
  double l = 0.0, r = 0.0;
  for (int i = 0; i < BLOCK; ++i) { l += outL[i] * outL[i]; r += outR[i] * outR[i]; }
  check(fabs(db(sqrt(l / r))) < 1.0, "dry is centred (L/R equal)");

  /* ---- pitch voices ---- */
  struct { int param; const char *name; double inHz; double outHz; } voices[] = {
    { P_SUB2,  "-2 octave", 440.0, 110.0 },
    { P_SUB1,  "-1 octave", 440.0, 220.0 },
    { P_FIFTH, "+5th",      440.0, 659.255 },
    { P_OCT1,  "+1 octave", 440.0, 880.0 },
    { P_OCT2,  "+2 octaves",440.0, 1760.0 },
  };
  char msg[128];
  for (size_t v = 0; v < sizeof(voices) / sizeof(voices[0]); ++v) {
    defaults();
    ctrl[P_DRY] = 0.0f;
    ctrl[voices[v].param] = 10.0f;
    /* let the shifter settle on this note, then measure the target bin */
    render_sine(h, voices[v].inHz, 0.3, 1.2);
    double mTarget = goertzel_block(voices[v].outHz);
    double mInput = goertzel_block(voices[v].inHz);
    snprintf(msg, sizeof msg, "%s: target %.1f Hz (%.3f vs input %.3f)",
             voices[v].name, voices[v].outHz, mTarget, mInput);
    check(mTarget > 0.05 && mTarget > 2.0 * mInput, msg);
  }

  /* ---- panning ---- */
  defaults();
  ctrl[P_DRY] = 10.0f;
  ctrl[P_DRY_PAN] = 0.0f;
  render_sine(h, 440.0, 0.3, 0.8);
  l = r = 0.0;
  for (int i = 0; i < BLOCK; ++i) { l += outL[i] * outL[i]; r += outR[i] * outR[i]; }
  check(db(sqrt(l / r + 1e-30)) > 12.0, "hard-left pan puts the dry on the left");
  ctrl[P_DRY_PAN] = 10.0f;
  render_sine(h, 440.0, 0.3, 0.3);
  l = r = 0.0;
  for (int i = 0; i < BLOCK; ++i) { l += outL[i] * outL[i]; r += outR[i] * outR[i]; }
  check(db(sqrt(r / l + 1e-30)) > 12.0, "hard-right pan puts the dry on the right");

  /* ---- bypass is sample-exact dry ---- */
  defaults();
  ctrl[P_DRY] = 10.0f;
  ctrl[P_OCT1] = 10.0f;
  enabled = 0.0f;
  render_sine(h, 440.0, 0.3, 0.2);
  double maxdiff = 0.0;
  for (int i = 0; i < BLOCK; ++i) {
    double d = fabs(outL[i] - in[i]);
    if (d > maxdiff) maxdiff = d;
    d = fabs(outR[i] - in[i]);
    if (d > maxdiff) maxdiff = d;
  }
  check(maxdiff < 1e-6, "bypass is sample-exact dry");

  /* ---- latency ---- */
  defaults();
  render_silence(h, 0.05);
  snprintf(msg, sizeof msg, "latency %.0f samples (expected 768 +/- 1)", latency);
  check(fabs(latency - 768.0) <= 1.0, msg);

  /* ---- silence ---- */
  defaults();
  ctrl[P_DRY] = 10.0f;
  render_sine(h, 440.0, 0.3, 0.5);
  rms = render_silence(h, 0.5);
  check(rms < 1e-4, "silence in, silence out");

  /* ---- filter ---- */
  defaults();
  ctrl[P_DRY] = 10.0f;
  ctrl[P_DRY_FILTER] = 1.0f;
  ctrl[P_FILTER] = 2.0f;   /* ~99 Hz */
  render_sine(h, 440.0, 0.3, 0.4);
  double filtered = goertzel_block(440.0);
  ctrl[P_FILTER] = 10.0f;
  render_sine(h, 440.0, 0.3, 0.4);
  double open = goertzel_block(440.0);
  snprintf(msg, sizeof msg, "low-pass filter attenuates 440 Hz (%.3f -> %.3f)",
           open, filtered);
  check(filtered < 0.5 * open, msg);

  /* ---- attack ---- */
  defaults();
  ctrl[P_DRY] = 0.0f;
  ctrl[P_OCT1] = 10.0f;
  ctrl[P_ATTACK] = 10.0f;   /* 3 s */
  render_silence(h, 0.2);
  render_sine(h, 440.0, 0.3, 0.4);
  double early = goertzel_block(880.0);
  render_sine(h, 440.0, 0.3, 2.5);
  double late = goertzel_block(880.0);
  snprintf(msg, sizeof msg, "attack swells the wet voice (early %.3f, late %.3f)",
           early, late);
  check(late > early * 2.0, msg);

  /* ---- per-band polyphonic attack ---- */
  defaults();
  ctrl[P_DRY] = 0.0f;
  ctrl[P_OCT1] = 10.0f;
  ctrl[P_ATTACK] = 10.0f;     /* 3 s */
  /* swell a low note first, then add a high note in another band */
  render_two(h, 110.0, 0.3, 110.0, 0.0, 1.5);
  render_two(h, 110.0, 0.3, 880.0, 0.15, 0.35);
  double highEarly = goertzel_block(1760.0);
  render_two(h, 110.0, 0.3, 880.0, 0.15, 2.0);
  double highLate = goertzel_block(1760.0);
  double lowLate = goertzel_block(220.0);
  snprintf(msg, sizeof msg, "poly attack: new high note swells (%.3f -> %.3f), low held (%.3f)",
           highEarly, highLate, lowLate);
  check(highLate > 2.0 * highEarly && highLate > 0.02 && lowLate > 0.02, msg);

  /* ---- freeze + volume ---- */
  defaults();
  ctrl[P_DRY] = 0.0f;
  ctrl[P_OCT1] = 10.0f;
  ctrl[P_EXP_ON] = 1.0f;
  ctrl[P_EXP_MODE] = EXP_FRV;
  ctrl[P_EXP_VALUE] = 1.0f;
  render_sine(h, 440.0, 0.3, 1.5);
  rms = render_silence(h, 0.5);
  snprintf(msg, sizeof msg, "freeze sustains with the input removed (rms %.3f)", rms);
  check(rms > 0.02, msg);
  ctrl[P_EXP_VALUE] = 0.0f;
  rms = render_silence(h, 0.5);
  snprintf(msg, sizeof msg, "freeze releases at the heel (rms %.3f)", rms);
  check(rms < 0.01, msg);

  /* ---- expression warp ---- */
  defaults();
  ctrl[P_DRY] = 0.0f;
  ctrl[P_OCT1] = 10.0f;
  ctrl[P_FOCUS] = 1.0f;
  ctrl[P_EXP_ON] = 1.0f;
  ctrl[P_EXP_MODE] = EXP_WRP;
  ctrl[P_EXP_VALUE] = 0.5f;
  ctrl[P_EXP_HEEL] = 0.0f;
  ctrl[P_EXP_TOE] = 1.0f;
  render_sine(h, 440.0, 0.3, 1.5);
  double warped = goertzel_block(1244.5);
  double straight = goertzel_block(880.0);
  snprintf(msg, sizeof msg, "warp expression bends +1 to +6 st (%.3f vs %.3f)",
           warped, straight);
  check(warped > 0.05 && warped > 2.0 * straight, msg);

  /* ---- focus gates warp on +1 ---- */
  defaults();
  ctrl[P_DRY] = 0.0f;
  ctrl[P_OCT1] = 10.0f;
  ctrl[P_FOCUS] = 0.0f;
  ctrl[P_EXP_ON] = 1.0f;
  ctrl[P_EXP_MODE] = EXP_WRP;
  ctrl[P_EXP_VALUE] = 0.5f;
  ctrl[P_EXP_HEEL] = 0.0f;
  ctrl[P_EXP_TOE] = 1.0f;
  render_sine(h, 440.0, 0.3, 1.5);
  double nofocusWarp = goertzel_block(1244.5);
  double nofocusHome = goertzel_block(880.0);
  snprintf(msg, sizeof msg, "focus off keeps +1 unwarped (%.3f vs %.3f)",
           nofocusWarp, nofocusHome);
  check(nofocusHome > 0.05 && nofocusHome > 3.0 * nofocusWarp, msg);

  /* ---- expression filter ---- */
  defaults();
  ctrl[P_DRY] = 10.0f;
  ctrl[P_DRY_FILTER] = 1.0f;
  ctrl[P_EXP_ON] = 1.0f;
  ctrl[P_EXP_MODE] = EXP_FIL;
  ctrl[P_EXP_VALUE] = 0.0f;
  ctrl[P_EXP_HEEL] = 0.0f;
  ctrl[P_EXP_TOE] = 1.0f;
  render_sine(h, 440.0, 0.3, 0.5);
  double closed = goertzel_block(440.0);
  ctrl[P_EXP_VALUE] = 1.0f;
  render_sine(h, 440.0, 0.3, 0.5);
  double opened = goertzel_block(440.0);
  snprintf(msg, sizeof msg, "filter expression opens the cutoff (%.3f -> %.3f)",
           closed, opened);
  check(opened > 4.0 * closed, msg);

  /* ---- freeze + gliss ---- */
  defaults();
  ctrl[P_DRY] = 0.0f;
  ctrl[P_OCT1] = 10.0f;
  ctrl[P_EXP_ON] = 1.0f;
  ctrl[P_EXP_MODE] = EXP_FRG;
  ctrl[P_EXP_VALUE] = 0.5f;
  ctrl[P_EXP_HEEL] = 0.0f;
  ctrl[P_EXP_TOE] = 1.0f;
  render_sine(h, 440.0, 0.3, 1.5);
  render_silence(h, 0.4);
  const double g = pow(0.5, 0.6);
  const double glissHz = 880.0 * pow(2.0, g);
  double frozenGliss = goertzel_block(glissHz);
  double frozenHome = goertzel_block(880.0);
  snprintf(msg, sizeof msg, "freeze gliss rate ~%.2f (%.3f at %.0f Hz vs %.3f at 880)",
           pow(2.0, g), frozenGliss, glissHz, frozenHome);
  check(frozenGliss > 0.03 && frozenGliss > 2.0 * frozenHome, msg);

  /* ---- spread ---- */
  defaults();
  ctrl[P_DRY] = 10.0f;
  ctrl[P_DRY_DETUNE] = 1.0f;
  ctrl[P_SPREAD] = 10.0f;
  ctrl[P_FILTER] = 10.0f;
  memset(in, 0, sizeof(in));
  in[0] = 1.0f;
  int idxL = -1, idxR = -1;
  double peakL = 0.0, peakR = 0.0;
  for (int b = 0; b < 40; ++b) {
    desc->run(h, BLOCK);
    for (int i = 0; i < BLOCK; ++i) {
      const double al = fabs(outL[i]), ar = fabs(outR[i]);
      if (al > peakL) { peakL = al; idxL = b * BLOCK + i; }
      if (ar > peakR) { peakR = ar; idxR = b * BLOCK + i; }
    }
    memset(in, 0, sizeof(in));
  }
  snprintf(msg, sizeof msg, "spread L/R delay difference %d samples (expected ~4800)",
           idxR - idxL);
  check(idxL >= 0 && idxR >= 0 && abs((idxR - idxL) - 4800) < 700, msg);

  /* ---- MIDI CC map ---- */
  defaults();
  ctrl[P_DRY] = 0.0f;
  for (int i = 0; i < 5; ++i)
    ctrl[P_SUB2 + i] = 0.0f;
  send_cc(h, 112, 127);   /* -2 OCT level -> max */
  render_sine(h, 440.0, 0.3, 1.2);
  double midiSub = goertzel_block(110.0);
  send_cc(h, 112, 0);     /* -2 OCT level -> 0 */
  render_sine(h, 440.0, 0.3, 0.6);
  double midiOff = goertzel_block(110.0);
  snprintf(msg, sizeof msg, "MIDI CC 112 moves the -2 octave voice (%.3f -> %.3f)",
           midiSub, midiOff);
  check(midiSub > 0.05 && midiSub > 3.0 * midiOff, msg);

  /* ---- freewheeling: block size must not change the output ----------- */
  {
    static float sig[4096], fL[4096], fR[4096], pL[4096], pR[4096];
    const int pat[] = { 1, 3, 7, 33, 2, BLOCK - 1, 5, BLOCK / 2 };
    for (int i = 0; i < 4096; ++i)
      sig[i] = (i == 0) ? 0.5f : (i == 700) ? -0.25f : 0.0f;
    defaults();
    ctrl[P_OCT1] = 10.0f;
    init_atom();
    LV2_Handle ha = open_plugin(SR);
    render_blockpattern(ha, sig, fL, fR, 4096, NULL, 0);
    close_plugin(ha);
    defaults();
    ctrl[P_OCT1] = 10.0f;
    init_atom();
    LV2_Handle hb = open_plugin(SR);
    render_blockpattern(hb, sig, pL, pR, 4096, pat,
                        (int)(sizeof pat / sizeof pat[0]));
    close_plugin(hb);
    double maxdiff = 0.0;
    for (int i = 0; i < 4096; ++i) {
      double d = fabs(fL[i] - pL[i]);
      if (d > maxdiff) maxdiff = d;
      d = fabs(fR[i] - pR[i]);
      if (d > maxdiff) maxdiff = d;
    }
    snprintf(msg, sizeof msg,
             "block size 1..%d does not change the output (maxdiff %.1e)",
             BLOCK, maxdiff);
    check(ha && hb && maxdiff < 1e-6, msg);
  }

  /* ---- XFD crossfade ---- */
  defaults();
  /* Snapshot index 15 is levelP1; index 11 is levelDry.  The live main
     values stay off; the snapshots drive the sound in XFD mode. */
  ctrl[P_HEEL0 + 11] = 0.0f; ctrl[P_TOE0 + 11] = 0.0f;
  ctrl[P_HEEL0 + 15] = 0.0f; ctrl[P_TOE0 + 15] = 10.0f;
  ctrl[P_EXP_ON] = 1.0f;
  ctrl[P_EXP_MODE] = EXP_XFD;
  ctrl[P_EXP_VALUE] = 0.0f;
  render_sine(h, 440.0, 0.3, 0.6);
  double xfdHeel = goertzel_block(880.0);
  ctrl[P_EXP_VALUE] = 1.0f;
  render_sine(h, 440.0, 0.3, 0.6);
  double xfdToe = goertzel_block(880.0);
  snprintf(msg, sizeof msg, "XFD morphs heel->toe (%.3f -> %.3f)", xfdHeel, xfdToe);
  check(xfdHeel < 0.01 && xfdToe > 0.05, msg);
  ctrl[P_EXP_VALUE] = 0.5f;
  render_sine(h, 440.0, 0.3, 0.4);
  double xfdMid = goertzel_block(880.0);
  snprintf(msg, sizeof msg, "XFD midpoint blends (%.3f)", xfdMid);
  check(xfdMid > 0.01 && xfdMid < xfdToe, msg);

  close_plugin(h);
  printf("\n%s (%d failure%s)\n", failures ? "POLYFOLD TESTS FAILED" : "ALL POLYFOLD TESTS PASSED",
         failures, failures == 1 ? "" : "s");
  dlclose(lib);
  return failures ? 1 : 0;
}
