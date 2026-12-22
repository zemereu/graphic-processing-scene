#include "Traffic.hpp"
#include "Scene.hpp"
#include "Lighting.hpp"

#include <fstream>
#include <map>
#include <algorithm>
#include <cfloat>
#include <random>
#include <sstream>

// Traffic
const float CAR_GAP = 2.5f;
bool trafficEnabled = true;
int trafficCars = 200;
std::vector<TrafficLane> trafficLanes;
std::vector<Car> cars;
std::mt19937 trafficRng(7);

bool loadTraffic(const char* path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "Cannot open " << path << std::endl;
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream words(line);
        std::string tag;
        words >> tag;
        if (tag == "lane") {
            int id, junction, n;
            float speed;
            words >> id >> junction >> speed >> n;
            if ((int)trafficLanes.size() <= id) trafficLanes.resize(id + 1);
            TrafficLane& lane = trafficLanes[id];
            lane.junction = junction;
            lane.speed = speed;
            for (int i = 0; i < n; i++) {
                glm::vec3 p;
                words >> p.x >> p.y >> p.z;
                lane.distance.push_back(lane.points.empty() ? 0.0f : lane.distance.back() + glm::distance(lane.points.back(), p));
                lane.points.push_back(p);
            }
            lane.length = lane.distance.back();
        } else if (tag == "next" || tag == "conf") {
            int id, k, other;
            words >> id >> k;
            std::vector<int>& list = tag == "next" ? trafficLanes[id].next : trafficLanes[id].conflicts;
            for (int i = 0; i < k; i++) {
                words >> other;
                list.push_back(other);
            }
        }
    }
    return !trafficLanes.empty();
}

std::vector<int> trolleyRoute;
std::vector<TrolleyStop> trolleyStops;
gps::Model3D trolleyWires, trolleyPoles;

void loadTrolleyRoute(const char* path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "Could not open " << path << ": no trolleybus" << std::endl;
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string tag;
        ls >> tag;
        if (tag == "route") {
            int lane;
            while (ls >> lane) trolleyRoute.push_back(lane);
        } else if (tag == "stop") {
            TrolleyStop stop;
            if (ls >> stop.index >> stop.s) trolleyStops.push_back(stop);
        }
    }
    for (int lane : trolleyRoute) {
        if (lane < 0 || lane >= (int)trafficLanes.size()) { trolleyRoute.clear(); trolleyStops.clear(); return; }
    }
}

int pickNextLane(int lane) {
    const std::vector<int>& next = trafficLanes[lane].next;
    std::uniform_int_distribution<int> pick(0, (int)next.size() - 1);
    return next[pick(trafficRng)];
}

// the cars are spread over the lanes (not the junctions), at least 12 m apart
static void initTrafficSignals();

