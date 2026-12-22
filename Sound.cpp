#include "Sound.hpp"
#include "Weather.hpp"
#include "Lighting.hpp"
#include "Scene.hpp"
#include "Traffic.hpp"
#include "Birds.hpp"
#include "Fireworks.hpp"
#include "Collision.hpp"
#define NOMINMAX   // windows.h (seen through miniaudio by IntelliSense) must not define min / max
#include "miniaudio.h"

#include <random>
#include <algorithm>
#include <cfloat>

bool soundEnabled = true;
static ma_engine audioEngine;
static bool audioReady = false;
enum { SOUND_WIND, SOUND_RAIN, SOUND_TRAFFIC, SOUND_BIRDS, SOUND_CRICKETS, SOUND_LOOPS };
static const char* SOUND_FILES[SOUND_LOOPS] = { "sounds/wind.wav", "sounds/rain.wav", "sounds/traffic.wav",
                                                "sounds/birds.wav", "sounds/crickets.wav" };
static ma_sound loops[SOUND_LOOPS];
static bool loopReady[SOUND_LOOPS] = {};
static float loopVolume[SOUND_LOOPS] = {};
static ma_sound thunderSound;
static bool thunderReady = false;
static float thunderDelay = -1.0f;
static float lastSinceStrike = 1000.0f;
static std::mt19937 soundRng(3);

// 3D sound: the listener is the camera; the nearest moving cars and the flocks of birds have their own sound,
// heard from where they are (louder when near, from the left or the right, higher when coming - Doppler).
// The wind, the rain and the crickets are everywhere: not placed
const int CAR_VOICES = 4;
static ma_sound carVoices[CAR_VOICES];
static bool carVoiceReady[CAR_VOICES] = {};
static float carVoiceVolume[CAR_VOICES] = {};
static ma_sound flockVoice;
static bool flockVoiceReady = false;
static glm::vec3 lastListener(0.0f);

// the fireworks: each bang is heard from where it burst, as late as the sound takes to come (343 m/s)
const int BANG_VOICES = 4;
static ma_sound bangVoices[BANG_VOICES];
static bool bangReady[BANG_VOICES] = {};
static int nextBangVoice = 0;
struct PendingBang { glm::vec3 position; float delay; };
static std::vector<PendingBang> pendingBangs;
const float SPEED_OF_SOUND = 343.0f;

static bool initPlaced(ma_sound& sound, const char* file, float minDistance, float maxDistance) {
    if (ma_sound_init_from_file(&audioEngine, file, MA_SOUND_FLAG_DECODE, NULL, NULL, &sound) != MA_SUCCESS) return false;
    ma_sound_set_looping(&sound, MA_TRUE);
    ma_sound_set_volume(&sound, 0.0f);
    ma_sound_set_attenuation_model(&sound, ma_attenuation_model_inverse);
    ma_sound_set_min_distance(&sound, minDistance);
    ma_sound_set_max_distance(&sound, maxDistance);
    ma_sound_seek_to_pcm_frame(&sound, (ma_uint64)(soundRng() % 100000));
    ma_sound_start(&sound);
    return true;
}

static void setPlace(ma_sound& sound, const glm::vec3& p, const glm::vec3& velocity) {
    ma_sound_set_position(&sound, p.x, p.y, p.z);
    ma_sound_set_velocity(&sound, velocity.x, velocity.y, velocity.z);
}
static float ambientScale = 1.0f;   // lower while the tour's music plays

// the palace tower's bell strikes the hours (from the top of the tower: heard across the town, late with
// the distance); an owl calls now and then at night, somewhere in the trees around the camera. Both made by
// tools/sounds_extra.py
const int BELL_VOICES = 3;
static ma_sound bellVoices[BELL_VOICES];
static bool bellReady[BELL_VOICES] = {};
static int nextBellVoice = 0;
static int bellStrikesLeft = 0;
static float bellWait = 0.0f;
static float lastHour = -1.0f;
static ma_sound owlVoice;
static bool owlReady = false;
static float owlWait = 20.0f;
const float BELL_INTERVAL = 2.4f;   // seconds between two strikes

