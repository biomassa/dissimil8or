#include "ext.h"

/* Direction: Reverse CV and the loop's direction, by moving the stock
 * voice's playhead from the audio hook, as Time Lock does. The stock voice
 * keeps its sample, interpolation, envelope and level.
 *
 * A note reads its channel's Reverse CV as it starts (above 1.5 V, until it
 * falls below 0.75 V), or in Live mode throughout, turning where it is
 * whenever the input changes side: a reversed note plays from Sample End down to Sample
 * Start, everything mirrored, in the buffer stock chose, so with stock
 * Reverse on it plays stock's reversed region the other way. The loop plays
 * Forward (as stock), Backward (play in, then go round the loop the other
 * way) or Ping-pong (play in, then turn at both ends), mirrored on a
 * reversed note. When the loop stops (a gated loop let go) the note keeps
 * its way and plays out; down at Sample Start it fades and ends.
 *
 * A controlled channel's loop is taken out of the stock stage (grain.S,
 * patch_stage_unloop), and the hook goes round or turns itself, before the
 * stage would read past the loop's end. The voice reads frame p + step
 * after a write of p, so a write aims a step short of where the next frame
 * should read. With a Turn XFade a turn or a jump round the loop
 * crossfades: the way the note was going plays on past it, read here from
 * the voice's buffer, fading out (sin^2) while the voice fades in, so the
 * waveform neither reverses nor steps in one frame. A Turn XFade takes a
 * Forward loop from stock for that. Without one, a turn is plain and a jump
 * splices: the step it makes in the output is carried as an offset that
 * decays, as stock's own loop splice.
 *
 * Scrub (scrub_frame) sets the playhead from a CV instead, and the rest
 * does not apply to its channel.
 *
 * Channels with Time Lock on are left alone. The hook runs after Time Lock
 * and grain mode, which read where the voice read this frame. */

#define PLAYHEAD_VECTOR       0x9ffff9c0u /* AUDIO_RENDER_PLAYHEAD_VECTOR_BASE: Q32 frames */
#define PLAYHEAD_BYTES        8u
/* The voice block the stage latched for each channel (1/32 frames). */
#define VOICE_START           0x9ffff520u
#define VOICE_LOOP_START      0x9ffff540u /* low bits: flags */
#define VOICE_LOOP_LENGTH     0x9ffff560u
#define VOICE_END             0x9ffff580u /* low bits: the zone */
#define VOICE_FRACTION_SHIFT  5u
#define VOICE_ENDED           0x9ffff8e8u /* a byte a channel: 0xff once past its end */
#define VOICE_ENDED_YES       0xffu
#define REVERSE_HIGH          9830        /* 1.5 V: a note starts reversed */
#define REVERSE_LOW           4915        /* 0.75 V: until it falls below */
#define EDGE_FRAMES           4u          /* a reversed note starts this far inside Sample End */
#define END_FADE_FRAMES       96u         /* 2 ms where a note runs out at Sample Start */
#define SPLICE_DECAY_SHIFT    6u          /* the splice offset loses 1/64 a frame */
#define INPUT_NONE            0xffu
#define FRAMES_PER_MS         48u
#define SINE_STEPS            256u        /* the quarter sine table */
#define PHASE_ONE             (1u << 16)  /* a fade's phase, Q16 */
#define SAMPLE_SHIFT          4u          /* Q31 PCM to Q27 for the cubic */
#define READ_MARGIN           4u          /* frames the cubic reads around a position */
#define VOICE_BASE            0x9ffff5c0u /* the latched read base: buffer word offset, 1/32 frames */
#define VOICE_BASE_OFFSET     0x810u      /* in it: the interpolator's window, 64.5 frames */
#define Q31_MAX               0x7fffffff
#define Q31_MIN               (-Q31_MAX - 1)

/* Each channel's zones as the voice reads them: frame 0 of the buffer it
 * plays and of its Stereo/Right partner's, the frames, and the latched base
 * that buffer gives (VOICE_BASE), to check the voice is on it. */
struct turn_zone { const s32 *pcm[2]; u32 frames, base; };
struct direction_table {
    u8 on[PRESET_CHANNELS], pair[PRESET_CHANNELS], input[PRESET_CHANNELS], loop[PRESET_CHANNELS];
    u16 fade[PRESET_CHANNELS];      /* a turn's crossfade, frames; 0: none */
    u8 live[PRESET_CHANNELS];       /* Reverse CV acts throughout the note */
    u8 scrub[PRESET_CHANNELS];      /* the Scrub CV input, or INPUT_NONE */
    u8 timelock[PRESET_CHANNELS];   /* Time Lock plays it: only Reverse CV applies (timelock_channel) */
    u32 smooth[PRESET_CHANNELS];    /* Q16: the Scrub position's share of the way to the CV a frame (Off: SCRUB_SMOOTH_MIN_MS) */
    s32 scrub_offset[PRESET_CHANNELS]; /* Q16 of the zone: where 0 V lands */
    s32 scrub_scale[PRESET_CHANNELS];  /* Q16 of the zone 5 V (32768 counts) moves */
    s32 scrub_dead[PRESET_CHANNELS];   /* Q32 of the zone SCRUB_DEAD_COUNTS move */
    s32 scrub_jump[PRESET_CHANNELS];   /* and SCRUB_JUMP_COUNTS; 0: no jumps (Smooth set) */
    struct turn_zone zone[PRESET_CHANNELS][ZONES];
};
static struct direction_table tables[2];
static volatile u32 live;
static u32 active;

