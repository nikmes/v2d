#include "v2d_mixer.h"

#include <math.h>
#include <string.h>

static const float k_pi = 3.14159265358979323846f;

void v2d__mixer_init(V2dMixer *m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->master = 1.0f;
}

static void voice_clear(V2dMixer *m, V2dMixerVoice *v)
{
    (void)m;
    volatile int *owner = v->owner_playing;
    memset(v, 0, sizeof(*v));
    v->slot = -1;
    v->loop = V2D_MIX_LOOP_NONE;
    if (owner) *owner = 0;
}

int v2d__mixer_active_voices(const V2dMixer *m)
{
    if (!m) return 0;
    int n = 0;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active) n++;
    }
    return n;
}

static V2dMixerVoice *find_sound_voice(V2dMixer *m, int slot)
{
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        V2dMixerVoice *v = &m->voices[i];
        if (v->active && !v->is_music && v->slot == slot) return v;
    }
    return NULL;
}

static V2dMixerVoice *find_music_voice(V2dMixer *m, int music_slot)
{
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        V2dMixerVoice *v = &m->voices[i];
        if (v->active && v->is_music && v->slot == music_slot) return v;
    }
    return NULL;
}

static V2dMixerVoice *alloc_voice(V2dMixer *m)
{
    V2dMixerVoice *v = NULL;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (!m->voices[i].active) {
            v = &m->voices[i];
            break;
        }
    }
    if (v) return v;
    /* Steal the oldest sound voice first; only steal music if no sound is active. */
    for (int pass = 0; pass < 2 && !v; pass++) {
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < V2D_MIX_VOICES; i++) {
            V2dMixerVoice *cand = &m->voices[i];
            if (!cand->active) continue;
            if ((pass == 0 && cand->is_music) || (pass == 1 && !cand->is_music)) continue;
            if (cand->start_seq < oldest) {
                oldest = cand->start_seq;
                v = cand;
            }
        }
    }
    if (!v) return NULL;
    voice_clear(m, v);
    m->stolen++;
    return v;
}

void v2d__mixer_update_peak(V2dMixer *m);
void v2d__mixer_update_peak(V2dMixer *m)
{
    uint32_t active = 0;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active) active++;
    }
    if (active > m->voices_peak) m->voices_peak = active;
}

int v2d__mixer_start_voice(V2dMixer *m, int slot, uint32_t gen, const int16_t *pcm,
                           uint32_t frames, uint32_t rate, int channels, float volume,
                           float pitch, float pan, int loop, uint32_t loop_start,
                           uint32_t loop_end, volatile int *owner_playing)
{
    if (!m || !pcm || frames == 0 || rate == 0 || (channels != 1 && channels != 2)) return -1;

    V2dMixerVoice *v = find_sound_voice(m, slot);
    if (v) {
        /* Re-triggering a playing sound: keep the old waveform as a short
         * release tail in a free voice slot so the cut is click-free. */
        int tail_idx = -1;
        for (int i = 0; i < V2D_MIX_VOICES; i++) {
            if (!m->voices[i].active) {
                tail_idx = i;
                break;
            }
        }
        if (tail_idx >= 0) {
            V2dMixerVoice *t = &m->voices[tail_idx];
            *t = *v;
            t->active = 1;
            t->slot = -1;
            t->owner_playing = NULL;
            t->stopping = 1;
            if (t->fade == V2D_MIX_FADE_ATTACK) {
                int j = (V2D_MIX_FADE_FRAMES - 2) - t->fade_pos;
                if (j < 0) j = 0;
                t->fade_pos = j;
            } else if (t->fade != V2D_MIX_FADE_RELEASE) {
                t->fade_pos = 0;
            }
            t->fade = V2D_MIX_FADE_RELEASE;
        }
    } else {
        v = alloc_voice(m);
    }
    if (!v) return -1;

    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->slot = slot;
    v->gen = gen;
    v->pcm = pcm;
    v->frames = frames;
    v->rate = rate;
    v->channels = channels;
    v->volume = volume;
    v->pitch = pitch;
    v->pan = pan;
    v->pos = 0.0;
    v->start_seq = ++m->seq;
    v->fade = V2D_MIX_FADE_ATTACK;
    v->fade_pos = 0;
    v->loop = loop;
    v->loop_start = loop_start;
    v->loop_end = loop_end;
    v->owner_playing = owner_playing;
    if (owner_playing) *owner_playing = 1;
    v2d__mixer_update_peak(m);
    return (int)(v - m->voices);
}