void initTraffic() {
    initTrafficSignals();
    findCrosswalks();
    cars.clear();
    for (TrafficLane& lane : trafficLanes) lane.occupants = 0;
    std::vector<int> roads;
    std::vector<float> weights;
    for (int i = 0; i < (int)trafficLanes.size(); i++) {
        if (trafficLanes[i].junction < 0 && trafficLanes[i].length > 20.0f) {
            roads.push_back(i);
            weights.push_back(trafficLanes[i].length);
        }
    }
    if (roads.empty()) return;
    std::discrete_distribution<int> pickLane(weights.begin(), weights.end());
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    std::vector<int> weights_;
    for (int i = 0; i < VEHICLE_TYPES; i++) weights_.push_back(VEHICLES[i].trafficWeight);
    std::discrete_distribution<int> pickType(weights_.begin(), weights_.end());
    for (int attempt = 0; attempt < trafficCars * 20 && (int)cars.size() < trafficCars; attempt++) {
        int lane = roads[pickLane(trafficRng)];
        int type = pickType(trafficRng);
        float length = VEHICLES[type].length;
        float s = 0.5f * length + unit(trafficRng) * (trafficLanes[lane].length - length);
        bool free = true;
        for (const Car& car : cars) {
            if (car.lane == lane && fabs(car.s - s) < 8.0f + 0.5f * (length + VEHICLES[car.model].length)) free = false;
        }
        if (!free) continue;
        float eagerness = 0.85f + 0.25f * unit(trafficRng);
        if (length > 6.0f) eagerness *= 0.8f;
        cars.push_back(Car{ lane, s, trafficLanes[lane].speed * eagerness, eagerness, pickNextLane(lane),
                            type, vehiclePaint((unsigned int)trafficRng()), 0.0f });
        trafficLanes[lane].occupants++;
    }
    if (trolleyRoute.empty()) return;
    for (int b = 0; b < TROLLEYBUSES; b++) {
        int index = (int)(trolleyRoute.size() * b / TROLLEYBUSES);
        while (trafficLanes[trolleyRoute[index]].junction >= 0) index = (index + 1) % (int)trolleyRoute.size();
        int lane = trolleyRoute[index];
        Car bus{ lane, 0.5f * VEHICLES[TROLLEYBUS].length + 1.0f, 0.0f, 0.8f,
                 trolleyRoute[(index + 1) % trolleyRoute.size()], TROLLEYBUS, glm::vec3(1.0f), 0.0f };
        bus.route = index;
        bus.stop = 0;
        while (bus.stop < (int)trolleyStops.size() && trolleyStops[bus.stop].index < index) bus.stop++;
        if (bus.stop >= (int)trolleyStops.size()) bus.stop = 0;
        for (int i = (int)cars.size() - 1; i >= 0; i--) {
            if (cars[i].lane == lane && fabs(cars[i].s - bus.s) < 14.0f) {
                trafficLanes[lane].occupants--;
                cars.erase(cars.begin() + i);
            }
        }
        cars.push_back(bus);
        trafficLanes[lane].occupants++;
    }
}

bool trafficLightsEnabled = true;
std::vector<TrafficSignal> trafficSignals;
static std::vector<int> laneSignal;         // for each lane, its signal (-1 = none)
static std::vector<float> junctionOffset;   // the junctions do not all switch at the same moment
static float trafficClock = 0.0f;

static void initTrafficSignals() {
    trafficSignals.clear();
    laneSignal.assign(trafficLanes.size(), -1);
    std::map<int, std::vector<int>> approaches;   // junction -> the roads that end at it
    int junctions = 0;
    for (int i = 0; i < (int)trafficLanes.size(); i++) {
        junctions = glm::max(junctions, trafficLanes[i].junction + 1);
        if (trafficLanes[i].junction >= 0) continue;
        for (int next : trafficLanes[i].next) {
            if (trafficLanes[next].junction >= 0) {
                approaches[trafficLanes[next].junction].push_back(i);
                break;
            }
        }
    }
    junctionOffset.assign(junctions, 0.0f);
    float cycle = 2.0f * (SIGNAL_GREEN_TIME + SIGNAL_AMBER_TIME + SIGNAL_ALL_RED_TIME);
    for (auto& entry : approaches) {
        if (entry.second.size() < 3) continue;   // a bend or a merge: no lights
        junctionOffset[entry.first] = fmod(entry.first * 7.3f, cycle);
        for (int lane : entry.second) {
            const std::vector<glm::vec3>& p = trafficLanes[lane].points;
            glm::vec3 end = p.back();
            glm::vec3 dir = glm::normalize(end - p[p.size() - 2]);
            glm::vec3 side = glm::normalize(glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f)));   // right of the road
            glm::vec3 base = end + side * 4.0f - dir * 1.5f;
            base.y = end.y - 0.25f;
            glm::mat4 m(1.0f);
            m[0] = glm::vec4(-dir, 0.0f);   // the lights face the cars that come
            m[1] = glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);
            m[2] = glm::vec4(glm::cross(-dir, glm::vec3(0.0f, 1.0f, 0.0f)), 0.0f);
            m[3] = glm::vec4(base, 1.0f);
            int phase = fabs(dir.x) > fabs(dir.z) ? 0 : 1;
            laneSignal[lane] = (int)trafficSignals.size();
            trafficSignals.push_back({ lane, entry.first, phase, m });
        }
    }
}

SignalState signalState(const TrafficSignal& signal) {
    if (!trafficLightsEnabled) return SIGNAL_GREEN;
    float half = SIGNAL_GREEN_TIME + SIGNAL_AMBER_TIME + SIGNAL_ALL_RED_TIME;
    float t = fmod(trafficClock + junctionOffset[signal.junction], 2.0f * half) - (signal.phase == 1 ? half : 0.0f);
    if (t < 0.0f) t += 2.0f * half;
    if (t < SIGNAL_GREEN_TIME) return SIGNAL_GREEN;
    if (t < SIGNAL_GREEN_TIME + SIGNAL_AMBER_TIME) return SIGNAL_AMBER;
    return SIGNAL_RED;
}

