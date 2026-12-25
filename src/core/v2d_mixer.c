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
    int slot = v->slot;
    volatile int *owner = v->owner_playing;
    (void)m;
    memset(v, 0, sizeof(*v));
    v->slot = -1;
    v->loop = V2D_MIX_LOOP_NONE;
    (void)slot;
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

int v2d__mixer_start_voice(V2dMixer *m, int slot, uint32_t gen, const int16_t *pcm,
                           uint32_t frames, uint32_t rate, int channels, float volume,
                           float pitch, float pan, int loop, uint32_t loop_start,
                           uint32_t loop_end, volatile int *owner_playing)
{
    if (!m || !pcm || frames == 0 || rate == 0 || (channels != 1 && channels != 2)) return -1;

    V2dMixerVoice *v = NULL;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active && m->voices[i].slot == slot) {
            v = &m->voices[i];
            break;
        }
    }
    if (!v) {
        for (int i = 0; i < V2D_MIX_VOICES; i++) {
            if (!m->voices[i].active) {
                v = &m->voices[i];
                break;
            }
        }
    }
    if (!v) {
        /* Steal the oldest started voice. */
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < V2D_MIX_VOICES; i++) {
            if (m->voices[i].active && m->voices[i].start_seq < oldest) {
                oldest = m->voices[i].start_seq;
                v = &m->voices[i];
            }
        }
        if (!v) return -1;
        voice_clear(m, v);
        m->stolen++;
    }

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

    uint32_t active = 0;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active) active++;
    }
    if (active > m->voices_peak) m->voices_peak = active;
    return (int)(v - m->voices);
}

void v2d__mixer_stop_slot(V2dMixer *m, int slot)
{
    if (!m) return;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        V2dMixerVoice *v = &m->voices[i];
        if (v->active && v->slot == slot && !v->stopping) {
            v->stopping = 1;
            v->fade = V2D_MIX_FADE_RELEASE;
            v->fade_pos = 0;
            return;
        }
    }
}

void v2d__mixer_kill_slot(V2dMixer *m, int slot)
{
    if (!m) return;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        V2dMixerVoice *v = &m->voices[i];
        if (v->active && v->slot == slot) {
            volatile int *owner = v->owner_playing;
            if (owner) *owner = 0;
            memset(v, 0, sizeof(*v));
            v->slot = -1;
            v->loop = V2D_MIX_LOOP_NONE;
        }
    }
}

void v2d__mixer_pause_slot(V2dMixer *m, int slot)
{
    if (!m) return;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active && m->voices[i].slot == slot) m->voices[i].paused = 1;
    }
}

void v2d__mixer_resume_slot(V2dMixer *m, int slot)
{
    if (!m) return;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active && m->voices[i].slot == slot) m->voices[i].paused = 0;
    }
}

void v2d__mixer_set_volume(V2dMixer *m, int slot, float volume)
{
    if (!m) return;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active && m->voices[i].slot == slot) m->voices[i].volume = volume;
    }
}

void v2d__mixer_set_pitch(V2dMixer *m, int slot, float pitch)
{
    if (!m) return;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active && m->voices[i].slot == slot) m->voices[i].pitch = pitch;
    }
}

void v2d__mixer_set_pan(V2dMixer *m, int slot, float pan)
{
    if (!m) return;
    for (int i = 0; i < V2D_MIX_VOICES; i++) {
        if (m->voices[i].active && m->voices[i].slot == slot) m->voices[i].pan = pan;
    }
}

void v2d__mixer_set_master(V2dMixer *m, float master)
{
    if (m) m->master = master;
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

    for (int i = 0; i < frames; i++) {
        float acc_l = 0.0f;
        float acc_r = 0.0f;

        for (int vi = 0; vi < V2D_MIX_VOICES; vi++) {
            V2dMixerVoice *v = &m->voices[vi];
            if (!v->active || v->paused) continue;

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
            float s_l;
            float s_r;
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

            float fade_gain = 1.0f;
            if (v->fade == V2D_MIX_FADE_ATTACK) {
                fade_gain = (float)(v->fade_pos + 1) / (float)V2D_MIX_FADE_FRAMES;
            } else if (v->fade == V2D_MIX_FADE_RELEASE) {
                fade_gain = 1.0f - (float)(v->fade_pos + 1) / (float)V2D_MIX_FADE_FRAMES;
            }
            float pan = v->pan;
            if (pan < -1.0f) pan = -1.0f;
            if (pan > 1.0f) pan = 1.0f;
            float angle = (pan + 1.0f) * (k_pi * 0.25f);
            float gain_l = cosf(angle) * v->volume * fade_gain * m->master;
            float gain_r = sinf(angle) * v->volume * fade_gain * m->master;
            acc_l += s_l * gain_l;
            acc_r += s_r * gain_r;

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

            if (v->stopping && v->fade != V2D_MIX_FADE_RELEASE) {
                v->fade = V2D_MIX_FADE_RELEASE;
                v->fade_pos = 0;
            }

            double step = (double)v->rate * (double)v->pitch / (double)V2D_MIX_SAMPLE_RATE;
            v->pos += step;
            if (!looping && v->pos >= (double)v->frames) {
                voice_clear(m, v);
            } else if (looping && v->loop == V2D_MIX_LOOP_RANGE && v->pos >= (double)le) {
                double len = (double)(le - ls);
                v->pos = (double)ls + fmod(v->pos - (double)ls, len);
                if (v->pos < (double)ls) v->pos = (double)ls;
            } else if (looping && v->loop == V2D_MIX_LOOP_WHOLE && v->pos >= (double)v->frames) {
                v->pos = fmod(v->pos, (double)v->frames);
            }
        }

        out[i * 2] = clamp_s16(acc_l);
        out[i * 2 + 1] = clamp_s16(acc_r);
    }
}
