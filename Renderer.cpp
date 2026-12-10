#include "Renderer.hpp"
#include <unordered_map>
#include "Scene.hpp"
#include "Profiler.hpp"
#include "Traffic.hpp"
#include "Lighting.hpp"
#include "Weather.hpp"
#include "Grass.hpp"
#include "Smoke.hpp"
#include "Birds.hpp"
#include "PostProcess.hpp"
#include "Collision.hpp"

#include <algorithm>
#include <cfloat>
#include <map>

int viewMode = VIEW_SOLID;
bool flatShading = false;

const int MSAA_SAMPLES = 4;
bool antialiasingEnabled = true;

int graphicsQuality = QUALITY_HIGH;
float drawDistanceScale = 1.0f;

// what each preset changes
void applyGraphicsQuality() {
    bool high = graphicsQuality == QUALITY_HIGH, low = graphicsQuality == QUALITY_LOW;
    bool msaa = !low;
    ssaoEnabled = high;
    lightBeamsEnabled = high;
    volumetricCloudsEnabled = high;
    godRaysEnabled = !low;
    bloomEnabled = !low;
    reflectionsEnabled = !low;
    flowersEnabled = !low;
    grassGrid = high ? GRASS_GRID : (low ? 256 : 448);
    tuftGrid = high ? TUFT_GRID : (low ? 200 : 400);
    drawDistanceScale = high ? 1.0f : (low ? 0.5f : 0.75f);
    if (msaa != antialiasingEnabled) {
        antialiasingEnabled = msaa;
        createSceneFramebuffers(sceneWidth, sceneHeight);
    }
}
// antialiasing: the scene is drawn into our own multisampled framebuffer, then resolved into a texture
GLuint msaaFBO = 0, msaaColorRBO = 0, msaaDepthRBO = 0;
GLuint resolveFBO = 0, resolveTexture = 0;
GLuint resolveDepthTexture = 0;
int sceneWidth = 0, sceneHeight = 0;
gps::Shader screenShader;
GLuint screenVAO = 0;

void initOpenGLState() {
    glClearColor(0.7f, 0.7f, 0.7f, 1.0f);
    glViewport(0, 0, myWindow.getWindowDimensions().width, myWindow.getWindowDimensions().height);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glPointSize(2.0f);
}

void initShaders() {
    screenShader.loadShader(
        "shaders/screen.vert",
        "shaders/screen.frag");

    myBasicShader.loadShader(
        "shaders/basic.vert",
        "shaders/basic.frag");
    rainShader.loadShader(
        "shaders/rain.vert",
        "shaders/rain.frag");
    depthMapShader.loadShader(
        "shaders/shadow.vert",
        "shaders/shadow.frag");
}

void applyViewMode() {
    GLenum mode = GL_FILL;
    if (viewMode == VIEW_WIREFRAME) mode = GL_LINE;
    if (viewMode == VIEW_POINTS) mode = GL_POINT;
    glPolygonMode(GL_FRONT_AND_BACK, mode);
}

void applyShadingMode() {
    myBasicShader.useShaderProgram();
    myBasicShader.setInt("flatShading", flatShading);
}

void deleteSceneFramebuffers() {
    if (msaaFBO) glDeleteFramebuffers(1, &msaaFBO);
    if (msaaColorRBO) glDeleteRenderbuffers(1, &msaaColorRBO);
    if (msaaDepthRBO) glDeleteRenderbuffers(1, &msaaDepthRBO);
    msaaFBO = msaaColorRBO = msaaDepthRBO = 0;
    deleteTarget(resolveFBO, resolveTexture);
    if (resolveDepthTexture) glDeleteTextures(1, &resolveDepthTexture);
    resolveDepthTexture = 0;
    deletePostProcessBuffers();
    deleteReflectionBuffers();
}