int v2d__mixer_start_music(V2dMixer *m, int music_slot, uint32_t gen, V2dMusicShared *ms,
                           float volume, float pitch, float pan)
{
    if (!m || !ms) return -1;
    V2dMixerVoice *v = find_music_voice(m, music_slot);
    if (!v) v = alloc_voice(m);
    if (!v) return -1;
    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->is_music = 1;
    v->slot = music_slot;
    v->gen = gen;
    v->music = ms;
    v->volume = volume;
    v->pitch = pitch;
    v->pan = pan;
    v->pos = (double)__atomic_load_n(&ms->read_pos, __ATOMIC_ACQUIRE);
    v->start_seq = ++m->seq;
    v->fade = V2D_MIX_FADE_ATTACK;
    v->fade_pos = 0;
    v->loop = V2D_MIX_LOOP_NONE;
    v2d__mixer_update_peak(m);
    return (int)(v - m->voices);
}

void v2d__mixer_stop_slot(V2dMixer *m, int slot)
{
    if (!m) return;
    V2dMixerVoice *v = find_sound_voice(m, slot);
    if (v && !v->stopping) {
        v->stopping = 1;
        v->fade = V2D_MIX_FADE_RELEASE;
        v->fade_pos = 0;
    }
}

void v2d__mixer_kill_slot(V2dMixer *m, int slot)
{
    if (!m) return;
    V2dMixerVoice *v = find_sound_voice(m, slot);
    if (v) {
        volatile int *owner = v->owner_playing;
        if (owner) *owner = 0;
        memset(v, 0, sizeof(*v));
        v->slot = -1;
        v->loop = V2D_MIX_LOOP_NONE;
    }
    /* Release tails hold a raw PCM pointer; drop them when a sound unloads. */
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        V2dMixerVoice *t = &m->voices[i];
        if (t->active && !t->is_music && t->slot < 0) voice_clear(m, t);
    }
}

void v2d__mixer_pause_slot(V2dMixer *m, int slot)
{
    if (!m) return;
    V2dMixerVoice *v = find_sound_voice(m, slot);
    if (v) v->paused = 1;
}

void v2d__mixer_resume_slot(V2dMixer *m, int slot)
{
    if (!m) return;
    V2dMixerVoice *v = find_sound_voice(m, slot);
    if (v) v->paused = 0;
}

void v2d__mixer_set_volume(V2dMixer *m, int slot, float volume)
{
    if (!m) return;
    V2dMixerVoice *v = find_sound_voice(m, slot);
    if (v) v->volume = volume;
}

void v2d__mixer_set_pitch(V2dMixer *m, int slot, float pitch)
{
    if (!m) return;
    V2dMixerVoice *v = find_sound_voice(m, slot);
    if (v) v->pitch = pitch;
}

void v2d__mixer_set_pan(V2dMixer *m, int slot, float pan)
{
    if (!m) return;
    V2dMixerVoice *v = find_sound_voice(m, slot);
    if (v) v->pan = pan;
}

void v2d__mixer_set_master(V2dMixer *m, float master)
{
    if (m) m->master = master;
}

/* ---- music voice controls ---- */

void v2d__mixer_kill_music(V2dMixer *m, int music_slot)
{
    if (!m) return;
    V2dMixerVoice *v = find_music_voice(m, music_slot);
    if (v) {
        memset(v, 0, sizeof(*v));
        v->slot = -1;
        v->loop = V2D_MIX_LOOP_NONE;
    }
}

void v2d__mixer_pause_music(V2dMixer *m, int music_slot)
{
    if (!m) return;
    V2dMixerVoice *v = find_music_voice(m, music_slot);
    if (v) v->paused = 1;
}

void v2d__mixer_resume_music(V2dMixer *m, int music_slot)
{
    if (!m) return;
    V2dMixerVoice *v = find_music_voice(m, music_slot);
    if (v) v->paused = 0;
}

