#include "input_manager.h"
#include "sound.h"
#include "renderer_3d.h"
#include "vector_raster.h"
#include "platform_compat.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#ifdef BFE_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

/*
 * TEST_ANIMA.C
 *
 * Basic unit tests for the C platform layer (I/O, input, sound, shaders).
 * File, config and serialization policy lives in BEAL.
 * Run with: ./test_anima
 */

#ifdef BFE_HAVE_SDL3
static const InputEvent *find_input_event(const InputEvent *events,
                                          uint32_t count,
                                          InputEventType type) {
    for (uint32_t i = 0; i < count; i++)
        if (events[i].type == type) return &events[i];
    return NULL;
}
#endif

int main(void) {
    printf("=== BlueFountainEngine Phase 0 & 0.5 Tests ===\n\n");

    // Input Manager
    printf("\nInput Manager\n");
    InputState input = {0};
    input_init(&input);
    printf("  ✓ Input initialized\n");

    assert(!input_key_held(&input, KEY_A));
    printf("  ✓ Input state defaults to false\n");

#ifdef BFE_HAVE_SDL3
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        SDL_Event event = {0};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.key = SDLK_A;
        SDL_PushEvent(&event);
        input_update(&input);
        assert(input_key_held(&input, KEY_A));
        assert(input_key_pressed(&input, KEY_A));
        input_update(&input);
        assert(input_key_held(&input, KEY_A));
        assert(!input_key_pressed(&input, KEY_A));

        SDL_Event up = {0};
        up.type = SDL_EVENT_KEY_UP;
        up.key.key = SDLK_A;
        SDL_PushEvent(&up);
        input_update(&input);
        assert(!input_key_held(&input, KEY_A));
        assert(input_key_released(&input, KEY_A));
        printf("  ✓ SDL3 key polling and transitions\n");

        SDL_Event motion = {0};
        motion.type = SDL_EVENT_MOUSE_MOTION;
        motion.motion.x = 321.0f;
        motion.motion.y = 123.0f;
        SDL_PushEvent(&motion);
        input_update(&input);
        assert(input_mouse_x(&input) == 321);
        assert(input_mouse_y(&input) == 123);
        printf("  ✓ SDL3 mouse motion polling\n");

        SDL_Event mouse_down = {0};
        mouse_down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        mouse_down.button.button = SDL_BUTTON_LEFT;
        mouse_down.button.x = 456.0f;
        mouse_down.button.y = 234.0f;
        SDL_PushEvent(&mouse_down);
        input_update(&input);
        assert(input_mouse_x(&input) == 456);
        assert(input_mouse_y(&input) == 234);
        assert(input_mouse_button_pressed(&input, BUTTON_LEFT));
        printf("  ✓ SDL3 mouse button coordinates use the same canvas space\n");

        SDL_Event mouse_up = {0};
        mouse_up.type = SDL_EVENT_MOUSE_BUTTON_UP;
        mouse_up.button.button = SDL_BUTTON_LEFT;
        mouse_up.button.x = 460.0f;
        mouse_up.button.y = 240.0f;
        SDL_PushEvent(&mouse_up);
        input_update(&input);
        assert(input_mouse_x(&input) == 460);
        assert(input_mouse_y(&input) == 240);
        assert(input_mouse_button_released(&input, BUTTON_LEFT));

        InputEvent input_events[INPUT_EVENT_CAPACITY];
        input_take_events(&input, input_events, INPUT_EVENT_CAPACITY);

        SDL_Window *touch_window = SDL_CreateWindow("touch-test", 800, 600, 0);
        assert(touch_window);
        SDL_WindowID touch_window_id = SDL_GetWindowID(touch_window);

        SDL_Event finger_down = {0};
        finger_down.type = SDL_EVENT_FINGER_DOWN;
        finger_down.tfinger.touchID = 1;
        finger_down.tfinger.fingerID = 10;
        finger_down.tfinger.x = 0.25f;
        finger_down.tfinger.y = 0.5f;
        finger_down.tfinger.pressure = 0.75f;
        finger_down.tfinger.windowID = touch_window_id;
        SDL_PushEvent(&finger_down);
        input_update(&input);
        assert(input_touch_count(&input) == 1);
        assert(input_touch_active(&input, 0));
        assert(input_touch_x(&input, 0) == 200);
        assert(input_touch_y(&input, 0) == 300);
        assert(fabsf(input_touch_pressure(&input, 0) - 0.75f) < 0.0001f);
        uint32_t touch_events = input_take_events(&input, input_events,
                                                  INPUT_EVENT_CAPACITY);
        const InputEvent *touch_event = find_input_event(input_events, touch_events,
                                                         INPUT_EVENT_TOUCH_DOWN);
        assert(touch_event && touch_event->a == 0 && touch_event->b == 200 &&
               touch_event->c == 300);
        printf("  ✓ SDL3 touch down coordinates use the canvas space\n");

        SDL_Event finger2_down = finger_down;
        finger2_down.tfinger.fingerID = 11;
        finger2_down.tfinger.x = 0.5f;
        finger2_down.tfinger.y = 0.25f;
        finger2_down.tfinger.pressure = 0.5f;
        SDL_PushEvent(&finger2_down);
        input_update(&input);
        assert(input_touch_count(&input) == 2);
        assert(input_touch_active(&input, 1));
        assert(input_touch_x(&input, 1) == 400);
        assert(input_touch_y(&input, 1) == 150);
        touch_events = input_take_events(&input, input_events,
                                         INPUT_EVENT_CAPACITY);
        touch_event = find_input_event(input_events, touch_events,
                                       INPUT_EVENT_TOUCH_DOWN);
        assert(touch_event && touch_event->a == 1 && touch_event->b == 400 &&
               touch_event->c == 150);
        printf("  ✓ SDL3 multi-touch slots\n");

        SDL_Event finger_move = {0};
        finger_move.type = SDL_EVENT_FINGER_MOTION;
        finger_move.tfinger.touchID = 1;
        finger_move.tfinger.fingerID = 10;
        finger_move.tfinger.x = 0.75f;
        finger_move.tfinger.y = 0.75f;
        finger_move.tfinger.pressure = 0.6f;
        finger_move.tfinger.windowID = touch_window_id;
        SDL_PushEvent(&finger_move);
        input_update(&input);
        assert(input_touch_x(&input, 0) == 600);
        assert(input_touch_y(&input, 0) == 450);
        assert(fabsf(input_touch_pressure(&input, 0) - 0.6f) < 0.0001f);
        touch_events = input_take_events(&input, input_events,
                                         INPUT_EVENT_CAPACITY);
        touch_event = find_input_event(input_events, touch_events,
                                       INPUT_EVENT_TOUCH_MOVED);
        assert(touch_event && touch_event->a == 0 && touch_event->b == 600 &&
               touch_event->c == 450);
        SDL_PushEvent(&finger_move);
        input_update(&input);
        touch_events = input_take_events(&input, input_events,
                                         INPUT_EVENT_CAPACITY);
        assert(!find_input_event(input_events, touch_events,
                                 INPUT_EVENT_TOUCH_MOVED));
        printf("  ✓ SDL3 touch motion updates and dedupes\n");

        SDL_Event finger_up = {0};
        finger_up.type = SDL_EVENT_FINGER_UP;
        finger_up.tfinger.touchID = 1;
        finger_up.tfinger.fingerID = 10;
        finger_up.tfinger.x = 0.75f;
        finger_up.tfinger.y = 0.75f;
        finger_up.tfinger.windowID = touch_window_id;
        SDL_PushEvent(&finger_up);
        input_update(&input);
        assert(input_touch_count(&input) == 1);
        assert(!input_touch_active(&input, 0));
        assert(input_touch_active(&input, 1));
        touch_events = input_take_events(&input, input_events,
                                         INPUT_EVENT_CAPACITY);
        touch_event = find_input_event(input_events, touch_events,
                                       INPUT_EVENT_TOUCH_UP);
        assert(touch_event && touch_event->a == 0 && touch_event->b == 600 &&
               touch_event->c == 450);

        SDL_Event finger_cancel = {0};
        finger_cancel.type = SDL_EVENT_FINGER_CANCELED;
        finger_cancel.tfinger.touchID = 1;
        finger_cancel.tfinger.fingerID = 11;
        finger_cancel.tfinger.x = 0.5f;
        finger_cancel.tfinger.y = 0.25f;
        finger_cancel.tfinger.windowID = touch_window_id;
        SDL_PushEvent(&finger_cancel);
        input_update(&input);
        assert(input_touch_count(&input) == 0);
        assert(!input_touch_active(&input, 1));
        touch_events = input_take_events(&input, input_events,
                                         INPUT_EVENT_CAPACITY);
        touch_event = find_input_event(input_events, touch_events,
                                       INPUT_EVENT_TOUCH_CANCELED);
        assert(touch_event && touch_event->a == 1 && touch_event->b == 400 &&
               touch_event->c == 150);
        printf("  ✓ SDL3 touch up and cancel release slots\n");

        SDL_Event finger_reuse = finger_down;
        finger_reuse.tfinger.fingerID = 12;
        finger_reuse.tfinger.x = 0.1f;
        finger_reuse.tfinger.y = 0.2f;
        SDL_PushEvent(&finger_reuse);
        input_update(&input);
        assert(input_touch_count(&input) == 1);
        assert(input_touch_active(&input, 0));
        assert(input_touch_x(&input, 0) == 80);
        assert(input_touch_y(&input, 0) == 120);
        SDL_Event finger_reuse_up = finger_up;
        finger_reuse_up.tfinger.fingerID = 12;
        finger_reuse_up.tfinger.x = 0.1f;
        finger_reuse_up.tfinger.y = 0.2f;
        SDL_PushEvent(&finger_reuse_up);
        input_update(&input);
        assert(input_touch_count(&input) == 0);
        input_take_events(&input, input_events, INPUT_EVENT_CAPACITY);
        assert(!input_touch_active(&input, TOUCH_MAX_FINGERS));
        assert(input_touch_x(&input, TOUCH_MAX_FINGERS) == 0);
        assert(input_touch_y(&input, TOUCH_MAX_FINGERS) == 0);
        assert(input_touch_pressure(&input, TOUCH_MAX_FINGERS) == 0.0f);
        SDL_DestroyWindow(touch_window);
        printf("  ✓ SDL3 touch slots are reusable and bounds-checked\n");
    }