// (re)creates the framebuffers at the window size
void createSceneFramebuffers(int width, int height) {
    deleteSceneFramebuffers();
    sceneWidth = width;
    sceneHeight = height;

    GLint maxSamples = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    int samples = antialiasingEnabled ? glm::min(MSAA_SAMPLES, (int)maxSamples) : 0;

    glGenRenderbuffers(1, &msaaColorRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, msaaColorRBO);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA16F, width, height);
    glGenRenderbuffers(1, &msaaDepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, msaaDepthRBO);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glGenFramebuffers(1, &msaaFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, msaaFBO);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msaaColorRBO);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msaaDepthRBO);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "The multisampled framebuffer is incomplete" << std::endl;
    }

    createTarget(resolveFBO, resolveTexture, width, height, GL_RGBA16F);

    glGenTextures(1, &resolveDepthTexture);
    glBindTexture(GL_TEXTURE_2D, resolveDepthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, resolveFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, resolveDepthTexture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "The resolve framebuffer is incomplete" << std::endl;
    }

    createPostProcessBuffers(width, height);
    createReflectionBuffers(width, height);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

std::map<const gps::Model3D*, gps::BoundingBox> modelBoxes;

const gps::BoundingBox& modelBox(gps::Model3D& object) {
    auto it = modelBoxes.find(&object);
    if (it != modelBoxes.end()) return it->second;
    gps::BoundingBox box{ glm::vec3(FLT_MAX), glm::vec3(-FLT_MAX) };
    for (const gps::BoundingBox& b : object.GetMeshBounds()) {
        box.min = glm::min(box.min, b.min);
        box.max = glm::max(box.max, b.max);
    }
    return modelBoxes[&object] = box;
}

enum : unsigned { OUT_LEFT = 1, OUT_RIGHT = 2, OUT_BOTTOM = 4, OUT_TOP = 8, OUT_NEAR = 16, OUT_FAR = 32 };

// Cohen-Sutherland region code (course 05), in 3D: one bit per plane of the view volume
unsigned outCode(const glm::vec4& c) {
    unsigned code = 0;
    if (c.x < -c.w) code |= OUT_LEFT;
    if (c.x > c.w)  code |= OUT_RIGHT;
    if (c.y < -c.w) code |= OUT_BOTTOM;
    if (c.y > c.w)  code |= OUT_TOP;
    if (c.z < -c.w) code |= OUT_NEAR;
    if (c.z > c.w)  code |= OUT_FAR;
    return code;
}

// frustum culling with "trivial reject"
bool boxVisible(const gps::BoundingBox& box, const glm::mat4& clipMatrix) {
    unsigned common = OUT_LEFT | OUT_RIGHT | OUT_BOTTOM | OUT_TOP | OUT_NEAR | OUT_FAR;
    for (int i = 0; i < 8; i++) {
        glm::vec3 p((i & 1) ? box.max.x : box.min.x, (i & 2) ? box.max.y : box.min.y, (i & 4) ? box.max.z : box.min.z);
        common &= outCode(clipMatrix * glm::vec4(p, 1.0f));
        if (common == 0) return true;   // no plane in common: (possibly) visible
    }
    return false;
}

// distance from the camera to the nearest point of the object's box (world space)
float boxDistance(const gps::BoundingBox& box, const glm::mat4& objectModel, const glm::vec3& cameraPos) {
    glm::vec3 lo(FLT_MAX), hi(-FLT_MAX);
    for (int i = 0; i < 8; i++) {
        glm::vec3 p((i & 1) ? box.max.x : box.min.x, (i & 2) ? box.max.y : box.min.y, (i & 4) ? box.max.z : box.min.z);
        glm::vec3 w = glm::vec3(objectModel * glm::vec4(p, 1.0f));
        lo = glm::min(lo, w);
        hi = glm::max(hi, w);
    }
    return glm::distance(cameraPos, glm::clamp(cameraPos, lo, hi));
}

// wind in the trees (windSway() in basic.vert / shadow.vert)
const float TREE_LEAN = 0.004f;

float frameTime = 0.0f;

static std::unordered_map<unsigned long long, glm::vec4> sentUniforms;
static bool changed(GLuint program, GLint loc, const glm::vec4& v) {
    if (loc < 0) return false;
    unsigned long long key = ((unsigned long long)program << 32) | (unsigned int)loc;
    auto found = sentUniforms.find(key);
    if (found != sentUniforms.end() && found->second == v) return false;
    sentUniforms[key] = v;
    return true;
}
static void uniform1f(GLuint program, GLint loc, float v) { if (changed(program, loc, glm::vec4(v, 0, 0, 0))) glUniform1f(loc, v); }
static void uniform1i(GLuint program, GLint loc, int v) { if (changed(program, loc, glm::vec4((float)v, 0, 0, 0))) glUniform1i(loc, v); }
static void uniform2f(GLuint program, GLint loc, const glm::vec2& v) {
    if (changed(program, loc, glm::vec4(v, 0, 0))) glUniform2fv(loc, 1, glm::value_ptr(v));
}
static void uniform3f(GLuint program, GLint loc, const glm::vec3& v) {
    if (changed(program, loc, glm::vec4(v, 0))) glUniform3fv(loc, 1, glm::value_ptr(v));
}