enum { VOICE_IDLE, VOICE_PLAYING, VOICE_PARKED };
struct voice {
    u8 state, reversed, down, inside; /* down: playing toward Sample Start; inside: in the loop */
    u8 splice;                        /* a jump was written: the next frame splices */
    u8 starting;                      /* reversed, and not yet moved to Sample End */
    u32 fade, fade_frames;            /* frames left of the run-out fade, and its length */
    s32 offset[2], last[2][2];        /* the splice offsets; the last two outputs */
    u32 turn_phase, turn_step;        /* Q16 through a turn's crossfade; a zero step: none */
    u8 turn_zone, turn_down;          /* its zone, and the way the note was going */
    s64 turn_position;                /* Q32: where that way reads now */
    s64 scrub_follow;                 /* Q32 of the zone, unwrapped: the CV's place, its small steps settled */
    s64 scrub_position;               /* and after Smooth: where Scrub sends the voice */
    s64 scrub_speed;                  /* Q32 frames a frame: the position's last move short of a jump */
    u8 scrub_ready;                   /* scrub_position holds a place */
    u8 scrub_stepped;                 /* the last frame's CV change was SCRUB_JUMP_COUNTS or more */
};
static struct voice voices[PRESET_CHANNELS];
static u8 high[EQ_CV_INPUTS];
static u32 sine[SINE_STEPS + 1];  /* Q30 sin(pi/2 i/SINE_STEPS) */
/* sin^2 at a Q16 phase of a quarter turn, Q30: the fade-in's gain. */
static u32 fade_in_gain(u32 phase)
{
    u32 i = phase >> 8, f = phase & 0xffu;
    u32 s = i >= SINE_STEPS ? sine[SINE_STEPS] : sine[i] + (u32)(((u64)(sine[i + 1] - sine[i]) * f) >> 8);
    return (u32)(((u64)s * s) >> 30);
}


static inline s64 playhead_get(u32 c)
{
    u32 at = PLAYHEAD_VECTOR + c * PLAYHEAD_BYTES;
    return (s64)(((u64)REG32(at + 4u) << 32) | REG32(at));
}
static inline void playhead_set(u32 c, s64 value)
{
    u32 at = PLAYHEAD_VECTOR + c * PLAYHEAD_BYTES;
    REG32(at) = (u32)value;
    REG32(at + 4u) = (u32)((u64)value >> 32);
}
static inline s64 frames_q32(u32 frame) { return (s64)frame << 32; }
static inline u32 voice_frame(u32 base, u32 c) { return REG32(base + c * 4u) >> VOICE_FRACTION_SHIFT; }
static inline s32 saturate(s64 x) { return x > Q31_MAX ? Q31_MAX : x < Q31_MIN ? Q31_MIN : (s32)x; }

/* Four-point cubic through p[-1..2] at fraction f (Q31), Q27 out, as Time Lock reads. */
static inline s32 high32(s32 a, s32 b) { return (s32)(((s64)a * b) >> 32); }
static inline s32 interpolate(const s32 *p, s32 f)
{
    s32 a = p[-1] >> SAMPLE_SHIFT, b = p[0] >> SAMPLE_SHIFT, c = p[1] >> SAMPLE_SHIFT, d = p[2] >> SAMPLE_SHIFT;
    s32 c1 = (c - a) >> 1;
    s32 c2 = a - 2 * b - (b >> 1) + 2 * c - (d >> 1);
    s32 c3 = ((d - a) >> 1) + (b - c) + ((b - c) >> 1);
    s32 y = high32(c3, f) << 1;
    y = high32(y + c2, f) << 1;
    y = high32(y + c1, f) << 1;
    return y + b;
}
/* The voice's buffer read at a Q32 position, Q31; silence outside it. */
static s32 buffer_read(const s32 *pcm, u32 frames, s64 position)
{
    if (!pcm || position < frames_q32(READ_MARGIN) || position >= frames_q32(frames - READ_MARGIN)) return 0;
    return saturate((s64)interpolate(pcm + (u32)(position >> 32), (s32)((u32)position >> 1)) << SAMPLE_SHIFT);
}