// seconds until the cars of this axis get green again; 0 while they have green or amber
static float redLeft(int junction, int phase) {
    float half = SIGNAL_GREEN_TIME + SIGNAL_AMBER_TIME + SIGNAL_ALL_RED_TIME;
    float t = fmod(trafficClock + junctionOffset[junction], 2.0f * half) - (phase == 1 ? half : 0.0f);
    if (t < 0.0f) t += 2.0f * half;
    if (t < SIGNAL_GREEN_TIME + SIGNAL_AMBER_TIME) return 0.0f;
    return 2.0f * half - t;
}

bool junctionFree(int lane) {
    const TrafficLane& curve = trafficLanes[lane];
    for (int other : curve.conflicts) {
        if (trafficLanes[other].occupants > 0) return false;
    }
    return true;
}

bool trafficByHour = true;

float trafficDemand(float hour) {
    // a value each hour, from midnight; in between: linear
    static const float BY_HOUR[24] = { 0.14f, 0.09f, 0.06f, 0.05f, 0.07f, 0.18f, 0.45f, 0.9f, 1.0f, 0.75f, 0.6f, 0.6f,
                                       0.65f, 0.65f, 0.6f, 0.7f, 0.9f, 1.0f, 0.95f, 0.7f, 0.5f, 0.4f, 0.3f, 0.2f };
    if (!trafficByHour) return 1.0f;
    float h = glm::mod(hour, 24.0f);
    int a = (int)h % 24, b = (a + 1) % 24;
    return glm::mix(BY_HOUR[a], BY_HOUR[b], h - floorf(h));
}

// once a second: cars and people that should not be out at this hour go, those that should come back;
// either only far from the camera (they do not vanish in front of it)
void updateTrafficByHour() {
    static float clock = 0.0f;
    clock += glm::min(deltaTime, 0.1f);
    if (clock < 1.0f) return;
    clock = 0.0f;
    glm::vec3 camera = cameraPosition();
    float demand = trafficDemand(timeOfDay);
    for (int i = 0; i < (int)cars.size(); i++) {
        Car& car = cars[i];
        if (car.route >= 0) continue;   // the trolleybuses keep their timetable
        bool wanted = (i + 0.5f) / cars.size() < demand;   // the cars were placed at random: the first ones stay
        if (wanted != car.out) continue;
        glm::vec3 p(carMatrix(car)[3]);
        if (glm::distance(p, camera) < 160.0f) continue;
        if (wanted) {   // back on the road, if its place there is free
            bool free = true;
            for (const Car& other : cars) {
                if (&other != &car && !other.out && other.lane == car.lane && fabs(other.s - car.s) < 14.0f) free = false;
            }
            if (!free) continue;
            car.out = false;
            car.speed = 0.0f;
            trafficLanes[car.lane].occupants++;
        } else {
            car.out = true;
            trafficLanes[car.lane].occupants--;
        }
    }
    float walkers = glm::clamp(demand * 1.1f, 0.08f, 1.0f);
    for (int i = 0; i < (int)pedestrians.size(); i++) {
        Pedestrian& p = pedestrians[i];
        bool wanted = (i + 0.5f) / pedestrians.size() < walkers;
        if (wanted != p.out || p.crossing >= 0) continue;
        if (glm::distance(glm::vec3(pedestrianPose(p).body[3]), camera) < 120.0f) continue;
        p.out = !wanted;
    }
}