void setWindSway(gps::Shader& shader, gps::Model3D& object, const glm::mat4& objectModel) {
    GLuint program = shader.shaderProgram;
    bool flag = &object >= &flagModels[0] && &object < &flagModels[0] + FLAG_KINDS;
    uniform1f(program, gps::Shader::location(program, "flagWave"), flag ? windSpeed + 0.3f : 0.0f);
    if (flag) {
        uniform1f(program, gps::Shader::location(program, "flagLength"), modelBox(object).max.x);
        uniform1f(program, gps::Shader::location(program, "time"), frameTime);
    }
    bool tree = &object >= &treeModels[0] && &object < &treeModels[0] + TREE_SPECIES_COUNT;
    bool merged = &object == &yardTrees;   // each vertex carries its tree's base and height (BuildMerged)
    float height = tree ? modelBox(object).max.y : 0.0f;
    uniform1f(program, gps::Shader::location(program, "swayHeight"), height);
    uniform1i(program, gps::Shader::location(program, "swayPerVertex"), merged ? 1 : 0);
    if (!tree && !merged) return;
    glm::vec2 wind = windDirectionVector();
    glm::vec3 windWorld(wind.x, 0.0f, wind.y);
    if (merged) {
        shader.setVec3("treeWind", windWorld * (windSpeed * TREE_LEAN));
        uniform1f(program, gps::Shader::location(program, "time"), frameTime);
        return;
    }
    glm::vec3 windModel = glm::normalize(glm::inverse(glm::mat3(objectModel)) * windWorld);
    shader.setVec3("swayWind", windModel * (windSpeed * TREE_LEAN * height));
    glm::vec3 pos = glm::vec3(objectModel[3]);
    float phase = glm::fract(sin(pos.x * 12.9898f + pos.z * 78.233f) * 43758.5453f) * glm::two_pi<float>();
    shader.setFloat("swayPhase", phase);
    uniform1f(program, gps::Shader::location(program, "time"), frameTime);
}

// one object: culling, its uniforms, then its meshes
void renderObject(gps::Model3D& object, const glm::mat4& objectModel, gps::Shader& shader,
    const glm::vec3& emissive = glm::vec3(0.0f), const std::vector<bool>* meshes = nullptr,
    const glm::vec3& paint = glm::vec3(1.0f), const glm::vec2& fade = glm::vec2(0.0f), float dither = 1.0f,
    bool invert = false) {
    glm::mat4 clipMatrix = depthPass ? depthPassMatrix : projection * view;
    if (!boxVisible(modelBox(object), clipMatrix * objectModel)) return;
    if (depthPass) {
        gps::Shader& passShader = grassMaskPass ? grassMaskShader : depthMapShader;
        passShader.useShaderProgram();
        passShader.setMat4("model", objectModel);
        if (!grassMaskPass) {
            GLuint program = passShader.shaderProgram;
            uniform2f(program, gps::Shader::location(program, "fadeRange"), spotShadowPass ? glm::vec2(0.0f) : fade);
            static glm::mat4 lastView(0.0f);
            static glm::vec3 cameraPos(0.0f);
            if (view != lastView) { lastView = view; cameraPos = cameraPosition(); }
            uniform3f(program, gps::Shader::location(program, "fadeCenter"), cameraPos);
        }
        setWindSway(passShader, object, objectModel);
        if (meshes) object.DrawMeshes(passShader, *meshes); else object.Draw(passShader);
        return;
    }
    shader.useShaderProgram();
    GLuint program = shader.shaderProgram;
    static GLint windowLightsLoc = gps::Shader::location(program, "windowLights");
    static GLint hourLoc = gps::Shader::location(program, "hour");
    static GLint emissiveLoc = gps::Shader::location(program, "emissiveColor");
    static GLint paintLoc = gps::Shader::location(program, "paintColor");
    static GLint fadeLoc = gps::Shader::location(program, "fadeRange");
    static GLint ditherLoc = gps::Shader::location(program, "ditherKeep");
    static GLint invertLoc = gps::Shader::location(program, "ditherInvert");
    static GLint surfaceModeLoc = gps::Shader::location(program, "surfaceMode");
    static GLint timeLoc = gps::Shader::location(program, "time");
    bool windows = &object == &cityLights || &object == &genexLights || &object == &romanitaLights ||
                   &object == &telefoaneLights || &object == &satuMareLights;
    uniform1i(program, windowLightsLoc, windows);
    uniform1f(program, hourLoc, timeOfDay);
    uniform3f(program, emissiveLoc, emissive);
    uniform3f(program, paintLoc, paint);
    uniform2f(program, fadeLoc, fade);
    uniform1f(program, ditherLoc, dither);
    uniform1i(program, invertLoc, invert);
    uniform1i(program, surfaceModeLoc, &object == &terrain ? 1 : (&object == &water ? 2 : 0));
    uniform1f(program, timeLoc, frameTime);
    shader.setMat4("model", objectModel);
    setWindSway(shader, object, objectModel);
    shader.setMat3("normalMatrix", glm::mat3(glm::inverseTranspose(view * objectModel)));
    if (meshes) object.DrawMeshes(shader, *meshes); else object.Draw(shader);
}

