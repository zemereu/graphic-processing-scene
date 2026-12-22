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
    bool out = false;   // off the roads at this hour (traffic by the hour): not driven, not drawn
};
// traffic lights at the junctions where three or more roads meet: the roads along one axis (east-west or
// north-south) have green while the others wait; red, amber, green as in a real cycle
enum SignalState { SIGNAL_RED, SIGNAL_AMBER, SIGNAL_GREEN };
struct TrafficSignal {
    int lane;        // the road that ends at the junction
    int junction;
    int phase;       // 0 = east-west, 1 = north-south
    glm::mat4 model; // the pole, beside the road before the junction, facing the cars
};
extern bool trafficLightsEnabled;
extern std::vector<TrafficSignal> trafficSignals;
const float SIGNAL_GREEN_TIME = 18.0f;   // seconds
const float SIGNAL_AMBER_TIME = 3.0f;
const float SIGNAL_ALL_RED_TIME = 2.0f;  // both directions red between the phases
SignalState signalState(const TrafficSignal& signal);

extern bool trafficEnabled;
extern int trafficCars;
// how busy the town is by the hour: the rush hours full, the night almost empty (cars and people go away
// and come back out of sight of the camera)
extern bool trafficByHour;
float trafficDemand(float hour);   // 0..1
void updateTrafficByHour();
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
    int crosswalk[2] = { -1, -1 };   // at the start and at the end: a crossing to the sidewalk across the road
};
// at the junctions with traffic lights the sidewalks on the two sides of a road are joined: people wait at
// the curb until the cars on that road have red, then cross
struct Crosswalk {
    int toWalk;
    int toEnd;       // 0 = the start of that walk, 1 = its end
    int junction;
    int phase;       // the road's axis: its cars must have red (0 = east-west, 1 = north-south)
};
extern std::vector<Crosswalk> crosswalks;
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
    int crossing = -1;   // the crosswalk being waited at or crossed
    bool waiting = false;
    float crossT = 0.0f;   // 0..1 across
    glm::vec3 crossFrom, crossTo;
    bool out = false;   // at home at this hour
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
void findCrosswalks();   // after the traffic lights
void initPedestrians();
void updatePedestrians();
PedestrianPose pedestrianPose(const Pedestrian& p);
void initTraffic();
void updateTraffic();
glm::mat4 carMatrix(const Car& car);