void updateTraffic() {
    if (!trafficEnabled || trafficLanes.empty()) return;
    float dt = glm::min(deltaTime, 0.1f);
    trafficClock += dt;
    std::vector<std::vector<int>> onLane(trafficLanes.size());
    for (int i = 0; i < (int)cars.size(); i++) if (!cars[i].out) onLane[cars[i].lane].push_back(i);
    for (std::vector<int>& list : onLane) {
        std::sort(list.begin(), list.end(), [](int a, int b) { return cars[a].s < cars[b].s; });
    }
    auto half = [&](int i) { return 0.5f * VEHICLES[cars[i].model].length; };
    auto firstCar = [&](int lane) {
        return onLane[lane].empty() ? FLT_MAX : cars[onLane[lane].front()].s - half(onLane[lane].front());
    };
    for (int i = 0; i < (int)cars.size(); i++) {
        Car& car = cars[i];
        if (car.out) continue;
        const TrafficLane& lane = trafficLanes[car.lane];
        float toEnd = lane.length - car.s;
        float gap = FLT_MAX;
        const std::vector<int>& here = onLane[car.lane];
        auto it = std::find(here.begin(), here.end(), i);
        if (it + 1 != here.end()) {
            gap = cars[*(it + 1)].s - half(*(it + 1)) - car.s - half(i);
        } else {
            gap = toEnd + firstCar(car.next) - half(i);
            const TrafficLane& next = trafficLanes[car.next];
            if (next.junction >= 0 && !next.next.empty()) {
                gap = glm::min(gap, toEnd + next.length + firstCar(next.next[0]) - half(i));
                bool blocked = !junctionFree(car.next) ||
                               firstCar(next.next[0]) < 2.0f * half(i) + CAR_GAP;
                // a busy junction: wait before it, not in it
                if (lane.junction < 0 && blocked && car.waited < 8.0f) gap = glm::min(gap, toEnd - half(i) + 1.0f);
                // the traffic light: stop at red; at amber too, unless too close to stop
                if (lane.junction < 0 && laneSignal[car.lane] >= 0) {
                    SignalState state = signalState(trafficSignals[laneSignal[car.lane]]);
                    float stopping = car.speed * car.speed / (2.0f * 5.0f) + 1.0f;
                    if (state == SIGNAL_RED || (state == SIGNAL_AMBER && toEnd - half(i) > stopping)) {
                        gap = glm::min(gap, toEnd - half(i) + 1.0f);
                    }
                }
            }
        }
        if (car.route >= 0 && !trolleyStops.empty()) {
            const TrolleyStop& stop = trolleyStops[car.stop];
            if (stop.index == car.route) {
                float toStop = stop.s - (car.s + half(i));
                if (toStop > -1.0f) {
                    gap = glm::min(gap, toStop + CAR_GAP);
                    if (toStop < 1.0f && car.speed < 0.3f) car.dwell += dt;
                    if (car.dwell > TROLLEY_DWELL) {
                        car.dwell = 0.0f;
                        car.stop = (car.stop + 1) % (int)trolleyStops.size();
                    }
                } else {
                    car.stop = (car.stop + 1) % (int)trolleyStops.size();
                }
            }
        }
        float target = glm::min(lane.speed * car.eagerness, sqrtf(glm::max(0.0f, 2.0f * 5.0f * (gap - CAR_GAP))));
        car.speed = car.speed < target ? glm::min(target, car.speed + 3.0f * dt) : glm::max(target, car.speed - 9.0f * dt);
        car.waited = (car.speed < 0.3f && toEnd - half(i) < 4.0f) ? car.waited + dt : 0.0f;
        car.s += car.speed * dt;
        while (car.s >= trafficLanes[car.lane].length) {
            car.s -= trafficLanes[car.lane].length;
            trafficLanes[car.lane].occupants--;
            car.lane = car.next;
            trafficLanes[car.lane].occupants++;
            if (car.route >= 0) {
                car.route = (car.route + 1) % (int)trolleyRoute.size();
                car.next = trolleyRoute[(car.route + 1) % trolleyRoute.size()];
            } else {
                car.next = pickNextLane(car.lane);
            }
        }
    }
}

// position and orientation of a car on its lane (it faces +X in model space)
glm::mat4 carMatrix(const Car& car) {
    const TrafficLane& lane = trafficLanes[car.lane];
    int i = (int)(std::upper_bound(lane.distance.begin(), lane.distance.end(), car.s) - lane.distance.begin()) - 1;
    i = glm::clamp(i, 0, (int)lane.points.size() - 2);
    float t = glm::clamp((car.s - lane.distance[i]) / glm::max(lane.distance[i + 1] - lane.distance[i], 1e-4f), 0.0f, 1.0f);
    glm::vec3 position = glm::mix(lane.points[i], lane.points[i + 1], t);
    glm::vec3 forward = glm::normalize(lane.points[i + 1] - lane.points[i]);
    glm::vec3 side = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    glm::vec3 up = glm::cross(side, forward);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(forward, 0.0f);
    m[1] = glm::vec4(up, 0.0f);
    m[2] = glm::vec4(side, 0.0f);
    m[3] = glm::vec4(position, 1.0f);
    return m;
}