/* The output after the splice offset, which a jump last frame sets from the
 * step it made against the line of the two outputs before. */
static s32 spliced(struct voice *v, u32 side, s32 sample)
{
    if (v->splice) v->offset[side] = saturate((s64)v->offset[side] + 2 * (s64)v->last[side][0] - v->last[side][1] - sample);
    s32 out = saturate((s64)sample + v->offset[side]);
    v->offset[side] -= v->offset[side] >> SPLICE_DECAY_SHIFT;
    v->last[side][1] = v->last[side][0];
    v->last[side][0] = out;
    return out;
}

static void start(struct voice *v, const struct direction_table *t, u32 c)
{
    u32 input = t->input[c];
    memset(v, 0, sizeof(*v));
    v->state = VOICE_PLAYING;
    v->reversed = input != INPUT_NONE && high[input];
    v->down = v->starting = v->reversed;
}

/* A turn: the way the note was going plays on from `next`, where it would
 * have read, while the voice turns, if the voice reads the buffer the table
 * has for its zone. */
static void turn_start(struct voice *v, const struct direction_table *t, u32 c, s64 next)
{
    u32 zone = REG32(VOICE_END + c * 4u) & (ZONES - 1u);
    const struct turn_zone *z = &t->zone[c][zone];
    if (!t->fade[c] || !z->pcm[0] || REG32(VOICE_BASE + c * 4u) != z->base) return;
    v->turn_zone = (u8)zone;
    v->turn_down = v->down;
    v->turn_position = next;
    v->turn_step = PHASE_ONE / t->fade[c];
    v->turn_phase = 0;
}

/* A turn's crossfade this frame: the way the note was going fades out
 * under the voice. */
static void turn_mix(struct voice *v, const struct direction_table *t, u32 c, s32 *mix, s64 step, u32 grains)
{
    if (!v->turn_step) return;
    const struct turn_zone *z = &t->zone[c][v->turn_zone];
    v->turn_phase += v->turn_step;
    u32 g = fade_in_gain(v->turn_phase), h = (1u << 30) - g;
    if (!grains) {
        mix[c] = saturate(((s64)mix[c] * g + (s64)buffer_read(z->pcm[0], z->frames, v->turn_position) * h) >> 30);
        if (t->pair[c]) mix[c + 1] = saturate(((s64)mix[c + 1] * g + (s64)buffer_read(z->pcm[1], z->frames, v->turn_position) * h) >> 30);
    }
    v->turn_position += v->turn_down ? -step : step;
    if (v->turn_phase >= PHASE_ONE) v->turn_step = 0;
}

/* A jump round the loop: crossfaded like a turn when the channel has a
 * Turn XFade, else spliced. */
static void wrap(struct voice *v, const struct direction_table *t, u32 c, s64 next)
{
    turn_start(v, t, c, next);
    if (!v->turn_step) v->splice = 1;
}

/* Scrub: the CV sets the playhead at Offset + CV x Scale of the zone,
 * wrapped round it (Sample Start to EDGE_FRAMES short of Sample End, so
 * stock never ends the note). The short way round, a CV change within
 * SCRUB_DEAD_COUNTS (the CV's own steps) settles over SCRUB_SETTLE_MS, so
 * slow scrubs move evenly, and a larger one passes at once, less that much;
 * Smooth (one pole) follows. The voice is moved by its step: the stage adds
 * patch_step_override in place of the pitch's, so stock reads there and
 * picks its anti-aliasing for that speed. A move past SCRUB_STEP_LIMIT is a
 * write a step short of the target, stepping at the limit. A jump (the
 * voice's way to the target differs from the position's own move by more
 * than the limit: round the seam, a zone switch; or, with Smooth Off, a CV
 * change of SCRUB_JUMP_COUNTS in a frame after one without, moving past the
 * limit) is a write stepping at the speed before it, and the output splices
 * across it as Direction's jumps do. Returns whether the channel is
 * scrubbed this frame (its loop taken from the stage, its step replaced). */
#define SCRUB_STEP_LIMIT      ((s64)32 << 32) /* frames a frame moved by a step */
#define SCRUB_DEAD_COUNTS     67              /* about four steps of a 12-bit CV (6553.6 counts a volt) */
#define SCRUB_SETTLE_MS       5u              /* how long a change within them takes */
#define SCRUB_JUMP_COUNTS     3277            /* 0.5 V in a frame: a step, not audio-rate CV */
#define SCRUB_SMOOTH_MIN_MS   1u              /* Smooth Off still smooths this much: the CV's noise is a code or two every frame */
#define SCRUB_SETTLE          ((s64)(1u << 16) / (SCRUB_SETTLE_MS * FRAMES_PER_MS)) /* Q16 a frame */
/* What the Scrub page shows: the CV and where it sends the voice. */
static struct { s32 cv; u32 at; } scrub_shown[PRESET_CHANNELS];
void direction_scrub_shown(u32 channel, s32 *cv, u32 *at)
{
    *cv = scrub_shown[channel].cv; *at = scrub_shown[channel].at;
}