static bool initOneShot(ma_sound& sound, const char* file, float minDistance, float maxDistance) {
    if (ma_sound_init_from_file(&audioEngine, file, MA_SOUND_FLAG_DECODE, NULL, NULL, &sound) != MA_SUCCESS) return false;
    ma_sound_set_attenuation_model(&sound, ma_attenuation_model_inverse);
    ma_sound_set_min_distance(&sound, minDistance);
    ma_sound_set_max_distance(&sound, maxDistance);
    return true;
}

static glm::vec3 bellTower() {
    return glm::vec3(placed(satuMarePlace) * glm::vec4(0.0f, 85.0f, 10.0f, 1.0f));
}

// the hours and the night birds
static void updateTimedSounds(float dt) {
    // a new hour: as many strikes as the hour on a clock face; not in the time-lapse (the hours fly by)
    float hourLength = dayCycleRunning && dayCycleSpeed > 0.0f ? 1.0f / dayCycleSpeed : 0.0f;   // seconds
    if (lastHour >= 0.0f && floorf(timeOfDay) != floorf(lastHour) && hourLength > 30.0f) {
        int h = (int)floorf(timeOfDay) % 12;
        bellStrikesLeft = h == 0 ? 12 : h;
        bellWait = glm::distance(cameraPosition(), bellTower()) / SPEED_OF_SOUND;
    }
    lastHour = timeOfDay;
    if (bellStrikesLeft > 0) {
        bellWait -= dt;
        if (bellWait <= 0.0f) {
            int v = nextBellVoice;
            nextBellVoice = (nextBellVoice + 1) % BELL_VOICES;
            if (bellReady[v]) {
                glm::vec3 at = bellTower();
                ma_sound_set_position(&bellVoices[v], at.x, at.y, at.z);
                ma_sound_seek_to_pcm_frame(&bellVoices[v], 0);
                ma_sound_set_volume(&bellVoices[v], 1.0f * ambientScale);
                ma_sound_start(&bellVoices[v]);
            }
            bellStrikesLeft--;
            bellWait = BELL_INTERVAL;
        }
    }
    // the owl: at night, when it is dry and the snow has not come
    bool owlNight = dayFactor < 0.1f && !rainEnabled && !snowEnabled && season != SEASON_WINTER;
    owlWait -= dt;
    if (owlWait <= 0.0f) {
        owlWait = std::uniform_real_distribution<float>(25.0f, 70.0f)(soundRng);
        if (owlNight && owlReady) {
            float a = std::uniform_real_distribution<float>(0.0f, 6.2832f)(soundRng);
            float d = std::uniform_real_distribution<float>(40.0f, 110.0f)(soundRng);
            glm::vec3 c = cameraPosition();
            glm::vec3 at(c.x + cos(a) * d, groundHeight(c.x + cos(a) * d, c.z + sin(a) * d) + 9.0f, c.z + sin(a) * d);
            ma_sound_set_position(&owlVoice, at.x, at.y, at.z);
            ma_sound_seek_to_pcm_frame(&owlVoice, 0);
            ma_sound_set_pitch(&owlVoice, std::uniform_real_distribution<float>(0.93f, 1.07f)(soundRng));
            ma_sound_set_volume(&owlVoice, 0.8f * ambientScale);
            ma_sound_start(&owlVoice);
        }
    }
}

static const char* MUSIC_FILE = "sounds/kletka.mp3";
const float MUSIC_VOLUME = 0.8f;
static ma_sound music;
static int musicState = 0;
static bool musicOn = false;

