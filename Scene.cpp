#include "Scene.hpp"
#include "Traffic.hpp"
#include "Lighting.hpp"
#include "UI.hpp"
#include "Weather.hpp"

#include <fstream>
#include <algorithm>
#include <cfloat>
#include <random>
#include <sstream>

gps::Model3D terrain;
gps::Model3D water;
gps::Model3D satuMare;
gps::Model3D genex;
gps::Model3D genexRestaurant;
gps::Model3D genexLights;
gps::Model3D romanitaLights, telefoaneLights, satuMareLights;
gps::Model3D panorama;
gps::Model3D telefoane;
gps::Model3D floodlight;
gps::Model3D floodlightLens;
gps::Model3D lampPost;
gps::Model3D lampBulb;
gps::Model3D trafficLight, trafficLamp;
gps::Model3D cityNorth, citySouth, cityProps, cityLights;
std::vector<CityProp> cityProps_;
const VehicleType VEHICLES[VEHICLE_TYPES] = {
    { "models/cars/car_red.obj", "models/cars/car_lights.obj", 4.35f, false, 3, true },
    { "models/cars/car_blue.obj", "models/cars/car_lights.obj", 4.35f, false, 3, true },
    { "models/cars/car_white.obj", "models/cars/car_lights.obj", 4.35f, false, 3, true },
    { "models/cars/car_yellow.obj", "models/cars/car_lights.obj", 4.35f, false, 3, true },
    { "models/vehicles/vaz2101/vaz2101.obj", "models/vehicles/vaz2101/vaz2101_lights.obj", 4.07f, true, 8, true },
    { "models/vehicles/vaz2103/vaz2103.obj", "models/vehicles/vaz2103/vaz2103_lights.obj", 4.12f, true, 6, true },
    { "models/vehicles/vaz2104/vaz2104.obj", "models/vehicles/vaz2104/vaz2104_lights.obj", 4.12f, true, 6, true },
    { "models/vehicles/vaz2105/vaz2105.obj", "models/vehicles/vaz2105/vaz2105_lights.obj", 4.13f, true, 8, true },
    { "models/vehicles/vaz2106/vaz2106.obj", "models/vehicles/vaz2106/vaz2106_lights.obj", 4.17f, true, 8, true },
    { "models/vehicles/vaz2107/vaz2107.obj", "models/vehicles/vaz2107/vaz2107_lights.obj", 4.15f, true, 8, true },
    { "models/vehicles/vaz2107_taxi/vaz2107_taxi.obj", "models/vehicles/vaz2107_taxi/vaz2107_taxi_lights.obj", 4.15f, false, 3, true },
    { "models/vehicles/moskvich2141/moskvich2141.obj", "models/vehicles/moskvich2141/moskvich2141_lights.obj", 4.35f, true, 7, true },
    { "models/vehicles/vis2345/vis2345.obj", "models/vehicles/vis2345/vis2345_lights.obj", 4.4f, true, 3, true },
    { "models/vehicles/gaz52/gaz52.obj", "models/vehicles/gaz52/gaz52_lights.obj", 6.4f, false, 3, false },
    { "models/vehicles/ural4320/ural4320.obj", "models/vehicles/ural4320/ural4320_lights.obj", 7.37f, false, 2, false },
    { "models/vehicles/laz699/laz699.obj", "models/vehicles/laz699/laz699_lights.obj", 10.2f, false, 3, false },
    { "models/vehicles/laz699/laz699.obj", "models/vehicles/laz699/laz699_lights.obj", 10.2f, false, 0, false },
};
gps::Model3D vehicleModels[VEHICLE_TYPES];
gps::Model3D vehicleLights[VEHICLE_TYPES];