void renderScene() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    bindShadowMaps();
    bindSkyTexture();

    renderSceneObjects();
}

// one object to draw in this pass
struct DrawItem {
    gps::Model3D* object;
    glm::mat4 model;
    glm::vec3 emissive;
    float distance;
    glm::vec3 paint;
    glm::vec2 fade = glm::vec2(0.0f);
    float dither = 1.0f;
    bool invert = false;
};

// the town's details: each mesh culled on its own, by distance and by the view volume
void renderDetails(gps::Model3D& model, const std::vector<gps::BoundingBox>& bounds, float maxDistance,
    bool fadeOut = true) {
    glm::mat4 identity(1.0f);
    glm::vec3 cameraPos = cameraPosition();
    glm::mat4 clipMatrix = depthPass ? depthPassMatrix : projection * view;
    static std::vector<bool> visible;
    visible.assign(bounds.size(), false);
    bool any = false;
    for (size_t i = 0; i < bounds.size(); i++) {
        visible[i] = boxDistance(bounds[i], identity, cameraPos) <= maxDistance && boxVisible(bounds[i], clipMatrix);
        any = any || visible[i];
    }
    glm::vec2 fade = fadeOut ? glm::vec2(0.8f * maxDistance, maxDistance) : glm::vec2(0.0f);
    if (any) renderObject(model, identity, myBasicShader, glm::vec3(0.0f), &visible, glm::vec3(1.0f), fade);
}

static std::vector<DrawItem> drawList;
static glm::vec3 passCamera;

static void queue(gps::Model3D& object, const glm::mat4& m, const glm::vec3& emissive = glm::vec3(0.0f),
                  const glm::vec3& paint = glm::vec3(1.0f)) {
    drawList.push_back({ &object, m, emissive, boxDistance(modelBox(object), m, passCamera), paint });
}

static void queueFaded(gps::Model3D& object, const glm::mat4& m, const glm::vec2& fade, const glm::vec3& paint) {
    DrawItem item{ &object, m, glm::vec3(0.0f), boxDistance(modelBox(object), m, passCamera), paint };
    item.fade = fade;
    drawList.push_back(item);
}

// the vehicles: not drawn far away, their shadows only near the camera
static void queueVehicle(int type, const glm::mat4& m, const glm::vec3& paint, bool lit) {
    float distance = boxDistance(modelBox(vehicleModels[type]), m, passCamera);
    float range = (depthPass ? DETAIL_SHADOW_DISTANCE : VEHICLE_DISTANCE) * drawDistanceScale;
    if (distance > range) return;
    DrawItem body{ &vehicleModels[type], m, glm::vec3(0.0f), distance,
                   VEHICLES[type].painted ? paint : glm::vec3(1.0f) };
    body.fade = glm::vec2(0.8f * range, range);
    drawList.push_back(body);
    if (!depthPass) {
        drawList.push_back({ &vehicleLights[type], m, lit ? glm::vec3(1.0f) : glm::vec3(0.0f), distance,
                             glm::vec3(1.0f) });
    }
}

