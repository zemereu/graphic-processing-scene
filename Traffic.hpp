#pragma once

#include "App.hpp"

// traffic on all the roads (models/city/traffic.txt, generated offline)
struct TrafficLane {
    std::vector<glm::vec3> points;
    std::vector<float> distance;
    float length = 0.0f;
    float speed = 10.0f;
    int junction = -1;
    std::vector<int> next;
    std::vector<int> conflicts;
    int occupants = 0;
};
struct Car {
    int lane;
    float s;
    float speed;
    float eagerness;
    int next;
    int model;
    glm::vec3 paint;
    float waited;
    int route = -1;
    int stop = 0;
    float dwell = 0.0f;
};
extern bool trafficEnabled;
extern int trafficCars;
extern std::vector<TrafficLane> trafficLanes;
extern std::vector<Car> cars;

bool loadTraffic(const char* path);

// the trolleybus line (tools/trolleybus.py, models/trolleybus/route.txt)
struct TrolleyStop {
    int index;
    float s;
};
extern std::vector<int> trolleyRoute;
extern std::vector<TrolleyStop> trolleyStops;
extern gps::Model3D trolleyWires, trolleyPoles;
const int TROLLEYBUSES = 3;
const float TROLLEY_DWELL = 12.0f;   // seconds at each stop
void loadTrolleyRoute(const char* path);

// pedestrians: people walking on the sidewalks and footpaths (tools/pedestrians.py)
struct Walk {
    std::vector<glm::vec3> points;
    std::vector<float> distance;
    float length = 0.0f;
};
struct Pedestrian {
    int walk;
    float s;
    float dir;
    float speed;
    float side;
    float phase;
    float pause;
    float scale;
    int kind;
    glm::vec3 coat, trousers;
};
struct PedestrianPose {
    glm::mat4 body, thighs[2], shins[2], arms[2];
};
// the kinds of people (models/pedestrians/body_<kind>.obj, tools/pedestrians.py)
const int PEDESTRIAN_KINDS = 6;
extern const char* PEDESTRIAN_KIND_NAMES[PEDESTRIAN_KINDS];
extern bool pedestriansEnabled;
extern gps::Model3D pedestrianBodies[PEDESTRIAN_KINDS], pedestrianThigh, pedestrianShin, pedestrianArm;
extern std::vector<Walk> walks;
extern std::vector<Pedestrian> pedestrians;
const int PEDESTRIANS = 150;
const float PEDESTRIAN_DISTANCE = 220.0f;   // meters: not drawn further away (tiny)

void loadWalks(const char* path);
void initPedestrians();
void updatePedestrians();
PedestrianPose pedestrianPose(const Pedestrian& p);
void initTraffic();
void updateTraffic();
glm::mat4 carMatrix(const Car& car);