// the usual car colors of the '70s-'80s (sRGB)
glm::vec3 vehiclePaint(unsigned int seed) {
    static const unsigned char colors[][3] = {
        { 235, 235, 228 }, { 214, 196, 150 }, { 160, 30, 25 }, { 100, 20, 30 }, { 30, 45, 90 }, { 110, 160, 200 },
        { 50, 110, 70 }, { 110, 115, 60 }, { 210, 160, 40 }, { 215, 100, 30 }, { 120, 140, 150 }, { 110, 70, 45 },
        { 25, 25, 28 } };
    const unsigned char* c = colors[(seed * 2654435761u >> 16) % (sizeof(colors) / sizeof(colors[0]))];
    return glm::pow(glm::vec3(c[0], c[1], c[2]) / 255.0f, glm::vec3(2.2f));
}
gps::Model3D motherland, romanita, powerPlant, duga, pripyatBlocks;
gps::Model3D motherlandLod, powerPlantLod, dugaLod, pripyatBlocksLod;
gps::Model3D ferrisSupport, ferrisWheel, ferrisGondola;
gps::Model3D trees;
gps::Model3D yardTrees;
std::vector<gps::BoundingBox> yardTreeBounds;
const char* TREE_SPECIES[] = { "fir", "pine", "noble", "dead", "dead2", "linden", "birch", "poplar" };
gps::Model3D treeModels[TREE_SPECIES_COUNT];
std::vector<NearTree> nearTrees;
gps::Model3D detailObjects, detailDecals;
std::vector<gps::BoundingBox> detailObjectBounds, detailDecalBounds;

float restaurantAngle = 0.0f;
const float RESTAURANT_SPEED = 6.0f;
const float FERRIS_SPEED = 4.0f;   // degrees per second
float ferrisAngle = 0.0f;

Placement satuMarePlace{ { 0.0f, 0.0f, 60.0f }, 0.0f };
Placement genexPlace{ { -420.0f, 0.0f, 196.0f }, 0.0f };
Placement panoramaPlace{ { -100.0f, 70.0f, -520.0f }, 0.0f };
Placement motherlandPlace{ { 450.0f, 35.0f, -150.0f }, -90.0f };
Placement romanitaPlace{ { 200.0f, 0.0f, 280.0f }, 0.0f };
Placement powerPlantPlace{ { -780.0f, 0.0f, 70.0f }, 0.0f };
Placement dugaPlace{ { -700.0f, 0.0f, -330.0f }, 0.0f };
Placement pripyatPlace{ { -780.0f, 0.0f, 250.0f }, 0.0f };
Placement ferrisPlace{ { -640.0f, 0.0f, 320.0f }, 0.0f };
Placement telefoanePlace{ { -170.0f, 0.0f, 140.0f }, 0.0f };
glm::vec3 telefoanePos = telefoanePlace.pos;
float telefoaneAngle = 0.0f;
float telefoaneScale = 1.0f;

// street lamps and parked cars of the town
bool loadCityProps(const char* path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "Could not open " << path << std::endl;
        return false;
    }
    std::string kind;
    while (in >> kind) {
        if (kind[0] == '#') { std::getline(in, kind); continue; }
        int car = -1;
        bool wreck = kind == "wreck";
        if (kind == "car" || wreck) in >> car;
        float x, y, z, yaw;
        in >> x >> y >> z >> yaw;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(x, y - (wreck ? 0.08f : 0.0f), z));
        m = glm::rotate(m, glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
        unsigned int seed = (unsigned int)(fabs(x) * 7.0f) * 73856093u ^ (unsigned int)(fabs(z) * 7.0f) * 19349663u;
        glm::vec3 paint = vehiclePaint(seed);
        if (wreck) {
            car = std::min(std::max(car, 0), VEHICLE_TYPES - 2);
            m = glm::rotate(m, glm::radians(3.0f), glm::normalize(glm::vec3(1.0f, 0.0f, 0.4f)));
            paint = glm::mix(paint * 0.5f, glm::vec3(0.33f, 0.2f, 0.12f), 0.7f);
        } else if (car >= 0) {
            std::vector<int> parking;
            for (int i = 0; i < VEHICLE_TYPES; i++) if (VEHICLES[i].parks) parking.push_back(i);
            car = parking[(seed >> 3) % parking.size()];
        }
        cityProps_.push_back({ car, m, paint });
    }
    return true;
}

std::vector<LeafyTree> leafyTrees;