#endif

    // Gamepad raw state queries and bounds checks (deadzones/edges live in BEAL).
    GamepadState *pad = &input.gamepads[0];
    pad->connected = true;
    pad->axes[GAMEPAD_AXIS_LX] = 0.1f;
    pad->axes_previous[GAMEPAD_AXIS_LX] = 0.05f;
    assert(fabsf(input_gamepad_axis(&input, 0, GAMEPAD_AXIS_LX) - 0.1f) < 0.0001f);
    assert(fabsf(input_gamepad_axis_previous(&input, 0, GAMEPAD_AXIS_LX) - 0.05f) < 0.0001f);
    pad->axes[GAMEPAD_AXIS_LX] = 0.8f;
    assert(fabsf(input_gamepad_axis(&input, 0, GAMEPAD_AXIS_LX) - 0.8f) < 0.0001f);
    assert(input_gamepad_axis(&input, 0, (GamepadAxis)GAMEPAD_AXIS_COUNT) == 0.0f);
    assert(input_gamepad_axis(&input, 0, (GamepadAxis)-1) == 0.0f);
    assert(input_gamepad_axis_previous(&input, 0, (GamepadAxis)GAMEPAD_AXIS_COUNT) == 0.0f);
    assert(input_gamepad_axis_previous(&input, 0, (GamepadAxis)-1) == 0.0f);

    pad->buttons[GAMEPAD_BUTTON_A] = true;
    pad->buttons_pressed[GAMEPAD_BUTTON_A] = true;
    assert(input_gamepad_button_held(&input, 0, GAMEPAD_BUTTON_A));
    assert(input_gamepad_button_pressed(&input, 0, GAMEPAD_BUTTON_A));
    assert(!input_gamepad_button_released(&input, 0, GAMEPAD_BUTTON_A));
    pad->buttons[GAMEPAD_BUTTON_A] = false;
    pad->buttons_pressed[GAMEPAD_BUTTON_A] = false;
    pad->buttons_released[GAMEPAD_BUTTON_A] = true;
    assert(input_gamepad_button_released(&input, 0, GAMEPAD_BUTTON_A));
    assert(!input_gamepad_button_held(&input, 0, (GamepadButton)GAMEPAD_BUTTON_COUNT));
    assert(input_gamepad_connected(&input, 0));
    assert(!input_gamepad_connected(&input, 4));
    printf("  ✓ Gamepad raw queries and bounds\n");

    assert(input_touch_count(&input) == 0);
    assert(!input_touch_active(&input, 0));
    assert(input_touch_x(&input, 0) == 0);
    assert(input_touch_y(&input, 0) == 0);
    assert(input_touch_pressure(&input, 0) == 0.0f);

    input_shutdown(&input);
    printf("  ✓ Input shutdown\n");

    // Generic vector path rasterizer (SVG parsing lives in BEAL).
    {
        // shape_count=1; fill=red; stroke=blue width 0 (unused); 1 subpath
        // with 4 points forming a 4x4 square at (2,2) in an 8x8 canvas.
        float stage[] = {
            1.0f,
            1.0f, 0.0f, 0.0f, 1.0f,
            0.0f, 0.0f, 0.0f, 0.0f,
            0.0f,
            1.0f,
            4.0f, 1.0f,
            2.0f, 2.0f, 6.0f, 2.0f, 6.0f, 6.0f, 2.0f, 6.0f
        };
        uint8_t *pixels = NULL;
        if (!vector_rasterize_rgba(stage,
                sizeof(stage) / sizeof(stage[0]), 8, 8, 1.0f, 1.0f, &pixels) ||
            !pixels) {
            fprintf(stderr, "vector rasterizer failed on valid stage\n");
            return 1;
        }
        const uint8_t *inside = pixels + (3 * 8 + 3) * 4;
        const uint8_t *outside = pixels + (0 * 8 + 0) * 4;
        if (!(inside[0] == 255 && inside[1] == 0 && inside[2] == 0 &&
              inside[3] == 255) || outside[3] != 0) {
            fprintf(stderr, "vector rasterizer produced wrong pixels\n");
            free(pixels);
            return 1;
        }
        free(pixels);
        if (vector_rasterize_rgba(stage, 2, 8, 8, 1.0f, 1.0f, &pixels)) {
            fprintf(stderr, "vector rasterizer accepted truncated stage\n");
            return 1;
        }
        printf("  ✓ Generic vector rasterizer fill and validation\n");
    }

    // Sound decoders (WAV, Ogg Vorbis, MP3)
    printf("\nSound Decoders\n");