static inline s64 magnitude(s64 x) { return x < 0 ? -x : x; }
static inline s64 step_clamp(s64 x) { return x >= SCRUB_STEP_LIMIT ? SCRUB_STEP_LIMIT : x <= -SCRUB_STEP_LIMIT ? -SCRUB_STEP_LIMIT : x; }

static u32 scrub_frame(u32 c, s32 *mix, const struct direction_table *t, u32 triggers)
{
    struct voice *v = &voices[c];
    u32 pair = t->pair[c], grains = grain_playing_channel() == c;
    if (!(triggers >> c & 1u)) { memset(v, 0, sizeof(*v)); v->state = VOICE_PLAYING; }
    if (v->state != VOICE_PLAYING) {
        if (BYTE(VOICE_ENDED + c) == VOICE_ENDED_YES) return 0;
        memset(v, 0, sizeof(*v));
        v->state = VOICE_PLAYING;
    }
    u32 first = voice_frame(VOICE_START, c), end = voice_frame(VOICE_END, c);
    if (end <= first + 2 * EDGE_FRAMES) return 0;
    /* This frame's output, spliced if last frame jumped. */
    if (!grains) {
        mix[c] = spliced(v, 0, mix[c]);
        if (pair) mix[c + 1] = spliced(v, 1, mix[c + 1]);
    }
    v->splice = 0;
    /* Offset + CV x Scale, as a Q32 share of the zone, round the zone. */
    s32 cv = ((volatile s16 *)EQ_CV_SAMPLES)[t->scrub[c]];
    s64 share = ((s64)t->scrub_offset[c] << 16) + (((s64)cv * t->scrub_scale[c]) << 1);
    u32 started = !v->scrub_ready, span = end - EDGE_FRAMES - first, stepped = 0, snap = 0;
    s32 moved = 0;                                     /* this frame's move, Q32 of the zone, short way */
    if (started) { v->scrub_follow = v->scrub_position = share; v->scrub_ready = 1; }
    else {
        s64 d = (s32)(u32)(share - v->scrub_follow);  /* the way round, within half the zone */
        s64 dead = t->scrub_dead[c], settle = (dead * SCRUB_SETTLE) >> 16;
        stepped = t->scrub_jump[c] && (d >= t->scrub_jump[c] || d <= -t->scrub_jump[c]);
        v->scrub_follow += d > dead ? d - dead + settle : d < -dead ? d + dead - settle : (d * SCRUB_SETTLE) >> 16;
        s64 e = (s32)(u32)(v->scrub_follow - v->scrub_position);
        snap = stepped && !v->scrub_stepped;          /* Smooth Off: a step lands at once, spliced if far */
        moved = (s32)(snap ? e : (e * (s64)t->smooth[c]) >> 16);
        v->scrub_position += moved;
    }
    u32 at = (u32)v->scrub_position;                   /* wrapped: 0 .. 1 of the zone, Q32 */
    s64 target = frames_q32(first) + (s64)((u64)span * at);
    scrub_shown[c].cv = cv; scrub_shown[c].at = at;
    /* The speed the position moved at, and the voice's way to the target:
     * they differ at a jump (round the seam, a zone switch). A note's first
     * frame moves from Sample Start, enveloped silent, unspliced. */
    s64 speed = (s64)moved * span, p = playhead_get(c), move = target - p;
    u32 jump = started || magnitude(move - speed) > SCRUB_STEP_LIMIT
            || (snap && magnitude(speed) > SCRUB_STEP_LIMIT);
    v->scrub_stepped = (u8)stepped;
    if (!jump) v->scrub_speed = speed;
    speed = step_clamp(jump ? v->scrub_speed : move);
    s32 step = (s32)(speed >> (32u - AUDIO_STEP_SHIFT));
    if (jump || speed != move) {
        s64 at_write = target - ((s64)step << (32u - AUDIO_STEP_SHIFT));
        playhead_set(c, at_write);
        if (pair) playhead_set(c + 1, at_write);
        v->splice = (u8)(jump && !started);
    }
    patch_step_override[c] = step;
    patch_step_override_mask[c] = -1;
    if (pair) { patch_step_override[c + 1] = step; patch_step_override_mask[c + 1] = -1; }
    return 1;
}

/* A channel Time Lock plays: Direction only decides which way each note
 * goes (Reverse CV, as a note starts or Live) and starts a reversed note at
 * Sample End; Time Lock plays it in its mirrored view, moving the voice and
 * going round the loop itself. Returns whether its loop is taken from the
 * stage. */