static gps::BoundingBox treeBox(int species) {   // once per species
    static gps::BoundingBox boxes[TREE_SPECIES_COUNT];
    static bool known[TREE_SPECIES_COUNT] = {};
    if (!known[species]) {
        gps::BoundingBox box{ glm::vec3(1e9f), glm::vec3(-1e9f) };
        for (const gps::BoundingBox& b : treeModels[species].GetMeshBounds()) {
            if (b.min.x > b.max.x) continue;
            box.min = glm::min(box.min, b.min);
            box.max = glm::max(box.max, b.max);
        }
        boxes[species] = box;
        known[species] = true;
    }
    return boxes[species];
}

// one line per tree
static bool loadNearTrees(const char* path, bool forest) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "Could not open " << path << std::endl;
        return false;
    }
    std::string name;
    std::vector<std::pair<const gps::Model3D*, glm::mat4>> leafy;
    while (in >> name) {
        if (name[0] == '#') { std::getline(in, name); continue; }
        float x, y, z, yaw, scale;
        in >> x >> y >> z >> yaw >> scale;
        for (int i = 0; i < TREE_SPECIES_COUNT; i++) {
            if (name == TREE_SPECIES[i]) {
                glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z));
                m = glm::rotate(m, glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
                m = glm::scale(m, glm::vec3(scale));
                if (i >= FIRST_LEAFY_TREE) {
                    leafy.push_back({ &treeModels[i], m });
                    gps::BoundingBox box = treeBox(i);
                    float height = (box.max.y - box.min.y) * scale;
                    float radius = 0.5f * glm::max(box.max.x - box.min.x, box.max.z - box.min.z) * scale;
                    leafyTrees.push_back({ glm::vec3(x, y + box.min.y * scale + 0.65f * height, z), radius, y });
                }
                else nearTrees.push_back({ i, m, forest });
            }
        }
    }
    if (!leafy.empty()) {
        yardTrees.BuildMerged(leafy, 150.0f);
        yardTreeBounds = yardTrees.GetMeshBounds();
    }
    return true;
}

glm::mat4 placed(const Placement& p) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), p.pos);
    return glm::rotate(m, glm::radians(p.yaw), glm::vec3(0.0f, 1.0f, 0.0f));
}

// a placement of layout.txt by its name (nullptr: not one of them)
static Placement* placementNamed(const std::string& name) {
    std::pair<const char*, Placement*> places[] = {
        { "satu_mare", &satuMarePlace }, { "genex", &genexPlace }, { "panorama", &panoramaPlace },
        { "motherland", &motherlandPlace }, { "romanita", &romanitaPlace }, { "power_plant", &powerPlantPlace },
        { "duga", &dugaPlace }, { "pripyat", &pripyatPlace }, { "ferris_wheel", &ferrisPlace },
        { "telefoane", &telefoanePlace } };
    for (auto& p : places) if (name == p.first) return p.second;
    return nullptr;
}

const char* FLAG_NAMES[FLAG_KINDS] = { "ussr", "mssr" };
gps::Model3D flagModels[FLAG_KINDS], flagpole;
std::vector<Flag> flags;

void loadFlags(const char* path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "Could not open " << path << ": no flags" << std::endl;
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string word, name, on;
        Flag f;
        int pole = 0;
        if (!(ls >> word) || word != "flag") continue;
        if (!(ls >> name >> on >> f.top.x >> f.top.y >> f.top.z >> pole)) continue;
        f.kind = -1;
        for (int k = 0; k < FLAG_KINDS; k++) if (name == FLAG_NAMES[k]) f.kind = k;
        if (f.kind < 0) continue;
        f.on = on;
        f.pole = pole != 0;
        f.angle = -windDirection;
        flags.push_back(f);
    }
}

static glm::vec3 flagTop(const Flag& f) {
    Placement* p = placementNamed(f.on);
    glm::mat4 base = p ? placed(*p) : glm::mat4(1.0f);
    return glm::vec3(base * glm::vec4(f.top, 1.0f));
}