void initSound() {
    if (ma_engine_init(NULL, &audioEngine) != MA_SUCCESS) {
        std::cerr << "No audio device: no sound" << std::endl;
        return;
    }
    audioReady = true;
    for (int i = 0; i < SOUND_LOOPS; i++) {
        loopReady[i] = ma_sound_init_from_file(&audioEngine, SOUND_FILES[i], MA_SOUND_FLAG_DECODE, NULL, NULL,
                                               &loops[i]) == MA_SUCCESS;
        if (!loopReady[i]) {
            std::cerr << "Could not load " << SOUND_FILES[i] << std::endl;
            continue;
        }
        ma_sound_set_looping(&loops[i], MA_TRUE);
        ma_sound_set_spatialization_enabled(&loops[i], MA_FALSE);   // everywhere around
        ma_sound_set_volume(&loops[i], 0.0f);
        ma_sound_seek_to_pcm_frame(&loops[i], (ma_uint64)(soundRng() % 100000));
        ma_sound_start(&loops[i]);
    }
    thunderReady = ma_sound_init_from_file(&audioEngine, "sounds/thunder.wav", MA_SOUND_FLAG_DECODE, NULL, NULL,
                                           &thunderSound) == MA_SUCCESS;
    if (thunderReady) ma_sound_set_attenuation_model(&thunderSound, ma_attenuation_model_none);   // only its direction
    for (int i = 0; i < CAR_VOICES; i++) carVoiceReady[i] = initPlaced(carVoices[i], "sounds/traffic.wav", 6.0f, 120.0f);
    for (int i = 0; i < BELL_VOICES; i++) bellReady[i] = initOneShot(bellVoices[i], "sounds/bell.wav", 120.0f, 4000.0f);
    owlReady = initOneShot(owlVoice, "sounds/owl.wav", 15.0f, 400.0f);
    flockVoiceReady = initPlaced(flockVoice, "sounds/birds.wav", 10.0f, 200.0f);
    for (int i = 0; i < BANG_VOICES; i++) {
        bangReady[i] = ma_sound_init_from_file(&audioEngine, "sounds/firework.wav", MA_SOUND_FLAG_DECODE, NULL, NULL,
                                               &bangVoices[i]) == MA_SUCCESS;
        if (!bangReady[i]) continue;
        ma_sound_set_attenuation_model(&bangVoices[i], ma_attenuation_model_inverse);
        ma_sound_set_min_distance(&bangVoices[i], 60.0f);
        ma_sound_set_max_distance(&bangVoices[i], 3000.0f);
    }
}