static u32 channel_frame(u32 c, s32 *mix, const s32 *steps, const struct direction_table *t, u32 triggers, u32 looping);
/* A channel Time Lock plays: Direction decides which way each note goes
 * (Reverse CV, as a note starts or Live), starts a reversed note at Sample
 * End, and turns the note where its loop direction says, reflecting the
 * voice and crossfading (Turn XFade); Time Lock plays each stretch forward
 * in the plain view or the mirrored one (direction_view: the note's way)
 * and goes round the loop within it. Returns whether the channel's loop is
 * taken from the stage. */
static u32 timelock_channel(u32 c, s32 *mix, const s32 *steps, const struct direction_table *t, u32 triggers, u32 looping)
{
    struct voice *v = &voices[c];
    u32 pair = t->pair[c];
    /* Until Time Lock has the zone's hits, Direction plays a downward note itself. */
    if (v->down && v->state == VOICE_PLAYING && !timelock_mirror_ready(c) && (triggers >> c & 1u))
        return channel_frame(c, mix, steps, t, triggers, looping);
    if (!(triggers >> c & 1u)) start(v, t, c);
    if (v->state != VOICE_PLAYING) return 0;
    if (v->down && !timelock_mirror_ready(c)) return channel_frame(c, mix, steps, t, triggers | (1u << c), looping);
    s64 step = (s64)steps[c] << (32u - AUDIO_STEP_SHIFT), p = playhead_get(c);
    turn_mix(v, t, c, mix, step, 0);
    u32 first = voice_frame(VOICE_START, c), end = voice_frame(VOICE_END, c);
    if (end <= first + 2 * EDGE_FRAMES) return v->down;
    if (v->starting) {
        s64 at = frames_q32(end - EDGE_FRAMES) - step;
        playhead_set(c, at);
        if (pair) playhead_set(c + 1, at);
        v->starting = 0;
        return 1;
    }
    if (t->live[c] && t->input[c] != INPUT_NONE && high[t->input[c]] != v->reversed) {
        turn_start(v, t, c, p + (v->down ? -step : step));
        v->reversed ^= 1;
        v->down ^= 1;
    }
    /* Turns at the loop's ends, as channel_frame: Ping-Pong both, Backward
     * the far end of the play-in. Wraps stay with the view's player. */
    u32 loop = voice_frame(VOICE_LOOP_START, c), turn = loop + voice_frame(VOICE_LOOP_LENGTH, c);
    if (turn > end) turn = end;
    u32 loops = looping >> c & 1u && turn > loop + EDGE_FRAMES;
    u32 pingpong = t->loop[c] == LOOP_DIRECTION_PING_PONG, backward = t->loop[c] == LOOP_DIRECTION_BACKWARD;
    u32 top = pingpong || (backward && !v->reversed), bottom = pingpong || (backward && v->reversed);
    s64 low = frames_q32(loop), high_ = frames_q32(turn), next = 0;
    if (loops && !v->down && top && p < high_ && p + step >= high_) {
        turn_start(v, t, c, p + step);
        next = 2 * high_ - (p + step);
        v->down = 1;
    } else if (loops && v->down && bottom && p >= low && p - step < low) {
        turn_start(v, t, c, p - step);
        next = 2 * low - (p - step);
        v->down = 0;
    }
    if (next) {
        playhead_set(c, next - step);
        if (pair) playhead_set(c + 1, next - step);
    }
    /* Downward, Time Lock goes round the loop itself; upward toward a turn,
     * stock must not go round first. */
    return v->down || (top && t->loop[c] != LOOP_DIRECTION_FORWARD);
}