bool pedestriansEnabled = true;
const char* PEDESTRIAN_KIND_NAMES[PEDESTRIAN_KINDS] = { "man", "man_old", "man_cap", "woman", "woman_bun", "babushka" };
gps::Model3D pedestrianBodies[PEDESTRIAN_KINDS], pedestrianThigh, pedestrianShin, pedestrianArm;
std::vector<Walk> walks;
std::vector<Pedestrian> pedestrians;
static std::mt19937 pedestrianRng(11);
const float STRIDE = 1.4f;   // meters per two steps (one swing of the legs back and forth)

void loadWalks(const char* path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "Could not open " << path << ": no pedestrians" << std::endl;
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string tag;
        int n = 0;
        if (!(ls >> tag >> n) || tag != "walk") continue;
        Walk w;
        for (int i = 0; i < n; i++) {
            glm::vec3 p;
            ls >> p.x >> p.y >> p.z;
            w.distance.push_back(w.points.empty() ? 0.0f : w.distance.back() + glm::distance(w.points.back(), p));
            w.points.push_back(p);
        }
        if (w.points.size() >= 2) {
            w.length = w.distance.back();
            walks.push_back(w);
        }
    }
}

void initPedestrians() {
    pedestrians.clear();
    if (walks.empty()) return;
    static const unsigned char coats[][3] = {
        { 90, 70, 55 }, { 60, 65, 75 }, { 120, 40, 35 }, { 45, 55, 45 }, { 150, 130, 100 }, { 70, 80, 110 },
        { 160, 150, 140 }, { 35, 35, 38 }, { 110, 90, 50 }, { 130, 60, 80 }, { 80, 100, 90 }, { 180, 170, 150 } };
    static const unsigned char trousers[][3] = {
        { 30, 32, 40 }, { 45, 45, 48 }, { 60, 50, 40 }, { 25, 25, 27 }, { 70, 72, 78 }, { 40, 45, 70 } };
    static const unsigned char stockings[][3] = { { 200, 160, 135 }, { 185, 150, 125 }, { 40, 36, 36 }, { 70, 60, 55 } };
    auto linear = [](const unsigned char* c) { return glm::pow(glm::vec3(c[0], c[1], c[2]) / 255.0f, glm::vec3(2.2f)); };
    std::vector<float> weights;
    for (const Walk& w : walks) weights.push_back(w.length);
    std::discrete_distribution<int> pickWalk(weights.begin(), weights.end());
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int i = 0; i < PEDESTRIANS; i++) {
        Pedestrian p;
        p.walk = pickWalk(pedestrianRng);
        p.s = unit(pedestrianRng) * walks[p.walk].length;
        p.dir = unit(pedestrianRng) < 0.5f ? 1.0f : -1.0f;
        p.speed = 1.1f + 0.45f * unit(pedestrianRng);
        p.side = 0.35f + 0.45f * unit(pedestrianRng);
        p.phase = unit(pedestrianRng) * glm::two_pi<float>();
        p.pause = 0.0f;
        p.scale = 0.9f + 0.18f * unit(pedestrianRng);
        p.coat = linear(coats[pedestrianRng() % (sizeof(coats) / sizeof(coats[0]))]);
        p.kind = (int)(pedestrianRng() % PEDESTRIAN_KINDS);
        bool woman = p.kind >= 3;
        p.trousers = woman ? linear(stockings[pedestrianRng() % (sizeof(stockings) / sizeof(stockings[0]))])
                           : linear(trousers[pedestrianRng() % (sizeof(trousers) / sizeof(trousers[0]))]);
        if (woman) p.scale *= 0.95f;
        pedestrians.push_back(p);
    }
}

std::vector<Crosswalk> crosswalks;
const float CROSSWALK_CHANCE = 0.7f;   // at the end of a sidewalk with a crossing: cross, or turn back

