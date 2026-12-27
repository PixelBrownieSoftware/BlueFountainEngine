# Audio decoder test fixtures

`test-tone.wav`, `test-tone.ogg`, and `test-tone.mp3` are the same synthetic
0.2-second, 440 Hz stereo 44.1 kHz sine tone generated for BlueFountainEngine
decoder tests. They contain no third-party recorded audio and are released
into the public domain / CC0.

They exist only to verify that `sound-load` decodes WAV, Ogg Vorbis and MP3
through the same handle-based audio backend.
