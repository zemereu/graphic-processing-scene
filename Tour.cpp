#include "Tour.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "Sound.hpp"
#include "PostProcess.hpp"

#include <cmath>

// camera tour
struct TourKey {
    glm::vec3 position;
    glm::vec3 target;
};
const std::vector<TourKey> TOUR = {
    {{100.0f, 45.0f, 990.0f}, {100.0f, 8.0f, 700.0f}},
    {{100.0f, 16.0f, 738.0f}, {100.0f, 12.0f, 660.0f}},
    {{152.0f, 15.0f, 684.0f}, {100.0f, 14.0f, 660.0f}},
    {{100.0f, 14.0f, 612.0f}, {100.0f, 12.0f, 300.0f}},
    {{128.0f, 20.0f, 330.0f}, {200.0f, 40.0f, 280.0f}},
    {{132.0f, 12.0f, 214.0f}, {0.0f, 35.0f, 70.0f}},
    {{-30.0f, 8.0f, 150.0f}, {0.0f, 60.0f, 60.0f}},
    {{92.0f, 10.0f, 118.0f}, {70.0f, 6.0f, 30.0f}},
    {{62.0f, 9.0f, 24.0f}, {-60.0f, 3.0f, -40.0f}},
    {{-100.0f, 10.0f, 8.0f}, {-170.0f, 15.0f, 140.0f}},
    {{-118.0f, 16.0f, 92.0f}, {-170.0f, 24.0f, 140.0f}},
    {{-190.0f, 12.0f, 104.0f}, {-240.0f, 2.0f, 90.0f}},
    {{-222.0f, 22.0f, 172.0f}, {-300.0f, 6.0f, 196.0f}},
    {{-300.0f, 10.0f, 196.0f}, {-420.0f, 40.0f, 196.0f}},
    {{-470.0f, 7.0f, 196.0f}, {-640.0f, 10.0f, 230.0f}},
    {{-590.0f, 30.0f, 390.0f}, {-690.0f, 15.0f, 300.0f}},
    {{-650.0f, 60.0f, 195.0f}, {-780.0f, 30.0f, 70.0f}},
    {{-575.0f, 9.0f, 168.0f}, {-552.0f, 2.0f, 138.0f}},
    {{-468.0f, 34.0f, 122.0f}, {-580.0f, 45.0f, 55.0f}},
    {{-470.0f, 44.0f, -20.0f}, {-560.0f, 25.0f, -130.0f}},
    {{-680.0f, 75.0f, -150.0f}, {-700.0f, 60.0f, -330.0f}},
    {{-350.0f, 60.0f, -360.0f}, {-100.0f, 20.0f, -340.0f}},
    {{-100.0f, 16.0f, -322.0f}, {-88.0f, 6.0f, -390.0f}},
    {{-120.0f, 24.0f, -395.0f}, {-190.0f, 20.0f, -455.0f}},
    {{-215.0f, 38.0f, -450.0f}, {-300.0f, 34.0f, -490.0f}},
    {{-310.0f, 50.0f, -495.0f}, {-335.0f, 45.0f, -560.0f}},
    {{-345.0f, 66.0f, -560.0f}, {-260.0f, 60.0f, -540.0f}},
    {{-240.0f, 77.0f, -545.0f}, {-150.0f, 72.0f, -560.0f}},
    {{-175.0f, 86.0f, -555.0f}, {-100.0f, 80.0f, -515.0f}},
    {{-120.0f, 130.0f, -450.0f}, {100.0f, 40.0f, -300.0f}},
    {{80.0f, 60.0f, -300.0f}, {300.0f, 20.0f, -150.0f}},
    {{230.0f, 24.0f, -158.0f}, {404.0f, 38.0f, -150.0f}},
    {{292.0f, 9.0f, -150.0f}, {404.0f, 38.0f, -150.0f}},
    {{360.0f, 33.0f, -150.0f}, {450.0f, 70.0f, -150.0f}},
    {{400.0f, 46.0f, -150.0f}, {450.0f, 65.0f, -150.0f}},
    {{405.0f, 58.0f, -82.0f}, {450.0f, 80.0f, -150.0f}},
    {{380.0f, 62.0f, -20.0f}, {450.0f, 84.0f, -150.0f}},
    {{377.0f, 62.0f, -16.0f}, {450.0f, 84.0f, -150.0f}},
};