// the end of a walk and the direction from the walk to it (towards the junction)
static void walkEnd(const Walk& w, int end, glm::vec3& point, glm::vec3& out) {
    size_t n = w.points.size();
    point = end ? w.points[n - 1] : w.points[0];
    out = end ? w.points[n - 1] - w.points[n - 2] : w.points[0] - w.points[1];
    out.y = 0.0f;
    out = glm::normalize(out);
}

// the sidewalks end before each junction; at the junctions with lights, the end of each one is joined to the
// end of the sidewalk across the same road: about opposite, both leading to the junction
void findCrosswalks() {
    crosswalks.clear();
    for (Walk& w : walks) w.crosswalk[0] = w.crosswalk[1] = -1;
    std::map<int, std::pair<glm::vec3, int>> centers;   // junction -> the mean of its approach ends
    for (const TrafficSignal& signal : trafficSignals) {
        auto& c = centers[signal.junction];
        c.first += trafficLanes[signal.lane].points.back();
        c.second++;
    }
    for (int a = 0; a < (int)walks.size(); a++) {
        for (int ea = 0; ea < 2; ea++) {
            if (walks[a].crosswalk[ea] >= 0) continue;
            glm::vec3 p, out;
            walkEnd(walks[a], ea, p, out);
            int junction = -1;
            glm::vec3 center;
            for (auto& c : centers) {
                glm::vec3 m = c.second.first / (float)c.second.second;
                if (glm::distance(glm::vec2(p.x, p.z), glm::vec2(m.x, m.z)) < 30.0f) { junction = c.first; center = m; }
            }
            if (junction < 0) continue;
            float best = 1e9f;
            int bestWalk = -1, bestEnd = 0;
            for (int b = 0; b < (int)walks.size(); b++) {
                for (int eb = 0; eb < 2; eb++) {
                    if (b == a || walks[b].crosswalk[eb] >= 0) continue;
                    glm::vec3 q, out2;
                    walkEnd(walks[b], eb, q, out2);
                    glm::vec3 across = q - p;
                    across.y = 0.0f;
                    float length = glm::length(across);
                    if (length < 5.0f || length > 24.0f) continue;
                    if (fabs(glm::dot(across / length, out)) > 0.35f || glm::dot(out, out2) < 0.8f) continue;
                    if (fabs(glm::distance(p, center) - glm::distance(q, center)) > 6.0f) continue;
                    if (length < best) { best = length; bestWalk = b; bestEnd = eb; }
                }
            }
            if (bestWalk < 0) continue;
            int phase = fabs(out.x) > fabs(out.z) ? 0 : 1;   // the road runs along the sidewalks
            walks[a].crosswalk[ea] = (int)crosswalks.size();
            crosswalks.push_back({ bestWalk, bestEnd, junction, phase });
            walks[bestWalk].crosswalk[bestEnd] = (int)crosswalks.size();
            crosswalks.push_back({ a, ea, junction, phase });
        }
    }
}

// where a person is on a walk: the middle of the sidewalk, moved to one side
static glm::vec3 walkPosition(const Walk& w, float s, float dir, float sideOffset, glm::vec3* forwardOut = nullptr) {
    int i = (int)(std::upper_bound(w.distance.begin(), w.distance.end(), s) - w.distance.begin()) - 1;
    i = glm::clamp(i, 0, (int)w.points.size() - 2);
    float t = glm::clamp((s - w.distance[i]) / glm::max(w.distance[i + 1] - w.distance[i], 1e-4f), 0.0f, 1.0f);
    glm::vec3 along = w.points[i + 1] - w.points[i];
    along.y = 0.0f;
    glm::vec3 forward = glm::normalize(along) * dir;
    glm::vec3 side = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    if (forwardOut) *forwardOut = forward;
    return glm::mix(w.points[i], w.points[i + 1], t) + side * sideOffset;
}

