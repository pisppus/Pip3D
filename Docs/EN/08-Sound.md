# Sound

Audio in Pip3D is a 16-voice software mixer with output to an I2S amplifier. Positional sounds automatically fade with distance and are panned according to the camera's position, while reverb makes a cave sound like a cave and a bathroom sound like a bathroom. Everything needed to get started is already available in the engine through the global `spatialAudio` object; the sounds themselves are files in your project (see [Custom Sounds](#custom-sounds)).

Audio is enabled in `menuconfig` (PipCore → Audio → Enable audio subsystem). The I2S amplifier connects to BCK 13, WS 15, and DATA 17 (these pins can be changed through `SoundConfig`). The output frequency is 44.1 kHz. When audio is disabled, all `spatialAudio` calls silently do nothing, and `audio()` returns `nullptr`.

## First Sound

```cpp
#include <Pip3D.hpp>
#include "Sounds/coin.hpp"                   // project sounds: from Tools/Source/Audio/coin.wav, etc.
#include "Sounds/theme.hpp"
#include "Sounds/shot.hpp"
using namespace pip3D;

Renderer &r = begin3D();   // also starts audio

spatialAudio.play(coin);                                   // regular sound: interface
spatialAudio.music(theme);                                 // music with a smooth transition
spatialAudio.play(shot, Vector3(4, 1, -2), {.volume = 0.8f});   // sound at a world-space position
spatialAudio.room(Hall);                                     // large-hall reverb

// every frame, after the camera has been placed
spatialAudio.update(r.getCamera());
```

## Positional Sounds

`play` returns a `pipcore::SoundHandle`. If all voices are occupied and the new sound is not more important than the ones already playing, an empty handle (`id == 0`) is returned and can simply be ignored.

```cpp
SoundOpts o;
o.volume = 0.7f;
o.maxDistance = 30.0f;                          // the sound cannot be heard beyond this distance
o.bus = AMBIENT;
auto h = spatialAudio.play(hum, Vector3(0, 1.5f, 0), o);    // looping: plays until stopped

spatialAudio.move(h, Vector3(2, 1.5f, 0));      // move the source
spatialAudio.fade(h, 0.2f, 2.0f);               // become quieter over 2 seconds
spatialAudio.stop(h, 0.5f);                     // fade out and stop
```

| `SpatialAudio` call | Description |
| --- | --- |
| `play(sound, pos, opts = {})` | Sound at a world-space position |
| `play(sound, volume = 1, bus = UI)` | Regular sound without a position |
| `move(h, pos)` | Move the source |
| `stop(h, fade = 0)` | Stop; with `fade`, fade out over the specified number of seconds |
| `pause(h)`, `resume(h)` | Pause and resume |
| `volume(h, v)` | Set volume immediately, 0..1 |
| `fade(h, v, seconds)` | Smoothly transition to volume `v` |
| `playing(h)` | Whether the sound is still playing (returns `false` for a one-shot sound that has finished) |
| `update(camera)` | Once per frame: the camera becomes the listener; panning, attenuation, fades, and (in `Auto` mode) reverb are recalculated |
| `bindPhysics(world)` | Physics world whose colliders are used by `Auto` to measure the room |

One-shot sounds release their voice slot automatically when playback finishes. Looping sounds remain active until stopped. Up to 16 sources are tracked at once (memory for them is allocated when the first sound plays; when there is no audio, they cost nothing). Sounds beyond these 16 still play, but without `move`, `fade`, or `playing` support.