// the landmarks tour
struct TourShot {
    glm::vec3 from, to;
    glm::vec3 target;
};
const std::vector<TourShot> SHOTS = {
    {{38.0f, 18.0f, 238.0f}, {30.0f, 19.0f, 232.0f}, {0.0f, 50.0f, 100.0f}},
    {{108.0f, 30.0f, 362.0f}, {116.0f, 31.0f, 366.0f}, {200.0f, 42.0f, 280.0f}},
    {{200.0f, 5.0f, 195.0f}, {210.0f, 5.0f, 192.0f}, {200.0f, 12.0f, 130.0f}},
    {{-112.0f, 6.0f, 722.0f}, {-116.0f, 7.0f, 727.0f}, {-160.0f, 15.0f, 764.0f}},
    {{-205.0f, 5.0f, 192.0f}, {-198.0f, 5.0f, 196.0f}, {-170.0f, 20.0f, 140.0f}},
    {{-385.0f, 10.0f, 330.0f}, {-395.0f, 11.0f, 332.0f}, {-420.0f, 60.0f, 220.0f}},
    {{-620.0f, 6.0f, 372.0f}, {-628.0f, 6.0f, 368.0f}, {-640.0f, 12.0f, 320.0f}},
    {{-560.0f, 14.0f, 230.0f}, {-575.0f, 14.0f, 228.0f}, {-720.0f, 30.0f, 70.0f}},
    {{-628.0f, 14.0f, -186.0f}, {-640.0f, 14.0f, -192.0f}, {-700.0f, 70.0f, -330.0f}},
    {{-45.0f, 95.0f, -450.0f}, {-52.0f, 96.0f, -456.0f}, {-100.0f, 90.0f, -520.0f}},
    {{386.0f, 62.0f, -26.0f}, {378.0f, 62.0f, -18.0f}, {450.0f, 84.0f, -150.0f}},
};
// the flights over the map: generated at the start (initTour) from a line of points across the map, high above
// the ground under them, looking ahead and down
const float FLY_HEIGHT = 190.0f;      // meters above the highest ground near the path (over the towers too)
const float FLY_SPEED = 45.0f;        // meters per second
const std::vector<glm::vec2> FLY_NORTH_SOUTH = {   // x, z: from the mountains in the north to the south of the town
    {-150.0f, -690.0f}, {-120.0f, -470.0f}, {-60.0f, -210.0f}, {0.0f, 50.0f}, {30.0f, 330.0f}, {60.0f, 560.0f}, {80.0f, 700.0f} };
const std::vector<glm::vec2> FLY_EAST_WEST = {     // from the east, along the town and the river, to the west (south of Genex)
    {720.0f, 300.0f}, {450.0f, 260.0f}, {150.0f, 190.0f}, {-150.0f, 230.0f}, {-450.0f, 340.0f}, {-620.0f, 280.0f}, {-740.0f, 200.0f} };

const char* TOUR_NAMES[TOUR_KINDS] = { "Town", "Landmarks", "Flight north - south", "Flight east - west" };

const float SHOT_DURATION = 7.0f;   // seconds per shot
const float FADE_TIME = 1.0f;
const float TOUR_SPEED = 35.0f;   // meters per second along the path
const float TOUR_MIN_SEGMENT = 3.0f;   // seconds, so short segments are not rushed
std::vector<float> tourKeyTimes;
bool tourActive = false;
int tourKind = TOUR_TOWN;
bool shotsTour = false;

// a path for the camera: key points and when it passes them (constant speed)
struct TourPath {
    std::vector<TourKey> keys;
    std::vector<float> times;
};
static TourPath paths[TOUR_KINDS];

static TourPath timedPath(const std::vector<TourKey>& keys, float speed) {
    TourPath path{ keys, { 0.0f } };
    for (size_t i = 0; i + 1 < keys.size(); i++) {
        float length = glm::distance(keys[i].position, keys[i + 1].position);
        path.times.push_back(path.times.back() + glm::max(TOUR_MIN_SEGMENT, length / speed));   // time proportional to the length: constant speed
    }
    return path;
}