#ifdef BFE_HAVE_SDL3
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    SoundBackend *sound = sound_create();
    assert(sound != NULL);
    if (!sound_init(sound, 44100, 2, 4096)) {
        fprintf(stderr, "  ⚠ SDL audio dummy device unavailable; skipping decoder test\n");
        sound_destroy(&sound);
    } else {
        SoundHandle wav = sound_load(sound, "test/assets/audio/test-tone.wav");
        SoundHandle ogg = sound_load(sound, "test/assets/audio/test-tone.ogg");
        SoundHandle mp3 = sound_load(sound, "test/assets/audio/test-tone.mp3");
        assert(wav != SOUND_HANDLE_INVALID);
        assert(ogg != SOUND_HANDLE_INVALID);
        assert(mp3 != SOUND_HANDLE_INVALID);
        printf("  ✓ WAV, Ogg Vorbis and MP3 decode to sound handles\n");

        assert(sound_set_master_volume(sound, 0.5f));
        assert(fabsf(sound_master_volume(sound) - 0.5f) < 0.001f);
        assert(sound_set_channel_volume(sound, SOUND_CHANNEL_MUSIC, 0.25f));
        assert(fabsf(sound_channel_volume(sound, SOUND_CHANNEL_MUSIC) - 0.25f) < 0.001f);
        assert(sound_set_handle_channel(sound, ogg, SOUND_CHANNEL_MUSIC));
        assert(sound_get_handle_channel(sound, ogg) == SOUND_CHANNEL_MUSIC);
        assert(sound_set_handle_channel(sound, mp3, SOUND_CHANNEL_SFX));
        printf("  ✓ Master/channel gains and handle routing work\n");

        assert(sound_play(sound, wav, 64, 0));
        assert(sound_play(sound, ogg, 64, -1));
        assert(sound_play(sound, mp3, 64, 0));
        assert(sound_active_voices(sound) >= 3);
        assert(sound_stop(sound, ogg));
        assert(sound_stop_all(sound));
        assert(sound_active_voices(sound) == 0);
        printf("  ✓ Decoded buffers play and stop through the mixer\n");

        SoundVoiceId voice = sound_play_voice(sound, wav, 96, 0);
        assert(voice != SOUND_VOICE_INVALID);
        assert(sound_active_voices(sound) == 1);
        assert(sound_voice_is_active(sound, voice));
        assert(sound_voice_set_volume(sound, voice, 0.5f));
        assert(sound_voice_set_pitch(sound, voice, 1.25f));
        assert(sound_voice_set_pan(sound, voice, -0.5f));
        assert(sound_voice_pause(sound, voice, true));
        assert(sound_voice_pause(sound, voice, false));
        sound_set_listener(sound, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f);
        assert(sound_voice_set_spatial(sound, voice, 4.0f, 0.0f, 0.0f, 1.0f, 40.0f, 1.0f));
        assert(sound_voice_set_position(sound, voice, 8.0f, 1.0f, -2.0f));
        assert(sound_voice_fade(sound, voice, 0.0f, 0.2f));
        assert(sound_voice_stop(sound, voice));
        assert(!sound_voice_is_active(sound, voice));
        SoundVoiceId looping = sound_play_voice(sound, ogg, 80, -1);
        assert(looping != SOUND_VOICE_INVALID);
        assert(sound_voice_fade(sound, looping, 0.25f, 0.0f));
        assert(sound_stop_all(sound));
        assert(sound_active_voices(sound) == 0);
        printf("  ✓ Voices support pitch, pan, 3D spatialization, pauses and fades\n");

        assert(sound_load(sound, "test/assets/audio/missing.ogg") == SOUND_HANDLE_INVALID);
        assert(sound_load(sound, "test/assets/audio/missing.mp3") == SOUND_HANDLE_INVALID);
        char bad_ogg[BFE_PATH_MAX];
        char bad_mp3[BFE_PATH_MAX];
        if (!bfe_make_temp_path("bfe-bad-audio", ".ogg",
                                bad_ogg, sizeof(bad_ogg)) ||
            !bfe_make_temp_path("bfe-bad-audio", ".mp3",
                                bad_mp3, sizeof(bad_mp3))) {
            fprintf(stderr, "could not create temp audio test paths\n");
            return 1;
        }
        FILE *bad = fopen(bad_ogg, "wb");
        if (!bad) {
            fprintf(stderr, "could not create %s\n", bad_ogg);
            return 1;
        }
        fputs("not an ogg file", bad);
        fclose(bad);
        assert(sound_load(sound, bad_ogg) == SOUND_HANDLE_INVALID);
        remove(bad_ogg);
        bad = fopen(bad_mp3, "wb");
        if (!bad) {
            fprintf(stderr, "could not create %s\n", bad_mp3);
            return 1;
        }
        fputs("not an mp3 file", bad);
        fclose(bad);
        assert(sound_load(sound, bad_mp3) == SOUND_HANDLE_INVALID);
        remove(bad_mp3);
        printf("  ✓ Missing/corrupt OGG and MP3 files are rejected\n");

        sound_free(sound, wav);
        sound_free(sound, ogg);
        sound_free(sound, mp3);
        sound_shutdown(sound);
        sound_destroy(&sound);
    }