/* One channel's frame; returns whether its loop is taken from the stage. */
static u32 channel_frame(u32 c, s32 *mix, const s32 *steps, const struct direction_table *t, u32 triggers, u32 looping)
{
    struct voice *v = &voices[c];
    u32 pair = t->pair[c], grains = grain_playing_channel() == c;
    if (!(triggers >> c & 1u)) start(v, t, c);
    /* A note already playing when the loop's direction is set, or one left
     * between frames (a load, a setting off and on, stock's own changes
     * to the voice), is taken up where it is, playing forward. */
    if (v->state == VOICE_IDLE) {
        if ((t->loop[c] == LOOP_DIRECTION_FORWARD && !t->fade[c] && !t->live[c]) || BYTE(VOICE_ENDED + c) == VOICE_ENDED_YES) return 0;
        memset(v, 0, sizeof(*v));
        v->state = VOICE_PLAYING;
    }
    if (!v->reversed && t->loop[c] == LOOP_DIRECTION_FORWARD && !t->fade[c] && !t->live[c]) { v->state = VOICE_IDLE; return 0; }
    if (v->state == VOICE_PARKED) {
        mix[c] = 0;
        if (pair) mix[c + 1] = 0;
        return 1;
    }
    u32 first = voice_frame(VOICE_START, c), end = voice_frame(VOICE_END, c);
    u32 loop = voice_frame(VOICE_LOOP_START, c), turn = loop + voice_frame(VOICE_LOOP_LENGTH, c);
    /* A note's block can latch a frame after its trigger (an empty one
     * before): wait for it. */
    if (end <= first + 2 * EDGE_FRAMES) return 0;
    if (turn > end) turn = end;
    s64 step = (s64)steps[c] << (32u - AUDIO_STEP_SHIFT), p = playhead_get(c);
    if (BYTE(VOICE_ENDED + c) == VOICE_ENDED_YES && p >= frames_q32(end)) { v->state = VOICE_IDLE; return 0; }

    /* This frame's output: the splice, and the run-out fade. */
    if (!grains) {
        mix[c] = spliced(v, 0, mix[c]);
        if (pair) mix[c + 1] = spliced(v, 1, mix[c + 1]);
    }
    v->splice = 0;
    turn_mix(v, t, c, mix, step, grains);
    if (v->fade) {
        s64 g = ((s64)--v->fade << 31) / v->fade_frames;
        mix[c] = (s32)(((s64)mix[c] * g) >> 31);
        if (pair) mix[c + 1] = (s32)(((s64)mix[c + 1] * g) >> 31);
    }

    /* A reversed note starts at Sample End: stock read Sample Start this
     * frame, at the envelope's start. */
    s64 next;
    if (v->starting) { next = frames_q32(end - EDGE_FRAMES); v->starting = 0; }
    else {
        /* Live Reverse CV: the note follows the input, turning where it is. */
        if (t->live[c] && t->input[c] != INPUT_NONE && high[t->input[c]] != v->reversed) {
            turn_start(v, t, c, p + (v->down ? -step : step));
            v->reversed ^= 1;
            v->down ^= 1;
        }
        s64 velocity = v->down ? -step : step;
        next = p + velocity;
        u32 loops = looping >> c & 1u && turn > loop + EDGE_FRAMES;
        if (!loops) v->inside = 0;
        else if (p >= frames_q32(loop) && p < frames_q32(turn)) v->inside = 1;
        /* Which way the loop goes round: with the note, against it, or both. */
        s32 round = t->loop[c] == LOOP_DIRECTION_PING_PONG ? 0 : (t->loop[c] == LOOP_DIRECTION_FORWARD) == !v->reversed ? 1 : -1;
        s64 low = frames_q32(loop), high_ = frames_q32(turn), length = high_ - low;
        if (v->inside && velocity > 0 && next >= high_) {
            if (round > 0) { wrap(v, t, c, next); next -= length; }
            else { turn_start(v, t, c, next); next = 2 * high_ - next; v->down ^= 1; }
        } else if (v->inside && velocity < 0 && next < low) {
            if (round < 0) { wrap(v, t, c, next); next += length; }
            else { turn_start(v, t, c, next); next = 2 * low - next; v->down ^= 1; }
        }
        if (v->inside && next < low) next = low;     /* a step longer than the loop */
        if (v->inside && next >= high_) next = high_ - 1;
        /* Played out downward: fade, then end where stock ends a note. */
        if (!v->inside && velocity < 0) {
            s64 left = next - frames_q32(first + EDGE_FRAMES);
            if (left <= 0 || (v->fade_frames && !v->fade)) {
                playhead_set(c, frames_q32(end + 1u) - step);
                if (pair) playhead_set(c + 1, frames_q32(end + 1u) - step);
                v->state = VOICE_PARKED;
                return 1;
            }
            if (!v->fade && left < -velocity * END_FADE_FRAMES) {
                v->fade_frames = v->fade = (u32)(left / -velocity) + 1u;
            }
        }
    }
    if (next != p + step) {
        playhead_set(c, next - step);
        if (pair) playhead_set(c + 1, next - step);
    }
    return 1;
}

/* The audio interrupt's frame, from grain mode's hook, after Time Lock and grains. */
void direction_frame(s32 *mix, const s32 *steps)
{
    const struct direction_table *t = &tables[live];
    u32 triggers = patch_stage_bits[STAGE_TRIGGERS], looping = patch_stage_bits[STAGE_LOOPING], unloop = 0;
    /* Only the inputs a channel reads for Reverse CV. */
    for (u32 c = 0; c < PRESET_CHANNELS; ++c) {
        u32 n = t->input[c];
        if (!t->on[c] || n == INPUT_NONE) continue;
        s32 cv = ((volatile s16 *)EQ_CV_SAMPLES)[n];
        if (cv > REVERSE_HIGH) high[n] = 1; else if (cv < REVERSE_LOW) high[n] = 0;
    }
    u32 scrubbed = 0;
    for (u32 c = 0; c < PRESET_CHANNELS; ++c) {
        if (!t->on[c]) { voices[c].state = VOICE_IDLE; continue; }
        u32 lanes = (1u << c) | ((u32)t->pair[c] << (c + 1));
        if (t->timelock[c]) {
            if (timelock_channel(c, mix, steps, t, triggers, looping)) unloop |= lanes;
        } else if (t->scrub[c] != INPUT_NONE) {
            if (scrub_frame(c, mix, t, triggers)) { unloop |= lanes; scrubbed |= lanes; }
        } else if (channel_frame(c, mix, steps, t, triggers, looping)) unloop |= lanes;
    }
    patch_stage_unloop[STAGE_LOOPING] = (u8)unloop;
    for (u32 l = 0; l < PRESET_CHANNELS; ++l) if (!(scrubbed >> l & 1u)) patch_step_override_mask[l] = 0;
}