void updateSound() {
    if (!audioReady) return;
    ma_engine_set_volume(&audioEngine, soundEnabled ? 1.0f : 0.0f);
    bool falling = rainEnabled || snowEnabled;
    float target[SOUND_LOOPS];
    target[SOUND_WIND] = glm::clamp(0.12f + windSpeed / 18.0f, 0.0f, 1.0f) * 0.7f;
    target[SOUND_RAIN] = rainEnabled ? 0.8f * precipitation : 0.0f;
    // the far town follows the traffic of the hour (the near cars are placed)
    target[SOUND_TRAFFIC] = trafficEnabled ? 0.04f + 0.24f * trafficDemand(timeOfDay) : 0.0f;
    // the birds: loudest at dawn (the dawn chorus), few in winter; the crickets: warm nights only
    float dawn = glm::smoothstep(4.5f, 5.5f, timeOfDay) * (1.0f - glm::smoothstep(7.0f, 8.5f, timeOfDay));
    float birdSeason = season == SEASON_WINTER ? 0.25f : season == SEASON_AUTUMN ? 0.6f : 1.0f;
    target[SOUND_BIRDS] = (birdsEnabled && !falling)
        ? (0.25f * glm::smoothstep(0.4f, 0.9f, dayFactor) + 0.4f * dawn) * birdSeason : 0.0f;
    float cricketSeason = season == SEASON_SUMMER ? 1.0f : season == SEASON_SPRING ? 0.5f : season == SEASON_AUTUMN ? 0.25f : 0.0f;
    target[SOUND_CRICKETS] = (!falling && snowCover < 0.1f) ? 0.35f * cricketSeason * (1.0f - glm::smoothstep(0.1f, 0.5f, dayFactor)) : 0.0f;
    float k = 1.0f - exp(-1.5f * glm::min(deltaTime, 0.1f));   // the volumes change smoothly, in about a second
    ambientScale += ((musicOn && musicState > 0 ? 0.35f : 1.0f) - ambientScale) * k;
    for (int i = 0; i < SOUND_LOOPS; i++) {
        if (!loopReady[i]) continue;
        loopVolume[i] += (target[i] * ambientScale - loopVolume[i]) * k;
        ma_sound_set_volume(&loops[i], loopVolume[i]);
    }
    if (loopReady[SOUND_WIND]) ma_sound_set_pitch(&loops[SOUND_WIND], 0.85f + windSpeed / 50.0f);
    updateTimedSounds(glm::min(deltaTime, 0.1f));

    // the listener: the camera, where it looks, how fast it moves (for the Doppler effect)
    glm::vec3 listener = cameraPosition();
    glm::vec3 front = myCamera.getFrontDirection();
    glm::vec3 listenerVelocity = deltaTime > 0.0f ? (listener - lastListener) / deltaTime : glm::vec3(0.0f);
    if (glm::length(listenerVelocity) > 200.0f) listenerVelocity = glm::vec3(0.0f);   // a jump (tour, teleport)
    lastListener = listener;
    ma_engine_listener_set_position(&audioEngine, 0, listener.x, listener.y, listener.z);
    ma_engine_listener_set_direction(&audioEngine, 0, front.x, front.y, front.z);
    ma_engine_listener_set_world_up(&audioEngine, 0, 0.0f, 1.0f, 0.0f);
    ma_engine_listener_set_velocity(&audioEngine, 0, listenerVelocity.x, listenerVelocity.y, listenerVelocity.z);

    // the nearest moving cars
    std::vector<std::pair<float, int>> nearestCars;
    for (int i = 0; trafficEnabled && i < (int)cars.size(); i++) {
        if (cars[i].speed < 1.0f || cars[i].out) continue;
        nearestCars.push_back({ glm::distance(listener, glm::vec3(carMatrix(cars[i])[3])), i });
    }
    std::sort(nearestCars.begin(), nearestCars.end());
    for (int v = 0; v < CAR_VOICES; v++) {
        if (!carVoiceReady[v]) continue;
        float target = 0.0f;
        if (v < (int)nearestCars.size() && nearestCars[v].first < 120.0f) {
            const Car& car = cars[nearestCars[v].second];
            glm::mat4 m = carMatrix(car);
            setPlace(carVoices[v], glm::vec3(m[3]) + glm::vec3(0.0f, 0.6f, 0.0f), glm::vec3(m[0]) * car.speed);
            ma_sound_set_pitch(&carVoices[v], 0.8f + car.speed / 40.0f);
            target = 0.9f * ambientScale;
        }
        carVoiceVolume[v] += (target - carVoiceVolume[v]) * k;
        ma_sound_set_volume(&carVoices[v], carVoiceVolume[v]);
    }

    // the flock nearest the camera
    if (flockVoiceReady) {
        glm::vec3 center(0.0f);
        float bestDistance = FLT_MAX;
        for (const Bird& bird : birds) {
            float d = glm::distance(listener, bird.position);
            if (d < bestDistance) { bestDistance = d; center = bird.position; }
        }
        bool singing = birdsEnabled && !birds.empty() && !falling && dayFactor > 0.4f;
        setPlace(flockVoice, center, glm::vec3(0.0f));
        ma_sound_set_volume(&flockVoice, singing ? 0.8f * ambientScale : 0.0f);
    }
    for (const glm::vec3& at : fireworkBursts) {
        pendingBangs.push_back({ at, glm::distance(listener, at) / SPEED_OF_SOUND });
    }
    fireworkBursts.clear();   // heard once (in photo mode the fireworks stop, this list is not made again)
    for (PendingBang& bang : pendingBangs) {
        bang.delay -= glm::min(deltaTime, 0.1f);
        if (bang.delay > 0.0f) continue;
        int v = nextBangVoice;
        nextBangVoice = (nextBangVoice + 1) % BANG_VOICES;
        if (!bangReady[v]) continue;
        ma_sound_set_position(&bangVoices[v], bang.position.x, bang.position.y, bang.position.z);
        ma_sound_seek_to_pcm_frame(&bangVoices[v], 0);
        ma_sound_set_pitch(&bangVoices[v], std::uniform_real_distribution<float>(0.85f, 1.15f)(soundRng));
        ma_sound_set_volume(&bangVoices[v], 0.9f * ambientScale);
        ma_sound_start(&bangVoices[v]);
    }
    pendingBangs.erase(std::remove_if(pendingBangs.begin(), pendingBangs.end(),
                                      [](const PendingBang& b) { return b.delay <= 0.0f; }), pendingBangs.end());
    if (sinceStrike < lastSinceStrike) {   // a new flash: the thunder comes 0.5 - 3 s later
        thunderDelay = std::uniform_real_distribution<float>(0.5f, 3.0f)(soundRng);
    }
    lastSinceStrike = sinceStrike;
    if (thunderReady && thunderDelay >= 0.0f && sinceStrike >= thunderDelay) {
        glm::vec3 from = cameraPosition() + flashDirection * 300.0f;   // from where the flash was
        ma_sound_set_position(&thunderSound, from.x, from.y, from.z);
        ma_sound_seek_to_pcm_frame(&thunderSound, 0);
        ma_sound_set_volume(&thunderSound, 1.1f - 0.25f * thunderDelay);
        ma_sound_start(&thunderSound);
        thunderDelay = -1.0f;
    }
}