void v2d__mixer_set_volume_music(V2dMixer *m, int music_slot, float volume)
{
    if (!m) return;
    V2dMixerVoice *v = find_music_voice(m, music_slot);
    if (v) v->volume = volume;
}

void v2d__mixer_set_pitch_music(V2dMixer *m, int music_slot, float pitch)
{
    if (!m) return;
    V2dMixerVoice *v = find_music_voice(m, music_slot);
    if (v) v->pitch = pitch;
}

void v2d__mixer_set_pan_music(V2dMixer *m, int music_slot, float pan)
{
    if (!m) return;
    V2dMixerVoice *v = find_music_voice(m, music_slot);
    if (v) v->pan = pan;
}

void v2d__mixer_music_epoch(V2dMixer *m, int music_slot, uint64_t seek_pos)
{
    if (!m) return;
    V2dMixerVoice *v = find_music_voice(m, music_slot);
    if (!v) return;
    v->pos = (double)seek_pos;
    v->frames_accum = 0.0;
    v->underrun_seq = 0;
}

static int16_t clamp_s16(float v)
{
    long s = lrintf(v);
    if (s > 32767) s = 32767;
    if (s < -32768) s = -32768;
    return (int16_t)s;
}

static float voice_sample(const V2dMixerVoice *v, uint32_t idx, int channel)
{
    if (idx >= v->frames) return 0.0f;
    const int16_t *p = v->pcm + (size_t)idx * (size_t)v->channels;
    return (float)p[v->channels > 1 ? channel : 0];
}

