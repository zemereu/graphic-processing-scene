#pragma once

#include "App.hpp"

extern gps::Model3D terrain;
extern gps::Model3D water;
extern gps::Model3D satuMare;
extern gps::Model3D genex;
extern gps::Model3D genexRestaurant;
extern gps::Model3D genexLights;
extern gps::Model3D romanitaLights, telefoaneLights, satuMareLights;
extern gps::Model3D panorama;
extern gps::Model3D telefoane;
extern gps::Model3D floodlight;
extern gps::Model3D floodlightLens;
extern gps::Model3D lampPost;
extern gps::Model3D trafficLight, trafficLamp;   // tools/traffic_light.py
extern gps::Model3D lampBulb;
extern gps::Model3D cityNorth, citySouth, cityProps, cityLights;
// the vehicles of the traffic and the parked ones
struct VehicleType {
    const char* model;
    const char* lights;
    float length;
    bool painted;
    int trafficWeight;
    bool parks;
};
const int VEHICLE_TYPES = 17;
const int TROLLEYBUS = 16;
extern const VehicleType VEHICLES[VEHICLE_TYPES];
extern gps::Model3D vehicleModels[VEHICLE_TYPES];
extern gps::Model3D vehicleLights[VEHICLE_TYPES];
glm::vec3 vehiclePaint(unsigned int seed);
const float VEHICLE_DISTANCE = 900.0f;   // meters: further away the vehicles are not drawn

extern gps::Model3D motherland, romanita, powerPlant, duga, pripyatBlocks;
extern gps::Model3D motherlandLod, powerPlantLod, dugaLod, pripyatBlocksLod;
extern gps::Model3D ferrisSupport, ferrisWheel, ferrisGondola;
extern gps::Model3D trees;
extern gps::Model3D yardTrees;
extern std::vector<gps::BoundingBox> yardTreeBounds;
// trees near the tour path
const int TREE_SPECIES_COUNT = 8;
const int FIRST_LEAFY_TREE = 5;
extern gps::Model3D treeModels[TREE_SPECIES_COUNT];
struct NearTree {
    int species;
    glm::mat4 model;
    bool forest = false;   // stands where a billboard tree of trees.obj is (trees_forest.txt)
};
extern std::vector<NearTree> nearTrees;
// the leafy trees' crowns (they are merged into yardTrees): where the leaves fall from in autumn
struct LeafyTree {
    glm::vec3 crown;   // its middle
    float radius;
    float ground;      // the height of its foot
};
extern std::vector<LeafyTree> leafyTrees;
struct CityProp {
    int car;
    glm::mat4 model;
    glm::vec3 paint;
};
extern std::vector<CityProp> cityProps_;
extern gps::Model3D detailObjects, detailDecals;
extern std::vector<gps::BoundingBox> detailObjectBounds, detailDecalBounds;
const float DETAIL_DISTANCE = 500.0f;   // meters: small things further away are not drawn
const float DETAIL_SHADOW_DISTANCE = 260.0f;
const float DECAL_DISTANCE = 220.0f;

// where a landmark stands (models/layout.txt)
struct Placement {
    glm::vec3 pos;
    float yaw;
};
extern Placement satuMarePlace, genexPlace, panoramaPlace, motherlandPlace, romanitaPlace, powerPlantPlace,
dugaPlace, pripyatPlace, ferrisPlace, telefoanePlace;
glm::mat4 placed(const Placement& p);
void loadLayout(const char* path);

// flags (tools/flags.py, models/flags/flags.txt)
const int FLAG_KINDS = 2;
extern const char* FLAG_NAMES[FLAG_KINDS];
extern gps::Model3D flagModels[FLAG_KINDS], flagpole;
struct Flag {
    int kind;
    std::string on;
    glm::vec3 top;
    bool pole;
    float angle;
};
extern std::vector<Flag> flags;
void loadFlags(const char* path);
glm::mat4 flagMatrix(const Flag& f);
glm::mat4 flagpoleMatrix(const Flag& f);
const float FLAG_POLE_TOP = 9.6f;

const glm::vec3 RESTAURANT_OFFSET(-8.23f, 107.88f, 26.86f);
const float FERRIS_HUB_HEIGHT = 14.63f;
const float FERRIS_RADIUS = 11.2f;
const int FERRIS_GONDOLAS = 20;

extern float restaurantAngle;
extern float ferrisAngle;

extern glm::vec3 telefoanePos;
extern float telefoaneAngle;
extern float telefoaneScale;

void initModels();
void updateAnimations();
void resetTelefoane();

glm::mat4 satuMareMatrix();
glm::mat4 genexMatrix();
glm::mat4 panoramaMatrix();
glm::mat4 restaurantMatrix();
glm::mat4 ferrisWheelMatrix();
glm::mat4 ferrisGondolaMatrix(int i);
glm::mat4 telefoaneMatrix();