// level of detail: full model near, simplified far, dithered into each other in between
static void queueLod(gps::Model3D& full, gps::Model3D& simple, const glm::mat4& m) {
    if (depthPass) { queue(full, m); return; }
    if (reflectionPass) { queue(simple, m); return; }
    float d = boxDistance(modelBox(full), m, passCamera);
    float L = LOD_DISTANCE * drawDistanceScale, band = 0.15f * L;
    if (d < L - band) { queue(full, m); return; }
    if (d > L + band) { queue(simple, m); return; }
    float t = (d - (L - band)) / (2.0f * band);
    DrawItem a{ &full, m, glm::vec3(0.0f), d, glm::vec3(1.0f) };
    a.dither = 1.0f - t;
    DrawItem b{ &simple, m, glm::vec3(0.0f), d, glm::vec3(1.0f) };
    b.dither = t;
    b.invert = true;
    drawList.push_back(a);
    drawList.push_back(b);
}

// the ground, the water and the trees
static void queueTerrainAndTrees() {
    glm::mat4 identity(1.0f);
    queue(terrain, identity);
    if (!depthPass && !reflectionPass) {
        queue(water, identity);
    }
    // the forest: 3D firs and pines near the camera, the billboards of trees.obj farther away; the billboards
    // fade in (reversed range) exactly where the 3D trees fade out, pixel for pixel
    float forestRange = (depthPass ? FOREST_SHADOW_DISTANCE : reflectionPass ? REFLECTION_TREE_DISTANCE : FOREST_DISTANCE)
                        * drawDistanceScale;
    if (grassMaskPass) queue(trees, identity);
    else if (!spotShadowPass) queueFaded(trees, identity, glm::vec2(forestRange, 0.8f * forestRange), glm::vec3(1.0f));
    float treeRange = (depthPass ? TREE_SHADOW_DISTANCE : TREE_DISTANCE) * drawDistanceScale;
    if (!grassMaskPass) renderDetails(yardTrees, yardTreeBounds, reflectionPass ? REFLECTION_TREE_DISTANCE : treeRange, !reflectionPass);
    for (const NearTree& tree : nearTrees) {
        float range = tree.forest ? forestRange : treeRange;
        float distance = glm::distance(passCamera, glm::vec3(tree.model[3]));
        if (distance > range) continue;
        queueFaded(treeModels[tree.species], tree.model, glm::vec2(0.8f * range, range), glm::vec3(1.0f));
    }
}

// the landmarks, their lit windows at night and the flags
static void queueLandmarks() {
    glm::mat4 identity(1.0f);
    queue(satuMare, satuMareMatrix());
    queue(genex, genexMatrix());
    queue(genexRestaurant, restaurantMatrix());
    if (windowsLit) {
        queue(genexLights, genexMatrix(), glm::vec3(1.0f));
        queue(romanitaLights, placed(romanitaPlace), glm::vec3(1.0f));
        queue(telefoaneLights, telefoaneMatrix(), glm::vec3(1.0f));
        queue(satuMareLights, satuMareMatrix(), glm::vec3(1.0f));
        queue(cityLights, identity, glm::vec3(1.0f));
    }
    queue(panorama, panoramaMatrix());
    queue(telefoane, telefoaneMatrix());
    queueLod(motherland, motherlandLod, placed(motherlandPlace));
    queue(romanita, placed(romanitaPlace));
    queueLod(powerPlant, powerPlantLod, placed(powerPlantPlace));
    queueLod(duga, dugaLod, placed(dugaPlace));
    queueLod(pripyatBlocks, pripyatBlocksLod, placed(pripyatPlace));
    queue(ferrisSupport, placed(ferrisPlace));
    for (const Flag& f : flags) {
        queue(flagModels[f.kind], flagMatrix(f));
        if (f.pole) queue(flagpole, flagpoleMatrix(f));
    }
}