void startTourMusic() {
    musicOn = true;
    if (!audioReady) return;
    if (musicState == 0) {
        musicState = ma_sound_init_from_file(&audioEngine, MUSIC_FILE, MA_SOUND_FLAG_STREAM, NULL, NULL, &music)
            == MA_SUCCESS ? 1 : -1;
        if (musicState < 0) std::cerr << "No " << MUSIC_FILE << ": the tour runs without music" << std::endl;
        else ma_sound_set_looping(&music, MA_TRUE);
    }
    if (musicState < 0) return;
    ma_sound_stop(&music);
    ma_sound_reset_stop_time_and_fade(&music);
    ma_sound_seek_to_pcm_frame(&music, 0);
    ma_sound_set_fade_in_milliseconds(&music, 0.0f, MUSIC_VOLUME, 1500);
    ma_sound_start(&music);
}

void stopTourMusic() {
    musicOn = false;
    if (musicState > 0 && ma_sound_is_playing(&music)) ma_sound_stop_with_fade_in_milliseconds(&music, 2000);
}

void shutdownSound() {
    if (!audioReady) return;
    if (musicState > 0) ma_sound_uninit(&music);
    for (int i = 0; i < SOUND_LOOPS; i++) if (loopReady[i]) ma_sound_uninit(&loops[i]);
    for (int i = 0; i < CAR_VOICES; i++) if (carVoiceReady[i]) ma_sound_uninit(&carVoices[i]);
    if (flockVoiceReady) ma_sound_uninit(&flockVoice);
    for (int i = 0; i < BELL_VOICES; i++) if (bellReady[i]) ma_sound_uninit(&bellVoices[i]);
    if (owlReady) ma_sound_uninit(&owlVoice);
    if (thunderReady) ma_sound_uninit(&thunderSound);
    for (int i = 0; i < BANG_VOICES; i++) if (bangReady[i]) ma_sound_uninit(&bangVoices[i]);
    ma_engine_uninit(&audioEngine);
    audioReady = false;
}