glm::mat4 flagMatrix(const Flag& f) {
    return glm::rotate(glm::translate(glm::mat4(1.0f), flagTop(f)), glm::radians(f.angle), glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 flagpoleMatrix(const Flag& f) {
    return glm::translate(glm::mat4(1.0f), flagTop(f) - glm::vec3(0.0f, FLAG_POLE_TOP, 0.0f));
}

// the flags turn slowly round their poles, after the wind (and swing a little around it)
static void updateFlags() {
    float t = (float)glfwGetTime();
    for (size_t i = 0; i < flags.size(); i++) {
        float target = -windDirection + 12.0f * sin(t * 0.37f + 1.7f * (float)i);
        float diff = fmod(target - flags[i].angle + 540.0f, 360.0f) - 180.0f;   // the short way round
        flags[i].angle += diff * (1.0f - exp(-1.5f * deltaTime));
    }
}

void loadLayout(const char* path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "Could not open " << path << ", the default layout is used" << std::endl;
        return;
    }
    std::vector<glm::vec3> lamps;
    std::vector<SpotLight> spots;
    std::string name;
    while (in >> name) {
        if (name[0] == '#') { std::getline(in, name); continue; }
        glm::vec3 p;
        in >> p.x >> p.y >> p.z;
        if (name == "lamp") {
            lamps.push_back(p);
        } else if (name == "floodlight") {
            glm::vec3 target;
            in >> target.x >> target.y >> target.z;
            spots.push_back({ p, target });
        } else {
            float yaw;
            in >> yaw;
            Placement* place = placementNamed(name);
            if (place) *place = { p, yaw };
            else std::cerr << path << ": unknown object " << name << std::endl;
        }
    }
    if (!lamps.empty()) LAMP_POSITIONS = lamps;
    if (!spots.empty()) SPOT_LIGHTS = spots;
    resetTelefoane();
}

const float LOADING_MODELS = 0.85f;

static long fileSize(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    return f ? (long)f.tellg() : 0;
}

void initModels() {
    loadLayout("models/layout.txt");
    std::vector<std::pair<gps::Model3D*, std::string>> jobs = {
        { &terrain, "models/terrain/terrain.obj" }, { &water, "models/terrain/water.obj" },
        { &satuMare, "models/satu_mare/satu_mare.obj" }, { &genex, "models/genex/genex.obj" },
        { &genexRestaurant, "models/genex/genex_restaurant.obj" }, { &genexLights, "models/genex/genex_lights.obj" },
        { &romanitaLights, "models/romanita/romanita_lights.obj" },
        { &telefoaneLights, "models/telefoane/telefoane_lights.obj" },
        { &satuMareLights, "models/satu_mare/satu_mare_lights.obj" }, { &panorama, "models/panorama/panorama.obj" },
        { &telefoane, "models/telefoane/telefoane.obj" }, { &lampPost, "models/lamp_post/lamp_post.obj" },
        { &lampBulb, "models/lamp_post/lamp_bulb.obj" }, { &floodlight, "models/floodlight/floodlight.obj" },
        { &floodlightLens, "models/floodlight/floodlight_lens.obj" },
        { &trafficLight, "models/traffic_light/traffic_light.obj" }, { &trafficLamp, "models/traffic_light/traffic_lamp.obj" },
        { &motherland, "models/motherland/motherland.obj" }, { &romanita, "models/romanita/romanita.obj" },
        { &powerPlant, "models/power_plant/power_plant.obj" }, { &duga, "models/duga/duga.obj" },
        { &pripyatBlocks, "models/pripyat/pripyat_blocks.obj" },
        { &motherlandLod, "models/motherland/motherland_lod.obj" },
        { &powerPlantLod, "models/power_plant/power_plant_lod.obj" }, { &dugaLod, "models/duga/duga_lod.obj" },
        { &pripyatBlocksLod, "models/pripyat/pripyat_blocks_lod.obj" },
        { &ferrisSupport, "models/ferris_wheel/ferris_support.obj" },
        { &ferrisWheel, "models/ferris_wheel/ferris_wheel.obj" },
        { &ferrisGondola, "models/ferris_wheel/ferris_gondola.obj" }, { &trees, "models/trees/trees.obj" },
        { &cityNorth, "models/city/city_north.obj" }, { &citySouth, "models/city/city_south.obj" },
        { &cityProps, "models/city/city_props.obj" }, { &cityLights, "models/city/city_lights.obj" },
        { &detailObjects, "models/details/objects.obj" }, { &detailDecals, "models/details/decals.obj" },
        { &flagpole, "models/flags/flagpole.obj" },
        { &trolleyWires, "models/trolleybus/wires.obj" }, { &trolleyPoles, "models/trolleybus/trolley_poles.obj" },
        { &pedestrianThigh, "models/pedestrians/thigh.obj" }, { &pedestrianShin, "models/pedestrians/shin.obj" },
        { &pedestrianArm, "models/pedestrians/arm.obj" },
    };
    for (int i = 0; i < PEDESTRIAN_KINDS; i++) {
        jobs.push_back({ &pedestrianBodies[i], std::string("models/pedestrians/body_") + PEDESTRIAN_KIND_NAMES[i] + ".obj" });
    }
    for (int i = 0; i < FLAG_KINDS; i++) {
        jobs.push_back({ &flagModels[i], std::string("models/flags/flag_") + FLAG_NAMES[i] + ".obj" });
    }
    for (int i = 0; i < VEHICLE_TYPES; i++) {
        jobs.push_back({ &vehicleModels[i], VEHICLES[i].model });
        jobs.push_back({ &vehicleLights[i], VEHICLES[i].lights });
    }
    for (int i = 0; i < TREE_SPECIES_COUNT; i++) {
        jobs.push_back({ &treeModels[i], std::string("models/trees/tree_") + TREE_SPECIES[i] + ".obj" });
    }
    double total = 0.0, done = 0.0;
    for (auto& job : jobs) total += (double)fileSize(job.second) + 1e5;
    for (auto& job : jobs) {
        showLoading(LOADING_MODELS * (float)(done / total), job.second.c_str());
        job.first->LoadModel(job.second);
        done += (double)fileSize(job.second) + 1e5;
    }
    loadNearTrees("models/trees/trees_near.txt", false);
    loadNearTrees("models/trees/trees_forest.txt", true);
    loadCityProps("models/city/props.txt");
    loadFlags("models/flags/flags.txt");
    loadWalks("models/pedestrians/walks.txt");
    initPedestrians();
    detailObjectBounds = detailObjects.GetMeshBounds();

    detailDecalBounds = detailDecals.GetMeshBounds();
}

void updateAnimations() {
    updateFlags();
    restaurantAngle = fmod(restaurantAngle + RESTAURANT_SPEED * deltaTime, 360.0f);
    ferrisAngle = fmod(ferrisAngle + FERRIS_SPEED * deltaTime, 360.0f);
}

void resetTelefoane() {
    telefoanePos = telefoanePlace.pos;
    telefoaneAngle = telefoanePlace.yaw;
    telefoaneScale = 1.0f;
}

glm::mat4 satuMareMatrix() { return placed(satuMarePlace); }
glm::mat4 genexMatrix() { return placed(genexPlace); }
glm::mat4 panoramaMatrix() { return placed(panoramaPlace); }

// rotate around its own axis, then move it on top of the tower (T * R)
glm::mat4 restaurantMatrix() {
    glm::mat4 m = glm::translate(placed(genexPlace), RESTAURANT_OFFSET);
    return glm::rotate(m, glm::radians(restaurantAngle), glm::vec3(0.0f, 1.0f, 0.0f));
}

// the wheel turns around its horizontal axle
glm::mat4 ferrisWheelMatrix() {
    glm::mat4 m = glm::translate(placed(ferrisPlace), glm::vec3(0.0f, FERRIS_HUB_HEIGHT, 0.0f));
    return glm::rotate(m, glm::radians(ferrisAngle), glm::vec3(0.0f, 0.0f, 1.0f));
}

glm::mat4 ferrisGondolaMatrix(int i) {
    float angle = glm::radians(ferrisAngle) + glm::two_pi<float>() * i / FERRIS_GONDOLAS;
    glm::vec3 offset = glm::vec3(0.0f, FERRIS_HUB_HEIGHT, 0.0f) + FERRIS_RADIUS * glm::vec3(cos(angle), sin(angle), 0.0f);
    return glm::translate(placed(ferrisPlace), offset);
}

// T * R * S: scale and rotate around its base, then move it into place
glm::mat4 telefoaneMatrix() {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), telefoanePos);
    m = glm::rotate(m, glm::radians(telefoaneAngle), glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::scale(m, glm::vec3(telefoaneScale));
}