void v2d__mixer_render(V2dMixer *m, int16_t *out, int frames)
{
    if (!out || frames <= 0) return;
    if (!m) {
        memset(out, 0, (size_t)frames * 2u * sizeof(int16_t));
        return;
    }
    m->render_seq++;

    typedef struct MixRun {
        float base_l, base_r;
        double step;
        const int16_t *ring;
        uint64_t write_pos;
        uint64_t fp;
        double accum;
        uint32_t total;
        uint32_t mask;
        int ch;
        int eof;
        int looping;
        int primed;
        int finish;
    } MixRun;
    MixRun run[V2D_MIX_VOICES];
    memset(run, 0, sizeof(run));

    for (int vi = 0; vi < V2D_MIX_VOICES; vi++) {
        V2dMixerVoice *v = &m->voices[vi];
        MixRun *r = &run[vi];
        if (!v->active) continue;
        float pan = v->pan;
        if (pan < -1.0f) pan = -1.0f;
        if (pan > 1.0f) pan = 1.0f;
        float angle = (pan + 1.0f) * (k_pi * 0.25f);
        r->base_l = cosf(angle) * v->volume;
        r->base_r = sinf(angle) * v->volume;
        if (v->is_music) {
            V2dMusicShared *ms = v->music;
            if (!ms) {
                memset(v, 0, sizeof(*v));
                v->slot = -1;
                v->loop = V2D_MIX_LOOP_NONE;
                continue;
            }
            r->step = (double)ms->rate * (double)v->pitch / (double)V2D_MIX_SAMPLE_RATE;
            r->ring = ms->ring;
            r->write_pos = __atomic_load_n(&ms->write_pos, __ATOMIC_ACQUIRE);
            r->fp = __atomic_load_n(&ms->frames_played, __ATOMIC_RELAXED);
            r->accum = v->frames_accum;
            r->total = ms->total_frames;
            r->mask = ms->capacity_frames - 1u;
            r->ch = ms->channels;
            r->eof = __atomic_load_n(&ms->eof, __ATOMIC_ACQUIRE) != 0;
            r->looping = __atomic_load_n(&ms->looping, __ATOMIC_RELAXED) != 0;
            r->primed = __atomic_load_n(&ms->primed, __ATOMIC_RELAXED) != 0;
        } else {
            r->step = (double)v->rate * (double)v->pitch / (double)V2D_MIX_SAMPLE_RATE;
        }
    }

    for (int i = 0; i < frames; i++) {
        float acc_l = 0.0f;
        float acc_r = 0.0f;

        for (int vi = 0; vi < V2D_MIX_VOICES; vi++) {
            V2dMixerVoice *v = &m->voices[vi];
            if (!v->active || v->paused) continue;
            MixRun *r = &run[vi];
            if (v->is_music && r->finish) continue;

            float s_l = 0.0f;
            float s_r = 0.0f;

            if (v->is_music) {
                V2dMusicShared *ms = v->music;
                uint64_t idx = (uint64_t)v->pos;
                if (idx >= r->write_pos) {
                    if (r->eof) {
                        r->finish = 1;
                        continue;
                    }
                    if (r->primed && v->underrun_seq != m->render_seq) {
                        v->underrun_seq = m->render_seq;
                        __atomic_add_fetch(&ms->underruns, 1u, __ATOMIC_RELAXED);
                    }
                    continue;
                }
                double frac = v->pos - (double)idx;
                uint64_t idx1 = idx + 1u;
                int have1 = idx1 < r->write_pos;
                uint32_t b0 = (uint32_t)(idx & (uint64_t)r->mask) * (uint32_t)r->ch;
                uint32_t b1 = (uint32_t)(idx1 & (uint64_t)r->mask) * (uint32_t)r->ch;
                if (r->ch == 1) {
                    float a0 = (float)r->ring[b0];
                    float a1;
                    if (have1) {
                        a1 = (float)r->ring[b1];
                    } else {
                        a1 = a0;
                        if (!r->eof && r->primed && v->underrun_seq != m->render_seq) {
                            v->underrun_seq = m->render_seq;
                            __atomic_add_fetch(&ms->underruns, 1u, __ATOMIC_RELAXED);
                        }
                    }
                    s_l = a0 + (a1 - a0) * (float)frac;
                    s_r = s_l;
                } else {
                    float l0 = (float)r->ring[b0];
                    float r0 = (float)r->ring[b0 + 1u];
                    float l1, r1;
                    if (have1) {
                        l1 = (float)r->ring[b1];
                        r1 = (float)r->ring[b1 + 1u];
                    } else {
                        l1 = l0;
                        r1 = r0;
                        if (!r->eof && r->primed && v->underrun_seq != m->render_seq) {
                            v->underrun_seq = m->render_seq;
                            __atomic_add_fetch(&ms->underruns, 1u, __ATOMIC_RELAXED);
                        }
                    }
                    s_l = l0 + (l1 - l0) * (float)frac;
                    s_r = r0 + (r1 - r0) * (float)frac;
                }
            } else {
                uint32_t le = v->frames;
                uint32_t ls = 0;
                int looping = v->loop != V2D_MIX_LOOP_NONE && v->frames > 0;
                if (v->loop == V2D_MIX_LOOP_RANGE) {
                    ls = v->loop_start;
                    le = v->loop_end;
                    if (le > v->frames) le = v->frames;
                    if (ls >= le) looping = 0;
                }
                if (looping) {
                    if (v->pos >= (double)le) {
                        double len = (double)(le - ls);
                        v->pos = (double)ls + fmod(v->pos - (double)ls, len);
                        if (v->pos < (double)ls) v->pos = (double)ls;
                    }
                } else if (v->pos >= (double)v->frames) {
                    voice_clear(m, v);
                    continue;
                }

                uint32_t idx = (uint32_t)v->pos;
                double frac = v->pos - (double)idx;
                if (v->channels == 1) {
                    float s0 = voice_sample(v, idx, 0);
                    float s1;
                    if (idx + 1u < (looping ? le : v->frames)) s1 = voice_sample(v, idx + 1u, 0);
                    else if (looping) s1 = voice_sample(v, ls, 0);
                    else s1 = 0.0f;
                    s_l = s0 + (s1 - s0) * (float)frac;
                    s_r = s_l;
                } else {
                    float l0 = voice_sample(v, idx, 0);
                    float r0 = voice_sample(v, idx, 1);
                    float l1, r1;
                    if (idx + 1u < (looping ? le : v->frames)) {
                        l1 = voice_sample(v, idx + 1u, 0);
                        r1 = voice_sample(v, idx + 1u, 1);
                    } else if (looping) {
                        l1 = voice_sample(v, ls, 0);
                        r1 = voice_sample(v, ls, 1);
                    } else {
                        l1 = r1 = 0.0f;
                    }
                    s_l = l0 + (l1 - l0) * (float)frac;
                    s_r = r0 + (r1 - r0) * (float)frac;
                }
            }

            float fade_gain = 1.0f;
            if (v->fade == V2D_MIX_FADE_ATTACK) {
                fade_gain = (float)(v->fade_pos + 1) / (float)V2D_MIX_FADE_FRAMES;
            } else if (v->fade == V2D_MIX_FADE_RELEASE) {
                fade_gain = 1.0f - (float)(v->fade_pos + 1) / (float)V2D_MIX_FADE_FRAMES;
            }
            acc_l += s_l * (r->base_l * fade_gain * m->master);
            acc_r += s_r * (r->base_r * fade_gain * m->master);

            if (v->fade == V2D_MIX_FADE_ATTACK) {
                v->fade_pos++;
                if (v->fade_pos >= V2D_MIX_FADE_FRAMES) v->fade = V2D_MIX_FADE_NONE;
            } else if (v->fade == V2D_MIX_FADE_RELEASE) {
                v->fade_pos++;
                if (v->fade_pos >= V2D_MIX_FADE_FRAMES) {
                    voice_clear(m, v);
                    continue;
                }
            }

            if (v->is_music) {
                v->pos += r->step;
                r->accum += r->step;
                if (r->accum >= 1.0) {
                    uint64_t whole = (uint64_t)r->accum;
                    r->accum -= (double)whole;
                    r->fp += whole;
                    if (r->total > 0) {
                        if (r->looping) r->fp %= r->total;
                        else if (r->fp > r->total) r->fp = r->total;
                    }
                }
                if (r->eof && v->pos >= (double)r->total) r->finish = 1;
                continue;
            }

            if (v->stopping && v->fade != V2D_MIX_FADE_RELEASE) {
                v->fade = V2D_MIX_FADE_RELEASE;
                v->fade_pos = 0;
            }

            v->pos += r->step;
            if (!v->loop && v->pos >= (double)v->frames) {
                voice_clear(m, v);
            } else if (v->loop == V2D_MIX_LOOP_RANGE && v->loop_end > v->loop_start &&
                       v->pos >= (double)v->loop_end) {
                double len = (double)(v->loop_end - v->loop_start);
                v->pos = (double)v->loop_start + fmod(v->pos - (double)v->loop_start, len);
                if (v->pos < (double)v->loop_start) v->pos = (double)v->loop_start;
            } else if (v->loop == V2D_MIX_LOOP_WHOLE && v->pos >= (double)v->frames) {
                v->pos = fmod(v->pos, (double)v->frames);
            }
        }

        if (acc_l > 32767.0f || acc_l < -32768.0f) m->clipped++;
        if (acc_r > 32767.0f || acc_r < -32768.0f) m->clipped++;
        out[i * 2] = clamp_s16(acc_l);
        out[i * 2 + 1] = clamp_s16(acc_r);
    }

    for (int vi = 0; vi < V2D_MIX_VOICES; vi++) {
        V2dMixerVoice *v = &m->voices[vi];
        MixRun *r = &run[vi];
        if (!v->active || !v->is_music || !v->music) continue;
        V2dMusicShared *ms = v->music;
        if (r->finish) {
            __atomic_store_n(&ms->state, V2D_MUSIC_STOPPED, __ATOMIC_RELAXED);
            __atomic_store_n(&ms->frames_played, 0ull, __ATOMIC_RELAXED);
            __atomic_store_n(&ms->read_pos, (uint64_t)v->pos, __ATOMIC_RELAXED);
            memset(v, 0, sizeof(*v));
            v->slot = -1;
            v->loop = V2D_MIX_LOOP_NONE;
            continue;
        }
        v->frames_accum = r->accum;
        __atomic_store_n(&ms->frames_played, r->fp, __ATOMIC_RELAXED);
        __atomic_store_n(&ms->read_pos, (uint64_t)v->pos, __ATOMIC_RELAXED);
    }
}