| `SoundOpts` field | Default | Description |
| --- | --- | --- |
| `volume` | 1 | Volume, 0..1 |
| `refDistance` | 4 | The sound is at full strength up to this distance |
| `maxDistance` | 40 | Silence beyond this distance |
| `rolloff` | 1 | How quickly the sound fades between these distances |
| `bus` | `SFX` | Bus (see [Volume and Buses](#volume-and-buses)) |
| `priority` | 5 | When there are not enough voices, a sound with a higher priority replaces one with a lower priority |

The same sound can be attached to a scene node because `SoundNode` follows its node, and its `opts` field uses the same `SoundOpts` structure.

```cpp
SoundNode *engine = new SoundNode(spatialAudio, "Engine");
engine->opts.maxDistance = 25.0f;
car->add(engine);
engine->play(hum);
```

## Music

Music uses the `MUSIC` bus, and only one track plays at a time. A new track smoothly replaces the old one, so music can be changed in response to events (entering a hall, a fight starting) directly in a trigger callback.

```cpp
spatialAudio.music(theme);                 // start or change the track over 1.5 s
spatialAudio.music(boss, 0.5f, 0.8f);              // faster and quieter: (sound, fade, volume)
spatialAudio.stopMusic(2.0f);                      // fade out over 2 s
```

If the same track is already playing, another `music` call does nothing. To pause it or change its volume, use the handle returned by `music`, for example `pause(h)` or `fade(h, 0.3f, 1)`.

## Reverb

Reverb processes the final audio mix (including music) and allocates about 8 KB of internal memory the first time it is enabled. It costs nothing while no room is selected. After `room(Off)`, the reverb tail finishes playing and the memory is returned to the heap. In `Auto` mode, memory remains allocated to reverb so that allocation cannot fail due to fragmentation.

| `SpatialAudio` call | Description |
| --- | --- |
| `room(Room)` | Built-in room: `Off`, `Small` (bathroom), `Medium` (room), `Hall`, `Cave`, or `Auto` |
| `reverb(t60, wet = 0.25, damp = 0.4, size = 0.5)` | Custom profile: decay time in seconds, echo volume 0..1, high-frequency loss 0..1, room size 0..1 |
| `absorption(alpha)` | For `Auto`: how much the walls absorb sound, 0.01..1 (0.2 by default - plaster, concrete) |

`Auto` casts rays from the camera in six directions and estimates room size using the Sabine formula. A closed room therefore gets an appropriate reverb tail, while reverb is disabled outdoors. To use it, pass the physics world with `spatialAudio.bindPhysics(&world)`.

**Performance.** While enabled, reverb uses about 3% of one core and 8 KB of RAM. When disabled, it costs nothing.

## Custom Sounds

The engine has no built-in sounds. Each sound is a project file in `wav`, `mp3`, `ogg`, or `flac` format placed in `Tools/Source/Audio/`. During the build, `main/Sounds/<name>.hpp` is generated with a ready-to-use `<name>` resource (type `Sound`, a pointer to the data and its size). Include it with `#include "Sounds/<name>.hpp"`. Only included sounds are placed in flash. Audio is compressed to PAC (2-6 bits per sample) and read directly from flash.

Without custom settings, the converter makes assumptions based on the filename: sounds containing `loop`, `_music`, `_bgm`, or `_ambient` are looped, loudness is normalised, and the sampling frequency is selected according to the spectrum. Custom sound settings are specified by keys in a `<name>.args` file next to the sound.

| Key | Description |
| --- | --- |
| `--loop`, `--no-loop` | Enable or disable looping (instead of guessing from the filename) |
| `--peak N` | Peak level 0..32767 (29000 by default): sound volume relative to other sounds |
| `--source-rate N` | Storage sample rate: 11025, 22050, or 44100 (selected automatically by default) |
| `--profile music` or `sfx` | Encoder profile (inferred from the filename by default) |

```text
# Tools/Source/Audio/wind.args
--loop --source-rate 11025 --peak 22000 --profile music
```

## Volume and Buses

The low-level mixer is available through `audio()` (`pipcore::Audio *`; returns `nullptr` when audio is disabled). Access it only inside `if (pipcore::Audio *a = audio())`, because when audio is disabled in `menuconfig`, this block is removed during the build. A direct call without the check will not compile because the mixer code is not included in the firmware.

```cpp
if (pipcore::Audio *a = audio())
{
    a->setMasterVolume(0.6f);
    a->setBusVolume(MUSIC, 0.4f);   // turn the music down
}
```

| Bus | Purpose, default voice quota |
| --- | --- |
| `MUSIC` | Music (2) |
| `SFX` | Effects (10) |
| `UI` | Interface (2) |
| `AMBIENT` | Background: wind, hum (2) |

`setMasterVolume(v)`, `setBusVolume(bus, v)`, `setBusQuota(quota)`, `activeVoices()`.

---
