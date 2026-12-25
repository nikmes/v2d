/* S08 example: WAV Sound loading, overlapping playback, pan/pitch/volume, pause/resume/stop. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/kernel/processmgr.h>

static void log_stats(int frame, Sound a, Sound b)
{
    V2dAudioStats st;
    v2d_audio_stats(&st);
    TraceLog(LOG_INFO,
             "audio_sound: frame=%d playing440=%d playing660=%d stats sounds=%u voices=%u buffers=%u mix_us avg/max=%u/%u xruns=%u errors=%u reopens=%u stolen=%u mem=%u/%u",
             frame, IsSoundPlaying(a), IsSoundPlaying(b), st.sounds_live, st.voices_active,
             st.buffers, st.mix_us_avg, st.mix_us_max, st.xruns, st.output_errors, st.reopens,
             st.stolen, st.mem_used, st.mem_peak);
}

int main(void)
{
    InitWindow(960, 544, "v2d audio sound loading");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    InitAudioDevice();
    TraceLog(LOG_INFO, "audio_sound: InitAudioDevice ready=%d master=%.1f", IsAudioDeviceReady(),
             GetMasterVolume());
    if (!IsAudioDeviceReady()) {
        v2d_request_close();
        CloseWindow();
        return 1;
    }

    Sound s440 = LoadSound("app0:assets/sine440.wav");
    Sound s660 = LoadSound("app0:assets/sine660.wav");
    Sound click = LoadSound("app0:assets/click.wav");
    TraceLog(LOG_INFO,
             "audio_sound: loaded 440 valid=%d frames=%u rate=%u ch=%u; 660 valid=%d frames=%u rate=%u ch=%u; click valid=%d frames=%u",
             IsSoundValid(s440), s440.frameCount, s440.stream.sampleRate, s440.stream.channels,
             IsSoundValid(s660), s660.frameCount, s660.stream.sampleRate, s660.stream.channels,
             IsSoundValid(click), click.frameCount);

    const Color bg = { 18, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        switch (frame) {
        case 0:
            PlaySound(s440);
            TraceLog(LOG_INFO, "audio_sound: play 440 (playing=%d)", IsSoundPlaying(s440));
            break;
        case 30:
            PlaySound(s660);
            SetSoundPitch(s660, 1.25f);
            SetSoundPan(s660, -1.0f);
            TraceLog(LOG_INFO, "audio_sound: play 660 pitch=1.25 pan=-1 (playing=%d)",
                     IsSoundPlaying(s660));
            break;
        case 40:
            SetSoundPan(s660, 1.0f);
            TraceLog(LOG_INFO, "audio_sound: 660 pan=+1");
            break;
        case 70:
            PlaySound(s440);
            PlaySound(s660);
            SetSoundVolume(s440, 0.5f);
            TraceLog(LOG_INFO, "audio_sound: overlap 440(vol .5) + 660 (playing=%d,%d)",
                     IsSoundPlaying(s440), IsSoundPlaying(s660));
            break;
        case 78:
            PauseSound(s440);
            TraceLog(LOG_INFO, "audio_sound: pause 440 (playing=%d)", IsSoundPlaying(s440));
            break;
        case 92:
            ResumeSound(s440);
            TraceLog(LOG_INFO, "audio_sound: resume 440 (playing=%d)", IsSoundPlaying(s440));
            break;
        case 110:
            PlaySound(s660);
            TraceLog(LOG_INFO, "audio_sound: replay 660 (playing=%d)", IsSoundPlaying(s660));
            break;
        case 116:
            StopSound(s660);
            TraceLog(LOG_INFO, "audio_sound: stop 660 (playing=%d)", IsSoundPlaying(s660));
            break;
        case 140:
            SetMasterVolume(0.5f);
            PlaySound(click);
            TraceLog(LOG_INFO, "audio_sound: master=0.5 click (playing=%d)", IsSoundPlaying(click));
            break;
        case 170:
            SetMasterVolume(1.0f);
            PlaySound(s440);
            TraceLog(LOG_INFO, "audio_sound: master=1.0 play 440 (playing=%d)",
                     IsSoundPlaying(s440));
            break;
        default:
            break;
        }
        if (frame % 120 == 0) log_stats(frame, s440, s660);

        BeginDrawing();
        ClearBackground(bg);
        DrawText("v2d audio: sound loading", 20, 16, 24, RAYWHITE);
        DrawText(TextFormat("440 playing=%d  660 playing=%d  click valid=%d",
                            IsSoundPlaying(s440), IsSoundPlaying(s660), IsSoundValid(click)),
                 20, 56, 20, GRAY);
        DrawText("sequence: 440 -> 660 pitch/pan -> overlap -> pause/resume -> stop -> master",
                 20, 96, 18, DARKGRAY);
        EndDrawing();
    }

    StopSound(s440);
    StopSound(s660);
    UnloadSound(s440);
    UnloadSound(s660);
    UnloadSound(click);
    TraceLog(LOG_INFO, "audio_sound: unloaded (valid 440=%d 660=%d click=%d)",
             IsSoundValid(s440), IsSoundValid(s660), IsSoundValid(click));
    log_stats(600, s440, s660);
    CloseAudioDevice();
    TraceLog(LOG_INFO, "audio_sound: device ready=%d", IsAudioDeviceReady());
    v2d_request_close();
    CloseWindow();
    return 0;
}