// a flight: each point high above the highest ground around it, looking towards the next points and down
static TourPath flightPath(const std::vector<glm::vec2>& line) {
    std::vector<TourKey> keys;
    for (size_t i = 0; i < line.size(); i++) {
        float ground = -1000.0f;
        for (float dx = -150.0f; dx <= 150.0f; dx += 50.0f) {
            for (float dz = -150.0f; dz <= 150.0f; dz += 50.0f) ground = glm::max(ground, groundHeight(line[i].x + dx, line[i].y + dz));
        }
        glm::vec2 next = i + 1 < line.size() ? line[i + 1] : line[i] + (line[i] - line[i - 1]);
        bool last = i + 1 == line.size();
        glm::vec2 ahead = line[i] + glm::normalize(next - line[i]) * (last ? 120.0f : 260.0f);   // the end: looking down
        glm::vec3 position(line[i].x, ground + FLY_HEIGHT, line[i].y);
        keys.push_back({ position, glm::vec3(ahead.x, position.y - (last ? 260.0f : 170.0f), ahead.y) });
    }
    return timedPath(keys, FLY_SPEED);
}
float tourTime = 0.0f;
float screenFade = 0.0f;
static int currentShot = -1;

// Catmull-Rom spline: goes through every key point, smoothly
glm::vec3 catmullRom(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2
        + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

void initTour() {
    paths[TOUR_TOWN] = timedPath(TOUR, TOUR_SPEED);
    paths[TOUR_FLY_NORTH_SOUTH] = flightPath(FLY_NORTH_SOUTH);
    paths[TOUR_FLY_EAST_WEST] = flightPath(FLY_EAST_WEST);
    tourKeyTimes = paths[TOUR_TOWN].times;
}

float tourLength() {
    return shotsTour ? SHOT_DURATION * (float)SHOTS.size() : paths[tourKind].times.back();
}

void startTour(int kind) {
    tourActive = true;
    tourKind = kind;
    shotsTour = kind == TOUR_LANDMARKS;
    tourTime = 0.0f;
    currentShot = -1;
    exposureSnap = true;
    startTourMusic();
}

void stopTour() {
    tourActive = false;
    screenFade = 0.0f;
    stopTourMusic();
    glm::vec3 front = myCamera.getFrontDirection();
    yaw = glm::degrees(atan2(front.z, front.x));
    pitch = glm::degrees(asin(front.y));
    firstMouse = true;   // go on with the mouse from where the tour left the camera
}

void updateShots() {
    int i = (int)(tourTime / SHOT_DURATION);
    if (i >= (int)SHOTS.size()) {
        stopTour();
        return;
    }
    if (i != currentShot) {   // a cut: the exposure starts again from this view
        currentShot = i;
        exposureSnap = true;
    }
    float local = tourTime - i * SHOT_DURATION;
    float u = local / SHOT_DURATION;
    const TourShot& shot = SHOTS[i];
    myCamera.setLookAt(glm::mix(shot.from, shot.to, u), shot.target);
    uploadView();
    float fadeIn = glm::clamp(local / FADE_TIME, 0.0f, 1.0f);
    float fadeOut = i + 1 < (int)SHOTS.size() ? glm::clamp((SHOT_DURATION - local) / FADE_TIME, 0.0f, 1.0f) : 1.0f;
    screenFade = 1.0f - glm::smoothstep(0.0f, 1.0f, glm::min(fadeIn, fadeOut));   // black at both ends of each shot
}

void updateTour() {
    if (!tourActive) return;

    tourTime += deltaTime;
    if (shotsTour) {
        updateShots();
        return;
    }
    screenFade = 1.0f - glm::smoothstep(0.0f, 1.0f, glm::clamp(tourTime / FADE_TIME, 0.0f, 1.0f));
    const TourPath& path = paths[tourKind];
    if (tourTime >= path.times.back()) {
        myCamera.setLookAt(path.keys.back().position, path.keys.back().target);
        uploadView();
        stopTour();
        return;
    }

    int i = 0;
    while (path.times[i + 1] < tourTime) i++;
    float t = (tourTime - path.times[i]) / (path.times[i + 1] - path.times[i]);

    auto key = [&](int k) { return path.keys[glm::clamp(k, 0, (int)path.keys.size() - 1)]; };
    glm::vec3 position = catmullRom(key(i - 1).position, key(i).position, key(i + 1).position, key(i + 2).position, t);
    glm::vec3 target = catmullRom(key(i - 1).target, key(i).target, key(i + 1).target, key(i + 2).target, t);

    myCamera.setLookAt(position, target);
    uploadView();
}
