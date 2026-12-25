/* S09 example: streaming Music API (WAV/OGG/MP3/QOA), seek, pause/resume, loop
 * toggle, pitch/pan, music+SFX mixing, time queries and stats. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/kernel/processmgr.h>

static void log_stats(int frame, Music ogg, Music wav, Music mp3, Music qoa)
{
    V2dAudioStats st;
    v2d_audio_stats(&st);
    TraceLog(LOG_INFO,
             "audio_music_stream: frame=%d stats live=%u voices=%u buffers=%u mix_us avg/max=%u/%u xruns=%u errors=%u reopens=%u stolen=%u music_live=%u underruns=%u decode_errors=%u mem=%u/%u music_mem=%u/%u",
             frame, st.sounds_live, st.voices_active, st.buffers, st.mix_us_avg, st.mix_us_max,
             st.xruns, st.output_errors, st.reopens, st.stolen, st.music_live, st.music_underruns,
             st.decode_errors, st.mem_used, st.mem_peak, st.music_mem_used, st.music_mem_peak);
    TraceLog(LOG_INFO,
             "audio_music_stream: frame=%d ogg play=%d %.3f/%.3f  wav play=%d %.3f/%.3f  mp3 play=%d %.3f/%.3f  qoa play=%d %.3f/%.3f",
             frame, IsMusicStreamPlaying(ogg), GetMusicTimePlayed(ogg), GetMusicTimeLength(ogg),
             IsMusicStreamPlaying(wav), GetMusicTimePlayed(wav), GetMusicTimeLength(wav),
             IsMusicStreamPlaying(mp3), GetMusicTimePlayed(mp3), GetMusicTimeLength(mp3),
             IsMusicStreamPlaying(qoa), GetMusicTimePlayed(qoa), GetMusicTimeLength(qoa));
}

static void log_track(const char *tag, Music m)
{
    TraceLog(LOG_INFO,
             "audio_music_stream: %s valid=%d frames=%u rate=%u ch=%u size=%u looping=%d ctxType=%d length=%.3f",
             tag, IsMusicValid(m), m.frameCount, m.stream.sampleRate, m.stream.channels,
             m.stream.sampleSize, m.looping, m.ctxType, GetMusicTimeLength(m));
}

int main(void)
{
    InitWindow(960, 544, "v2d audio music stream");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    InitAudioDevice();
    TraceLog(LOG_INFO, "audio_music_stream: InitAudioDevice ready=%d", IsAudioDeviceReady());
    if (!IsAudioDeviceReady()) {
        v2d_request_close();
        CloseWindow();
        return 1;
    }

    Music ogg = LoadMusicStream("app0:assets/tone48k_s16_mono.ogg");
    Music wav = LoadMusicStream("app0:assets/tone48k_s16_mono.wav");
    Music mp3 = LoadMusicStream("app0:assets/tone44k_s16_stereo.mp3");
    Music qoa = LoadMusicStream("app0:assets/tone22k_s16_mono.qoa");
    Sound click = LoadSound("app0:assets/click.wav");
    log_track("ogg", ogg);
    log_track("wav", wav);
    log_track("mp3", mp3);
    log_track("qoa", qoa);
    TraceLog(LOG_INFO, "audio_music_stream: click valid=%d frames=%u", IsSoundValid(click),
             click.frameCount);

    const Color bg = { 18, 20, 30, 255 };
    for (int frame = 0; frame < 900 && !WindowShouldClose(); frame++) {
        switch (frame) {
        case 0:
            PlayMusicStream(ogg);
            TraceLog(LOG_INFO, "audio_music_stream: play ogg (playing=%d)", IsMusicStreamPlaying(ogg));
            break;
        case 120: /* ~2 s */
            SeekMusicStream(ogg, 0.25f);
            TraceLog(LOG_INFO, "audio_music_stream: seek ogg 0.25s -> played=%.3f",
                     GetMusicTimePlayed(ogg));
            break;
        case 180:
            PauseMusicStream(ogg);
            TraceLog(LOG_INFO, "audio_music_stream: pause ogg (playing=%d played=%.3f)",
                     IsMusicStreamPlaying(ogg), GetMusicTimePlayed(ogg));
            break;
        case 210:
            ResumeMusicStream(ogg);
            TraceLog(LOG_INFO, "audio_music_stream: resume ogg (playing=%d)",
                     IsMusicStreamPlaying(ogg));
            break;
        case 240:
            SetMusicVolume(ogg, 0.6f);
            SetMusicPan(ogg, -0.5f);
            SetMusicPitch(ogg, 1.25f);
            TraceLog(LOG_INFO, "audio_music_stream: ogg vol=0.6 pan=-0.5 pitch=1.25");
            break;
        case 300:
            SetMusicVolume(ogg, 1.0f);
            SetMusicPan(ogg, 0.0f);
            SetMusicPitch(ogg, 1.0f);
            TraceLog(LOG_INFO, "audio_music_stream: ogg vol=1 pan=0 pitch=1");
            break;
        case 360:
            PlayMusicStream(wav);
            PlaySound(click);
            TraceLog(LOG_INFO, "audio_music_stream: play wav music + click sfx (wav playing=%d)",
                     IsMusicStreamPlaying(wav));
            break;
        case 420:
            StopMusicStream(wav);
            PlayMusicStream(qoa);
            SeekMusicStream(qoa, 0.25f);
            TraceLog(LOG_INFO,
                     "audio_music_stream: stop wav (played=%.3f); play qoa seek 0.25 -> played=%.3f",
                     GetMusicTimePlayed(wav), GetMusicTimePlayed(qoa));
            break;
        case 480:
            mp3.looping = false;
            UpdateMusicStream(mp3);
            PlayMusicStream(mp3);
            TraceLog(LOG_INFO, "audio_music_stream: play mp3 looping=0 (playing=%d)",
                     IsMusicStreamPlaying(mp3));
            break;
        case 570:
            TraceLog(LOG_INFO, "audio_music_stream: mp3 after 1.5s playing=%d played=%.3f (expect ended)",
                     IsMusicStreamPlaying(mp3), GetMusicTimePlayed(mp3));
            break;
        case 720:
            SeekMusicStream(ogg, 0.49f);
            TraceLog(LOG_INFO, "audio_music_stream: seek ogg 0.49s (loop wrap test) played=%.3f",
                     GetMusicTimePlayed(ogg));
            break;
        case 780:
            StopMusicStream(ogg);
            PlayMusicStream(mp3);
            TraceLog(LOG_INFO, "audio_music_stream: restart non-loop mp3 (playing=%d)",
                     IsMusicStreamPlaying(mp3));
            break;
        case 840:
            TraceLog(LOG_INFO, "audio_music_stream: mp3 non-loop end playing=%d played=%.3f",
                     IsMusicStreamPlaying(mp3), GetMusicTimePlayed(mp3));
            break;
        default:
            break;
        }
        UpdateMusicStream(ogg);
        UpdateMusicStream(wav);
        UpdateMusicStream(mp3);
        UpdateMusicStream(qoa);
        if (frame % 60 == 0) log_stats(frame, ogg, wav, mp3, qoa);

        BeginDrawing();
        ClearBackground(bg);
        DrawText("v2d audio: music streaming", 20, 16, 24, RAYWHITE);
        DrawText(TextFormat("ogg play=%d %.2f/%.2f  wav=%d  mp3=%d  qoa=%d",
                            IsMusicStreamPlaying(ogg), GetMusicTimePlayed(ogg),
                            GetMusicTimeLength(ogg), IsMusicStreamPlaying(wav),
                            IsMusicStreamPlaying(mp3), IsMusicStreamPlaying(qoa)),
                 20, 56, 20, GRAY);
        DrawText("play -> seek -> pause/resume -> pitch/pan -> music+sfx -> loop toggle",
                 20, 96, 18, DARKGRAY);
        EndDrawing();
    }

    StopMusicStream(ogg);
    StopMusicStream(wav);
    StopMusicStream(mp3);
    StopMusicStream(qoa);
    UnloadMusicStream(ogg);
    UnloadMusicStream(wav);
    UnloadMusicStream(mp3);
    UnloadMusicStream(qoa);
    UnloadSound(click);
    TraceLog(LOG_INFO, "audio_music_stream: unloaded (valid ogg=%d wav=%d mp3=%d qoa=%d)",
             IsMusicValid(ogg), IsMusicValid(wav), IsMusicValid(mp3), IsMusicValid(qoa));
    log_stats(900, ogg, wav, mp3, qoa);
    CloseAudioDevice();
    v2d_request_close();
    CloseWindow();
    return 0;
}