/* Whether channel's voice now plays toward Sample Start, for grain mode. */
/* Time Lock's view for the channel's note (timelock.c): 1 mirrored while it
 * plays reversed. */
u32 direction_view(u32 channel)
{
    const struct direction_table *t = &tables[live];
    const struct voice *v = &voices[channel];
    return channel < PRESET_CHANNELS && t->timelock[channel] && v->state == VOICE_PLAYING && v->down
           && timelock_mirror_ready(channel);
}

int direction_down(u32 channel)
{
    const struct direction_table *t = &tables[live];
    return channel < PRESET_CHANNELS && t->on[channel] && voices[channel].state == VOICE_PLAYING && voices[channel].down;
}

int direction_active(void) { return active != 0; }

/* Rossum's pages a Scrub channel ignores say so on the top line as they
 * open (the editor record's page and channel, as eq_panel.c reads them). */
#define EDITOR_PAGE_STATE     0x58u
#define EDITOR_CHANNEL        0x5cu
#define PITCH_PAGE_STATE      9u
#define LOOP_PAGE_STATE       17u
#define STATUS_MODE_STANDING  1u          /* a message that stays, as the Loop page's hint */
static void scrub_notices(void)
{
    static u32 seen_page = ~0u, seen_channel = ~0u;
    static const char *waiting;     /* shown once the top line is free, while the page stays */
    static u32 showing;             /* ours is on the top line */
    u32 page = REG32(EQ_EDITOR + EDITOR_PAGE_STATE), c = REG32(EQ_EDITOR + EDITOR_CHANNEL) & 7u;
    if (page != seen_page || c != seen_channel) {
        seen_page = page; seen_channel = c; waiting = 0;
        /* Ours is about the page and channel left: it goes with them. The
         * band keeps its last text drawn, so it is written over. */
        if (showing) status_show("");
        showing = 0;
        u32 m = c && channel_record(c)[CHANNEL_MODE] == CHANNEL_MODE_STEREO_RIGHT ? c - 1u : c;
        if (direction_scrub_input[m] && !timelock_wanted(m))
            /* With Grain on, pitch still sets the grains' pitch. */
            waiting = page == PITCH_PAGE_STATE ? (patch_grains[m].value[GRAIN_ON] ? "Scrub: affects grains" : "Scrub: pitch ignored")
                    : page == LOOP_PAGE_STATE ? "Scrub: loop ignored" : 0;
    }
    /* Stock's own messages go first, but for the Loop page's standing hint,
     * which is about the loop the channel ignores. */
    u8 mode = BYTE(UI_OPERATION_STATUS_STATE + UI_OPERATION_STATUS_MODE);
    if (waiting && (mode == UI_OPERATION_STATUS_MODE_IDLE || (mode == STATUS_MODE_STANDING && page == LOOP_PAGE_STATE))) {
        status_show(waiting);
        waiting = 0;
        showing = 1;
    }
}

/* A channel's zones as its voice reads them, for the turn crossfade: the
 * buffers as grain mode finds them (grains.c, ranges_build). */
static void build_zones(struct direction_table *t, u32 c)
{
    u32 reversed = channel_record(c)[CHANNEL_REVERSE] ? 2u : 0u;
    for (u32 z = 0; z < ZONES; ++z) {
        const u8 *zone = zone_record(c, z), *sample = zone[0] ? ready_sample(c, z) : 0;
        if (!sample) continue;
        u32 side = t->pair[c] ? 0 : zone[ZONE_SIDE] & 1u;
        u32 left = REG32((u32)sample + SAMPLE_BUFFER_0 + (reversed + side) * 4u);
        u32 right = t->pair[c] ? REG32((u32)sample + SAMPLE_BUFFER_0 + (reversed + 1u) * 4u) : 0;
        if (!left) continue;
        struct turn_zone *tz = &t->zone[c][z];
        tz->pcm[0] = (const s32 *)left + SAMPLE_GUARD_FRAMES;
        tz->pcm[1] = right ? (const s32 *)right + SAMPLE_GUARD_FRAMES : 0;
        tz->frames = REG32((u32)sample + SAMPLE_FRAMES);
        tz->base = (left - 0x80000000u) / 4u * 32u + VOICE_BASE_OFFSET;
    }
}