// the town: blocks, props, parked cars, the ferris wheel, street lamps, floodlights
static void queueTown() {
    glm::mat4 identity(1.0f);
    queue(cityNorth, identity);
    queue(citySouth, identity);
    queue(cityProps, identity);
    for (const CityProp& prop : cityProps_) {
        if (prop.car < 0) {
            queue(lampPost, prop.model);
            queue(lampBulb, prop.model, nightMode ? LAMP_GLOW : glm::vec3(0.0f));
        } else {
            queueVehicle(prop.car, prop.model, prop.paint, false);
        }
    }
    queue(ferrisWheel, ferrisWheelMatrix());
    for (int i = 0; i < FERRIS_GONDOLAS; i++) {
        queue(ferrisGondola, ferrisGondolaMatrix(i));
    }

    glm::vec3 bulbGlow = nightMode ? LAMP_GLOW : glm::vec3(0.0f);
    for (const glm::vec3& base : LAMP_POSITIONS) {
        glm::mat4 lampModel = glm::translate(identity, base);
        queue(lampPost, lampModel);
        queue(lampBulb, lampModel, bulbGlow);
    }
    glm::vec3 lensGlow = floodlightsOn ? LAMP_GLOW : glm::vec3(0.0f);
    for (const SpotLight& spot : SPOT_LIGHTS) {
        if (spotShadowPass) break;
        queue(floodlight, glm::translate(identity, spot.position));
        queue(floodlightLens, glm::translate(identity, spot.position), lensGlow);
    }
}

// the moving cars and the trolleybus wires
static void queueTraffic() {
    if (trafficEnabled) {
        for (const Car& car : cars) {
            glm::mat4 carModel = carMatrix(car);
            queueVehicle(car.model, carModel, car.paint, nightMode);
            if (car.model == TROLLEYBUS) queue(trolleyPoles, carModel);
        }
    }
    queue(trolleyWires, glm::mat4(1.0f));
}

// the pedestrians: in parts, only near the camera
static void queuePedestrians() {
    if (!pedestriansEnabled) return;
    float range = (depthPass ? PEDESTRIAN_SHADOW_DISTANCE : PEDESTRIAN_DISTANCE) * drawDistanceScale;
    for (const Pedestrian& p : pedestrians) {
        const Walk& w = walks[p.walk];
        if (glm::distance(passCamera, w.points[0]) > range + w.length) continue;
        PedestrianPose pose = pedestrianPose(p);
        if (glm::distance(passCamera, glm::vec3(pose.body[3])) > range) continue;
        glm::vec2 fade(0.75f * range, range);
        queueFaded(pedestrianBodies[p.kind], pose.body, fade, p.coat);
        for (int k = 0; k < 2; k++) {
            queueFaded(pedestrianThigh, pose.thighs[k], fade, p.trousers);
            queueFaded(pedestrianShin, pose.shins[k], fade, p.trousers);
            queueFaded(pedestrianArm, pose.arms[k], fade, p.coat);
        }
    }
}

// all the objects of the scene, for every pass (shadow maps, reflection, the camera)
void renderSceneObjects() {
    drawList.clear();
    passCamera = cameraPosition();
    queueTerrainAndTrees();
    queueLandmarks();
    queueTown();
    queueTraffic();
    queuePedestrians();

    if (!depthPass) {
        // near to far: hidden fragments fail the depth test before the lighting shader runs (course 07)
        std::sort(drawList.begin(), drawList.end(),
            [](const DrawItem& a, const DrawItem& b) { return a.distance < b.distance; });
    }
    for (const DrawItem& item : drawList) {
        renderObject(*item.object, item.model, myBasicShader, item.emissive, nullptr, item.paint, item.fade,
                     item.dither, item.invert);
    }

    float range = grassMaskPass ? FLT_MAX
                : depthPass ? DETAIL_SHADOW_DISTANCE * drawDistanceScale
                : reflectionPass ? REFLECTION_DETAIL_DISTANCE : DETAIL_DISTANCE * drawDistanceScale;
    renderDetails(detailObjects, detailObjectBounds, range, !grassMaskPass && !reflectionPass);
    if (!depthPass && !reflectionPass) {
        renderDetails(detailDecals, detailDecalBounds, DECAL_DISTANCE * drawDistanceScale);
    }
}