void updatePedestrians() {
    if (!pedestriansEnabled) return;
    float dt = glm::min(deltaTime, 0.1f);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (Pedestrian& p : pedestrians) {
        if (p.out) continue;
        if (p.crossing >= 0) {
            const Crosswalk& c = crosswalks[p.crossing];
            float length = glm::max(glm::distance(p.crossFrom, p.crossTo), 1.0f);
            if (p.waiting) {   // at the curb: go when the cars of this road have red for long enough to cross
                bool go = !trafficEnabled || !trafficLightsEnabled || redLeft(c.junction, c.phase) > length / p.speed + 1.0f;
                if (!go) continue;
                p.waiting = false;
            }
            p.crossT += p.speed * dt / length;
            p.phase = fmod(p.phase + p.speed * dt / STRIDE * glm::two_pi<float>(), glm::two_pi<float>());
            if (p.crossT >= 1.0f) {   // across: on along the other sidewalk, away from the junction
                p.walk = c.toWalk;
                p.s = c.toEnd ? walks[c.toWalk].length : 0.0f;
                p.dir = c.toEnd ? -1.0f : 1.0f;
                p.crossing = -1;
            }
            continue;
        }
        if (p.pause > 0.0f) {
            p.pause -= dt;
            continue;
        }
        const Walk& w = walks[p.walk];
        p.s += p.dir * p.speed * dt;
        p.phase = fmod(p.phase + p.speed * dt / STRIDE * glm::two_pi<float>(), glm::two_pi<float>());
        if (p.s > w.length || p.s < 0.0f) {
            int end = p.s > w.length ? 1 : 0;
            p.s = glm::clamp(p.s, 0.0f, w.length);
            int crosswalk = w.crosswalk[end];
            if (crosswalk >= 0 && trafficLightsEnabled && unit(pedestrianRng) < CROSSWALK_CHANCE) {
                const Crosswalk& c = crosswalks[crosswalk];
                const Walk& to = walks[c.toWalk];
                p.crossing = crosswalk;
                p.waiting = true;
                p.crossT = 0.0f;
                p.crossFrom = walkPosition(w, p.s, p.dir, p.side);
                float toDir = c.toEnd ? -1.0f : 1.0f;
                p.crossTo = walkPosition(to, c.toEnd ? to.length : 0.0f, toDir, p.side);
                continue;
            }
            p.dir = -p.dir;
            p.pause = 0.5f + 3.5f * unit(pedestrianRng);
        }
    }
}

PedestrianPose pedestrianPose(const Pedestrian& p) {
    glm::vec3 position, forward;
    float moving = p.pause > 0.0f ? 0.0f : 1.0f;
    if (p.crossing >= 0) {   // waiting at the curb or crossing: on the line between the two sidewalks
        forward = p.crossTo - p.crossFrom;
        forward.y = 0.0f;
        forward = glm::normalize(forward);
        position = glm::mix(p.crossFrom, p.crossTo, p.crossT);
        moving = p.waiting ? 0.0f : 1.0f;
    } else {
        position = walkPosition(walks[p.walk], p.s, p.dir, p.side, &forward);
    }
    glm::vec3 side = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    float swing = glm::radians(22.0f) * sin(p.phase) * moving;
    position.y += 0.02f * fabs(cos(p.phase)) * moving;
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(forward, 0.0f);
    m[1] = glm::vec4(0.0f, 1.0f, 0.0f, 0.0f);
    m[2] = glm::vec4(side, 0.0f);
    m[3] = glm::vec4(position, 1.0f);
    m = glm::scale(m, glm::vec3(p.scale));
    PedestrianPose pose;
    const glm::vec3 z(0.0f, 0.0f, 1.0f);
    pose.body = glm::rotate(m, glm::radians(-2.5f) * moving, z);
    for (int k = 0; k < 2; k++) {
        float sign = k == 0 ? 1.0f : -1.0f;
        float hip = sign * swing;
        float forward = glm::max(0.0f, sign * (float)cos(p.phase)) * moving;
        float knee = glm::radians(4.0f + 50.0f * forward * forward);
        pose.thighs[k] = glm::rotate(glm::translate(m, glm::vec3(0.0f, 0.92f, sign * 0.095f)), hip, z);
        pose.shins[k] = glm::rotate(glm::translate(pose.thighs[k], glm::vec3(0.0f, -0.44f, 0.0f)), -knee, z);
        pose.arms[k] = glm::rotate(glm::rotate(glm::translate(pose.body, glm::vec3(0.0f, 1.42f, sign * 0.2f)),
                                               -0.9f * hip, z), glm::radians(-6.0f) * sign, glm::vec3(1, 0, 0));
    }
    return pose;
}