#else
    assert(!sound_available());
    printf("  ✓ Stub backend reports sound unavailable\n");
#endif

    printf("\nTest: Programmable 3D shader assets (CPU/headless metadata path)\n");
    {
        Renderer3D *r3d = renderer_3d_create();
        assert(r3d != NULL);
        assert(renderer_3d_load_shader(r3d, "glow",
            "examples/shaders/standard.vert", "examples/shaders/glow.frag"));
        assert(renderer_3d_has_shader(r3d, "glow"));
        assert(!renderer_3d_has_shader(r3d, "missing"));
        assert(!renderer_3d_load_shader(r3d, "bad",
            "examples/shaders/missing.vert", "examples/shaders/glow.frag"));
        float vec3[3] = { 1.0f, 0.5f, 0.25f };
        assert(renderer_3d_set_shader_uniform(r3d, "glow", "u_glow_color", vec3, 3));
        assert(!renderer_3d_set_shader_uniform(r3d, "glow", "u_glow_color", vec3, 2));
        assert(!renderer_3d_set_shader_uniform(r3d, "glow", "u_glow_color", vec3, 9));
        assert(renderer_3d_set_shader_uniform(r3d, "glow", "u_glow", vec3, 1));
        assert(!renderer_3d_set_shader_uniform(r3d, "missing", "u_glow", vec3, 1));
        assert(renderer_3d_reload_shaders(r3d));
        assert(renderer_3d_set_custom_shader(r3d, "glow"));
        renderer_3d_set_shader_mode(r3d, 0);
        assert(renderer_3d_set_builtin_shader_source(r3d, 0,
            "void main(){}", "void main(){}"));
        assert(!renderer_3d_set_builtin_shader_source(r3d, 3,
            "void main(){}", "void main(){}"));
        renderer_3d_destroy(&r3d);
        assert(r3d == NULL);
        printf("  ✓ Load/select/reload/uniform metadata for custom GLSL shaders\n");
    }

    printf("\nTest: 3D static batch cache lifecycle (CPU/headless path)\n");
    {
        Renderer2D *r2d = renderer_2d_create();
        Renderer3D *r3d = renderer_3d_create();
        assert(r2d != NULL && r3d != NULL);
        assert(renderer_3d_init(r3d, r2d));
        float verts[24] = {
            0, 0, 0, 0, 1, 0, 0, 0,
            1, 0, 0, 0, 1, 0, 1, 0,
            0, 1, 0, 0, 1, 0, 0, 1
        };
        uint32_t indices[3] = { 0, 1, 2 };
        int model = renderer_3d_create_mesh(r3d, verts, 3, indices, 3);
        assert(model > 0);
        float tinted[26] = {
            0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1, 1,
            2, 0, 0, 1, 1, 1, 0, 0, 0, 1, 0, 1, 1
        };
        renderer_3d_set_occlusion_culling(r3d, true);
        renderer_3d_set_occlusion_chunk_size(r3d, 0.0f);
        renderer_3d_set_occlusion_chunk_size(r3d, 32.0f);
        renderer_3d_set_occlusion_query_cap(r3d, -4);
        renderer_3d_set_occlusion_query_cap(r3d, 256);
        assert(renderer_3d_get_visibility_stat(NULL, 0) == 0);
        assert(renderer_3d_get_visibility_stat(r3d, 0) == 0);
        assert(renderer_3d_get_visibility_stat(r3d, 999) == 0);
        int cache = renderer_3d_batch_cache_create(r3d);
        assert(cache > 0);
        float offset[3] = { 1.0f, 2.0f, 3.0f };
        float zero[3] = { 0.0f, 0.0f, 0.0f };
        assert(!renderer_3d_batch_cache_update(r3d, 0, model, tinted, 2, offset));
        assert(!renderer_3d_batch_cache_update(r3d, cache, 0, tinted, 2, offset));
        assert(renderer_3d_batch_cache_update(r3d, cache, model, tinted, 1, offset));
        assert(renderer_3d_batch_cache_update(r3d, cache, model, tinted, 2, offset));
        float eye[3] = { 0, 0, 5 };
        float target[3] = { 0, 0, 0 };
        float up[3] = { 0, 1, 0 };
        renderer_3d_set_occlusion_chunk_size(r3d, 8.0f);
        renderer_3d_begin(r3d, eye, target, up, 60.0f, 0.1f, 500.0f);
        assert(renderer_3d_batch_cache_draw(r3d, cache, 0, false));
        renderer_3d_set_draw_distance(r3d, 0.5f);
        assert(renderer_3d_batch_cache_draw(r3d, cache, 0, false));
        renderer_3d_set_draw_distance(r3d, 0.0f);
        renderer_3d_end(r3d);
        for (int stat = 0; stat < R3D_VISIBILITY_STAT_COUNT; stat++)
            assert(renderer_3d_get_visibility_stat(r3d, stat) == 0);
        assert(!renderer_3d_batch_cache_draw(r3d, cache, 0, false));
        assert(renderer_3d_batch_cache_free(r3d, cache));
        assert(!renderer_3d_batch_cache_free(r3d, cache));
        renderer_3d_set_draw_distance(r3d, 0.0f);
        int cache2 = renderer_3d_batch_cache_create(r3d);
        assert(cache2 > 0);
        assert(renderer_3d_batch_cache_update(r3d, cache2, model, tinted, 2, zero));
        renderer_3d_destroy(&r3d);
        renderer_2d_destroy(&r2d);
        printf("  ✓ Create/update/draw/free static batch cache and validation\n");
    }

    printf("\n=== All Tests Passed ===\n");
    return 0;
}