// one frame: shadow maps -> water reflection -> scene (MSAA) -> resolve -> post-processing -> screen
// the depth buffer is most precise near the near plane: seen from high up, the roofs, the pitch lines and
// the paths lie a few centimeters above the surfaces under them and flicker (z-fighting) unless the near
// plane moves out with the height of the camera (nothing is that close up there)
static void updateNearPlane() {
    glm::vec3 camera = cameraPosition();
    float height = camera.y - groundHeight(camera.x, camera.z);
    float near = glm::clamp(height * NEAR_PER_HEIGHT, NEAR_PLANE, MAX_NEAR_PLANE);
    if (fabs(near - nearPlane) < 0.05f * nearPlane) return;
    nearPlane = near;
    uploadProjection(sceneWidth, sceneHeight);
}

void renderFrame() {
    frameTime = (float)glfwGetTime();
    updateNearPlane();
    gpuMark(PASS_SHADOWS);
    renderShadowMap();
    renderSpotShadowMaps();
    renderShadowPreview();
    gpuMark(PASS_REFLECTION);
    renderReflection();
    bindReflection();
    gpuMark(PASS_SCENE);
    glBindFramebuffer(GL_FRAMEBUFFER, msaaFBO);
    renderScene();
    gpuMark(PASS_GRASS);
    renderGrass();
    gpuMark(PASS_SKY_EFFECTS);
    renderSkybox();
    renderBirds();
    renderSmoke();
    renderRain();
    gpuMark(PASS_RESOLVE);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFBO);
    glBlitFramebuffer(0, 0, sceneWidth, sceneHeight, 0, 0, sceneWidth, sceneHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);   // resolve: average the samples of each pixel
    glBlitFramebuffer(0, 0, sceneWidth, sceneHeight, 0, 0, sceneWidth, sceneHeight, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    renderPostProcess();
    gpuMark(PASS_TONE_MAP);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    renderScreenQuad();
}

bool reflectionsEnabled = true;
bool reflectionPass = false;
GLuint reflectionFBO = 0, reflectionTexture = 0, reflectionDepthRBO = 0;
int reflectionWidth = 0, reflectionHeight = 0;

void initReflection() {
    myBasicShader.useShaderProgram();
    myBasicShader.setVec4("clipPlane", glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
}

void createReflectionBuffers(int width, int height) {
    reflectionWidth = glm::max(width / 2, 1);
    reflectionHeight = glm::max(height / 2, 1);
    createTarget(reflectionFBO, reflectionTexture, reflectionWidth, reflectionHeight, GL_RGBA16F);
    attachDepthBuffer(reflectionFBO, reflectionDepthRBO, reflectionWidth, reflectionHeight);
}

void deleteReflectionBuffers() {
    deleteTarget(reflectionFBO, reflectionTexture);
    if (reflectionDepthRBO) glDeleteRenderbuffers(1, &reflectionDepthRBO);
    reflectionDepthRBO = 0;
}

void renderReflection() {
    if (!reflectionsEnabled) return;
    // mirror across the water plane: y -> 2 * WATER_LEVEL - y
    glm::mat4 mirror = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, WATER_LEVEL, 0.0f))
        * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, -1.0f, 1.0f))
        * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -WATER_LEVEL, 0.0f));
    glm::mat4 cameraView = view;
    view = cameraView * mirror;
    myBasicShader.useShaderProgram();
    myBasicShader.setMat4("view", view);
    myBasicShader.setVec4("clipPlane", glm::vec4(0.0f, 1.0f, 0.0f, -(WATER_LEVEL - 0.05f)));
    glEnable(GL_CLIP_DISTANCE0);
    glFrontFace(GL_CW);   // a mirror flips the winding of the triangles

    glBindFramebuffer(GL_FRAMEBUFFER, reflectionFBO);
    glViewport(0, 0, reflectionWidth, reflectionHeight);
    reflectionPass = true;
    renderScene();
    renderSkybox();
    reflectionPass = false;

    glFrontFace(GL_CCW);
    glDisable(GL_CLIP_DISTANCE0);
    view = cameraView;
    myBasicShader.useShaderProgram();
    myBasicShader.setMat4("view", view);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

void bindReflection() {
    myBasicShader.useShaderProgram();
    myBasicShader.setInt("reflectionsEnabled", reflectionsEnabled);
    myBasicShader.setVec2("screenSize", glm::vec2((float)sceneWidth, (float)sceneHeight));
    glActiveTexture(GL_TEXTURE0 + REFLECTION_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, reflectionTexture);
    myBasicShader.setInt("reflectionTexture", REFLECTION_TEXTURE_UNIT);
    glActiveTexture(GL_TEXTURE0);
}