void direction_foreground(void)
{
    scrub_notices();
    u32 next = live ^ 1u, any = 0;
    struct direction_table *t = &tables[next];
    memset(t, 0, sizeof(*t));
    memset(t->scrub, INPUT_NONE, sizeof(t->scrub));
    for (u32 c = 0; c < PRESET_CHANNELS; ++c) {
        if (channel_record(c)[CHANNEL_MODE] == CHANNEL_MODE_STEREO_RIGHT) continue;
        s32 input = eq_cv_input(direction_reverse_input[c] + EQ_CV_SOURCE_OFF, c);
        t->input[c] = input < 0 ? INPUT_NONE : (u8)input;
        t->loop[c] = direction_loop[c] < LOOP_DIRECTIONS ? direction_loop[c] : LOOP_DIRECTION_FORWARD;
        t->fade[c] = (u16)((direction_turn_fade[c] <= TURN_FADE_MS_MAX ? direction_turn_fade[c] : TURN_FADE_MS_MAX) * FRAMES_PER_MS);
        t->pair[c] = c + 1 < PRESET_CHANNELS && channel_record(c + 1)[CHANNEL_MODE] == CHANNEL_MODE_STEREO_RIGHT;
        if (timelock_wanted(c)) {
            /* Time Lock plays it; Direction turns it (timelock_channel). */
            if (input < 0 && t->loop[c] == LOOP_DIRECTION_FORWARD) continue;
            t->timelock[c] = t->on[c] = 1;
            t->live[c] = input >= 0 && direction_reverse_mode[c] == REVERSE_MODE_LIVE;
            any = 1;
            build_zones(t, c);
            continue;
        }
        t->live[c] = input >= 0 && direction_reverse_mode[c] == REVERSE_MODE_LIVE;
        s32 scrub = eq_cv_input(direction_scrub_input[c] + EQ_CV_SOURCE_OFF, c);
        u32 smooth = direction_scrub_smooth[c] <= SCRUB_SMOOTH_MS_MAX ? direction_scrub_smooth[c] : SCRUB_SMOOTH_MS_MAX;
        t->scrub[c] = scrub < 0 ? INPUT_NONE : (u8)scrub;
        t->smooth[c] = (1u << 16) / ((smooth ? smooth : SCRUB_SMOOTH_MIN_MS) * FRAMES_PER_MS);
        /* Offset in tenths of a percent, Scale in percent, as Q16 of the zone. */
        t->scrub_offset[c] = ((s32)direction_scrub_offset[c] + SCRUB_OFFSET_DEFAULT) * 65536 / SCRUB_OFFSET_MAX;
        t->scrub_scale[c] = ((s32)direction_scrub_scale[c] + SCRUB_SCALE_DEFAULT) * 65536 / 100;
        s32 reach = 2 * (t->scrub_scale[c] < 0 ? -t->scrub_scale[c] : t->scrub_scale[c]); /* Q32 of the zone a count moves */
        t->scrub_dead[c] = SCRUB_DEAD_COUNTS * reach;
        t->scrub_jump[c] = smooth ? 0 : SCRUB_JUMP_COUNTS * reach;
        if (input < 0 && scrub < 0 && t->loop[c] == LOOP_DIRECTION_FORWARD && !t->fade[c]) continue;
        t->on[c] = 1;
        any = 1;
        build_zones(t, c);
    }
    if (memcmp(t, &tables[live], sizeof(*t))) {
        MEMORY_BARRIER();
        live = next;
    }
    if (any != active) {
        active = any;
        audio_hook_update();
        /* With the hook gone nothing clears the stage's loops: give them back. */
        if (!any) {
            MEMORY_BARRIER();
            patch_stage_unloop[STAGE_LOOPING] = 0;
            for (u32 l = 0; l < PRESET_CHANNELS; ++l) patch_step_override_mask[l] = 0;
        }
    }
}

void direction_init(void)
{
    /* sin(pi/2 i/256) by rotation in Q30, as Time Lock's table. */
    s64 co = 1073721611, si = 6588356, x = 1 << 30, y = 0;
    for (u32 i = 0; i <= SINE_STEPS; ++i) {
        sine[i] = (u32)(y < 0 ? 0 : y > (1 << 30) ? (1 << 30) : y);
        s64 nx = (x * co - y * si) >> 30, ny = (x * si + y * co) >> 30;
        x = nx; y = ny;
    }
    sine[SINE_STEPS] = 1u << 30;
    memset(tables, 0, sizeof(tables));
    memset(voices, 0, sizeof(voices));
    live = 0; active = 0;
}
