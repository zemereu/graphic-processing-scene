// What moves on the roads and the sidewalks: the cars and the trolleybuses, the pedestrians.
#pragma once

#include "App.hpp"

// ==============================================================================================================
// Traffic
//
// Traffic on all the roads (models/city/traffic.txt, written by tools/traffic_net.py): every road is split into
// lanes (right-hand traffic) and the lanes are joined through the junctions, the roundabout, the bridge and the
// turning places by short curves. A car follows its lane, keeps its distance to the car in front and at the end of
// the lane goes on into one of the next lanes, chosen at random; it waits in front of a junction while another car
// is on a curve that crosses its own.
// ==============================================================================================================

struct TrafficLane {
    std::vector<glm::vec3> points;
    std::vector<float> distance;    // distance along the lane at each point
    float length = 0.0f;
    float speed = 10.0f;            // speed limit, m/s
    int junction = -1;              // >= 0: a curve through a junction
    std::vector<int> next;          // the lanes a car can go on into
    std::vector<int> conflicts;     // the curves of the same junction that cross this one
    int occupants = 0;              // cars on this lane now
};
struct Car {
    int lane;          // the lane the car is on
    float s;           // distance along the lane
    float speed;       // m/s
    float eagerness;   // multiplies the speed limit
    int next;          // the lane after this one (chosen when the car enters the lane)
    int model;         // index in VEHICLES
    glm::vec3 paint;   // body color (of the painted vehicles)
    float waited;      // seconds spent waiting in front of a junction
    int route = -1;    // >= 0: a trolleybus, its index in trolleyRoute (the lane it is on)
    int stop = 0;      // the next stop of the line it will stop at
    float dwell = 0.0f;   // seconds at the stop so far
};
extern bool trafficEnabled;
extern int trafficCars;                            // how many cars drive on the roads
extern std::vector<TrafficLane> trafficLanes;
extern std::vector<Car> cars;

bool loadTraffic(const char* path);

// the trolleybus line (tools/trolleybus.py, models/trolleybus/route.txt): a loop of lanes under the overhead wires;
// the trolleybuses drive in the traffic like the cars but keep to the loop and stop at its stops
struct TrolleyStop {
    int index;   // in trolleyRoute
    float s;     // along that lane: where the front of the bus stops
};
extern std::vector<int> trolleyRoute;
extern std::vector<TrolleyStop> trolleyStops;
extern gps::Model3D trolleyWires, trolleyPoles;   // the wires and their poles; the poles on the roof of the bus
const int TROLLEYBUSES = 3;
const float TROLLEY_DWELL = 12.0f;   // seconds at each stop
void loadTrolleyRoute(const char* path);

// ==============================================================================================================
// Pedestrians
//
// People walking on the sidewalks and the footpaths (tools/pedestrians.py: models/pedestrians/walks.txt): each one
// walks a way to its end, stops for a moment and walks back, on the right-hand side; the body is drawn in parts
// (body, legs, arms) and the legs and the arms swing (turned around the hip / the shoulder) with the steps.
// ==============================================================================================================

struct Walk {
    std::vector<glm::vec3> points;
    std::vector<float> distance;   // along the way, at each point
    float length = 0.0f;
};
struct Pedestrian {
    int walk;
    float s;          // along the way
    float dir;        // +1 / -1
    float speed;      // m/s
    float side;       // meters to the right of the middle of the way
    float phase;      // of the steps (radians)
    float pause;      // seconds still standing at the end of the way
    float scale;      // height
    int kind;         // which body (PEDESTRIAN_KINDS)
    glm::vec3 coat, trousers;   // colors (linear RGB): the clothes on the torso and the arms, on the legs
};
struct PedestrianPose {
    glm::mat4 body, thighs[2], shins[2], arms[2];
};
// the kinds of people (models/pedestrians/body_<kind>.obj, tools/pedestrians.py): the first three are men
const int PEDESTRIAN_KINDS = 6;
extern const char* PEDESTRIAN_KIND_NAMES[PEDESTRIAN_KINDS];
extern bool pedestriansEnabled;
extern gps::Model3D pedestrianBodies[PEDESTRIAN_KINDS], pedestrianThigh, pedestrianShin, pedestrianArm;
extern std::vector<Walk> walks;
extern std::vector<Pedestrian> pedestrians;
const int PEDESTRIANS = 150;
const float PEDESTRIAN_DISTANCE = 140.0f;   // meters: not drawn further away (tiny)

void loadWalks(const char* path);
void initPedestrians();
void updatePedestrians();
PedestrianPose pedestrianPose(const Pedestrian& p);
void initTraffic();     // spreads the cars over the lanes (again, when their number changes)
void updateTraffic();   // every frame
glm::mat4 carMatrix(const Car& car);
