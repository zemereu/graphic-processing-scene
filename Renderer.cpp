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
#include "Fireworks.hpp"
#include "Atmosphere.hpp"
#include "Waves.hpp"
#include "Collision.hpp"

#include <algorithm>
#include <deque>
#include <glm/gtc/type_ptr.hpp>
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
    bool msaa = high;   // Medium and Low: FXAA instead, much cheaper
    fxaaEnabled = !high;
    lensFlareEnabled = !low;
    ssaoEnabled = high;
    lightBeamsEnabled = high;
    volumetricCloudsEnabled = high;
    ssrEnabled = high;
    softShadowsEnabled = high;
    invalidateShadowCache();   // the ranges changed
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

// screen-space reflections read the previous frame: its color (half size) and depth, copied after the resolve
bool ssrEnabled = true;
bool parallaxEnabled = true;
bool specularAAEnabled = true;
bool contactShadowsEnabled = true;
bool translucencyEnabled = true;
bool triplanarEnabled = true;
bool windowRainEnabled = true;
bool causticsEnabled = true;
static GLuint historyColorFBO = 0, historyColorTexture = 0, historyDepthFBO = 0, historyDepthTexture = 0;
static bool historyValid = false;
static glm::mat4 historyViewProj(1.0f);
static float historyNear = NEAR_PLANE;
const int HISTORY_COLOR_TEXTURE_UNIT = 12;   // 10 and 11 are the grass's
const int HISTORY_DEPTH_TEXTURE_UNIT = 13;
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

static void initOcclusionCulling();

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
    initOcclusionCulling();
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
    deleteTarget(historyColorFBO, historyColorTexture);
    if (historyDepthFBO) glDeleteFramebuffers(1, &historyDepthFBO);
    if (historyDepthTexture) glDeleteTextures(1, &historyDepthTexture);
    historyDepthFBO = historyDepthTexture = 0;
    historyValid = false;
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

    createTarget(historyColorFBO, historyColorTexture, glm::max(width / 2, 1), glm::max(height / 2, 1), GL_RGBA16F);
    glGenTextures(1, &historyDepthTexture);
    glBindTexture(GL_TEXTURE_2D, historyDepthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &historyDepthFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, historyDepthFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, historyDepthTexture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "The history depth framebuffer is incomplete" << std::endl;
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
// after the shaders are reloaded: a new program may get the id of a deleted one
void forgetSentUniforms() {
    sentUniforms.clear();
}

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
    shader.setVec3("treeWind", windWorld * (windSpeed * TREE_LEAN));   // merged and instanced trees
    if (merged) {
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
    static GLuint cachedProgram = 0;   // the locations again after the shaders are reloaded (F5)
    static GLint windowLightsLoc = -1;
    static GLint hourLoc = -1;
    static GLint emissiveLoc = -1;
    static GLint paintLoc = -1;
    static GLint fadeLoc = -1;
    static GLint ditherLoc = -1;
    static GLint invertLoc = -1;
    static GLint surfaceModeLoc = -1;
    static GLint timeLoc = -1;
    if (program != cachedProgram) {
        cachedProgram = program;
        windowLightsLoc = gps::Shader::location(program, "windowLights");
        hourLoc = gps::Shader::location(program, "hour");
        emissiveLoc = gps::Shader::location(program, "emissiveColor");
        paintLoc = gps::Shader::location(program, "paintColor");
        fadeLoc = gps::Shader::location(program, "fadeRange");
        ditherLoc = gps::Shader::location(program, "ditherKeep");
        invertLoc = gps::Shader::location(program, "ditherInvert");
        surfaceModeLoc = gps::Shader::location(program, "surfaceMode");
        timeLoc = gps::Shader::location(program, "time");
    }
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
    if (&object == &water && wavesActive()) {   // the lake as tessellated Gerstner waves
        renderWaves(objectModel);
        cachedProgram = 0;   // the uniform locations above are read again next time
        return;
    }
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
    const std::vector<bool>* meshes = nullptr;   // only these meshes (the model culled mesh by mesh)
};

static std::vector<DrawItem> drawList;
static glm::vec3 passCamera;
static bool mainPass = false;   // the camera's own view: not a shadow map, the reflection or the grass map

// ---------------------------------------------------------------------------------------------------------
// performance (the Performance section of the panel; each one can be measured in the profiler)
bool meshCullingEnabled = true;
bool occlusionCullingEnabled = true;
bool shadowCacheEnabled = true;
bool instancingEnabled = true;
bool smallDetailLodEnabled = true;
int shadowContent = SHADOW_ALL;
bool shadowTreesDynamic = true;
bool passCameraOverride = false;
glm::vec3 passCameraPosition(0.0f);
int occludedTiles = 0, testedTiles = 0;

// the cached shadow maps hold what does not move; what moves is drawn on top of the copy every frame
static bool include(bool moves) {
    return shadowContent == SHADOW_ALL || (shadowContent == SHADOW_DYNAMIC) == moves;
}

// the bounds of every mesh of a model (an empty mesh gets an inverted box: never drawn)
static std::map<const gps::Model3D*, std::vector<gps::BoundingBox>> meshBoundsCache;
static const std::vector<gps::BoundingBox>& meshBounds(gps::Model3D& model) {
    auto it = meshBoundsCache.find(&model);
    if (it != meshBoundsCache.end()) return it->second;
    return meshBoundsCache[&model] = model.GetMeshBounds();
}

// occlusion culling: the town in tiles of 60 m. After the camera's pass, the box of each tile in view is
// drawn invisibly against the depth buffer, inside an occlusion query: if no pixel of it passes the depth
// test, everything in the tile is hidden behind what was drawn in front of it and is skipped in the next
// frames. The answers are read a frame or two later, when they are ready, so the CPU never waits for the GPU
const float OCCLUSION_TILE = 60.0f;
struct OcclusionTile {
    gps::BoundingBox box;
    GLuint query = 0;
    bool pending = false;
    bool visible = true;
};
static std::vector<OcclusionTile> tiles;
static std::map<const gps::Model3D*, std::vector<int>> meshTile;   // each mesh's tile, -1 = too big for one
static GLuint boxVAO = 0;
static gps::Shader occlusionShader;

static void initOcclusionCulling() {
    occlusionShader.loadShader("shaders/occlusion.vert", "shaders/occlusion.frag");
    const float corners[] = { 0, 0, 0,  1, 0, 0,  1, 1, 0,  0, 1, 0,  0, 0, 1,  1, 0, 1,  1, 1, 1,  0, 1, 1 };
    const GLuint faces[] = { 0, 1, 2, 0, 2, 3,  4, 6, 5, 4, 7, 6,  0, 4, 5, 0, 5, 1,
                             3, 2, 6, 3, 6, 7,  0, 3, 7, 0, 7, 4,  1, 5, 6, 1, 6, 2 };
    GLuint vbo, ebo;
    glGenVertexArrays(1, &boxVAO);
    glBindVertexArray(boxVAO);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(faces), faces, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (GLvoid*)0);
    glBindVertexArray(0);

    std::map<std::pair<int, int>, int> index;
    for (gps::Model3D* model : { &cityNorth, &citySouth, &cityProps, &cityLights, &detailObjects }) {
        const std::vector<gps::BoundingBox>& bounds = meshBounds(*model);
        std::vector<int>& owner = meshTile[model];
        owner.assign(bounds.size(), -1);
        for (size_t i = 0; i < bounds.size(); i++) {
            glm::vec3 size = bounds[i].max - bounds[i].min;
            if (size.x < 0.0f || size.x > 2.0f * OCCLUSION_TILE || size.z > 2.0f * OCCLUSION_TILE) continue;
            glm::vec3 center = 0.5f * (bounds[i].min + bounds[i].max);
            std::pair<int, int> key((int)floor(center.x / OCCLUSION_TILE), (int)floor(center.z / OCCLUSION_TILE));
            auto it = index.find(key);
            if (it == index.end()) {
                it = index.emplace(key, (int)tiles.size()).first;
                tiles.push_back(OcclusionTile());
                tiles.back().box = bounds[i];
                glGenQueries(1, &tiles.back().query);
            }
            gps::BoundingBox& box = tiles[it->second].box;
            box.min = glm::min(box.min, bounds[i].min);
            box.max = glm::max(box.max, bounds[i].max);
            owner[i] = it->second;
        }
    }
}

// the answers that arrived since the last frame
static void readOcclusionResults() {
    for (OcclusionTile& t : tiles) {
        if (!t.pending) continue;
        GLuint available = 0;
        glGetQueryObjectuiv(t.query, GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available) continue;
        GLuint passed = 0;
        glGetQueryObjectuiv(t.query, GL_QUERY_RESULT, &passed);
        t.visible = passed != 0;
        t.pending = false;
    }
}

static bool tileVisible(int tile) {
    return !mainPass || !occlusionCullingEnabled || tile < 0 || tiles[tile].visible;
}

// after the camera's pass: a query for each tile in view (a tile out of view counts as visible, so it is
// drawn the moment it comes into view, until its query says otherwise)
static void testOcclusion() {
    occludedTiles = testedTiles = 0;
    glm::mat4 clip = projection * view;
    occlusionShader.useShaderProgram();
    GLint mvpLoc = gps::Shader::location(occlusionShader.shaderProgram, "mvp");
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glBindVertexArray(boxVAO);
    for (OcclusionTile& t : tiles) {
        gps::BoundingBox box{ t.box.min - glm::vec3(1.0f), t.box.max + glm::vec3(1.0f) };
        if (!boxVisible(box, clip)) { t.visible = true; continue; }
        glm::vec3 margin(nearPlane + 1.0f);
        if (glm::all(glm::greaterThan(passCamera, box.min - margin)) && glm::all(glm::lessThan(passCamera, box.max + margin))) {
            t.visible = true;   // the camera is inside: the box would be cut by the near plane
            continue;
        }
        testedTiles++;
        if (!t.visible) occludedTiles++;
        if (t.pending) continue;
        glm::mat4 mvp = clip * glm::translate(glm::mat4(1.0f), box.min) * glm::scale(glm::mat4(1.0f), box.max - box.min);
        glUniformMatrix4fv(mvpLoc, 1, GL_FALSE, glm::value_ptr(mvp));
        glBeginQuery(GL_ANY_SAMPLES_PASSED, t.query);
        glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0);
        glEndQuery(GL_ANY_SAMPLES_PASSED);
        t.pending = true;
    }
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    applyViewMode();
}

// a big model culled mesh by mesh: by distance, by the view volume, the hidden tiles, and (small detail LOD)
// the meshes so small and far that they would cover a few pixels: farther than 300 times their size
const float SMALL_DETAIL_FACTOR = 300.0f;
static std::deque<std::vector<bool>> visibilityPool;   // kept until the pass is drawn

static const std::vector<bool>* cullMeshes(gps::Model3D& model, const glm::mat4& m, float maxDistance, bool smallLod = true) {
    const std::vector<gps::BoundingBox>& bounds = meshBounds(model);
    auto owners = meshTile.find(&model);
    bool tiled = owners != meshTile.end() && m == glm::mat4(1.0f);
    glm::mat4 clip = (depthPass ? depthPassMatrix : projection * view) * m;
    visibilityPool.emplace_back(bounds.size(), false);
    std::vector<bool>& visible = visibilityPool.back();
    bool any = false;
    for (size_t i = 0; i < bounds.size(); i++) {
        glm::vec3 size = bounds[i].max - bounds[i].min;
        if (size.x < 0.0f) continue;
        float distance = boxDistance(bounds[i], m, passCamera);
        if (distance > maxDistance) continue;
        if (smallLod && smallDetailLodEnabled && distance > SMALL_DETAIL_FACTOR * glm::length(size)) continue;
        if (tiled && !tileVisible(owners->second[i])) continue;
        if (!boxVisible(bounds[i], clip)) continue;
        visible[i] = any = true;
    }
    return any ? &visible : nullptr;
}

static void queue(gps::Model3D& object, const glm::mat4& m, const glm::vec3& emissive = glm::vec3(0.0f),
                  const glm::vec3& paint = glm::vec3(1.0f)) {
    drawList.push_back({ &object, m, emissive, boxDistance(modelBox(object), m, passCamera), paint });
}

static void queueFaded(gps::Model3D& object, const glm::mat4& m, const glm::vec2& fade, const glm::vec3& paint) {
    DrawItem item{ &object, m, glm::vec3(0.0f), boxDistance(modelBox(object), m, passCamera), paint };
    item.fade = fade;
    drawList.push_back(item);
}

// a big model made of many meshes (the town, the terrain, the billboard forest)
static void queueMeshes(gps::Model3D& model, const glm::mat4& m, float maxDistance = FLT_MAX,
                        const glm::vec2& fade = glm::vec2(0.0f), const glm::vec3& emissive = glm::vec3(0.0f)) {
    DrawItem item{ &model, m, emissive, boxDistance(modelBox(model), m, passCamera), glm::vec3(1.0f) };
    item.fade = fade;
    if (meshCullingEnabled && !grassMaskPass) {
        item.meshes = cullMeshes(model, m, maxDistance, emissive == glm::vec3(0.0f));   // lit windows: points of light far away
        if (!item.meshes) return;
    }
    drawList.push_back(item);
}

// the town's details and the yard trees: culled mesh by mesh and drawn at once
static void renderDetails(gps::Model3D& model, float maxDistance, bool fadeOut = true) {
    glm::mat4 identity(1.0f);
    const std::vector<bool>* visible = cullMeshes(model, identity, maxDistance);
    if (!visible) return;
    glm::vec2 fade = fadeOut ? glm::vec2(0.8f * maxDistance, maxDistance) : glm::vec2(0.0f);
    renderObject(model, identity, myBasicShader, glm::vec3(0.0f), visible, glm::vec3(1.0f), fade);
}

// instancing: the objects that repeat (trees, cars, people, lamps, floodlights, gondolas) are drawn with one
// draw per model, emissive color and fade range, each instance's matrix and paint in a buffer; thousands of
// draws cost the CPU more than the objects cost the GPU
struct InstanceData {
    glm::mat4 model;
    glm::vec4 paint;
};
struct InstanceBatch {
    gps::Model3D* model;
    glm::vec3 emissive;
    glm::vec2 fade;
    std::vector<InstanceData> instances;
};
static std::vector<InstanceBatch> instanceBatches;
static std::map<const gps::Model3D*, GLuint> instanceBuffers;

static void queueInstance(gps::Model3D& model, const glm::mat4& m, const glm::vec3& paint = glm::vec3(1.0f),
                          const glm::vec3& emissive = glm::vec3(0.0f), const glm::vec2& fade = glm::vec2(0.0f)) {
    if (!instancingEnabled || grassMaskPass) {
        DrawItem item{ &model, m, emissive, boxDistance(modelBox(model), m, passCamera), paint };
        item.fade = fade;
        drawList.push_back(item);
        return;
    }
    const gps::BoundingBox& box = modelBox(model);
    if (smallDetailLodEnabled && boxDistance(box, m, passCamera) > SMALL_DETAIL_FACTOR * glm::length(box.max - box.min)) return;
    if (!boxVisible(box, (depthPass ? depthPassMatrix : projection * view) * m)) return;
    InstanceData data{ m, glm::vec4(paint, 1.0f) };
    for (InstanceBatch& batch : instanceBatches) {
        if (batch.model == &model && batch.emissive == emissive && batch.fade == fade) {
            batch.instances.push_back(data);
            return;
        }
    }
    instanceBatches.push_back({ &model, emissive, fade, { data } });
}

static void renderInstanceBatches() {
    if (instanceBatches.empty()) return;
    gps::Shader& shader = depthPass ? depthMapShader : myBasicShader;
    shader.useShaderProgram();
    GLuint program = shader.shaderProgram;
    glm::mat4 identity(1.0f);
    shader.setMat4("model", identity);
    if (depthPass) {
        uniform3f(program, gps::Shader::location(program, "fadeCenter"), passCamera);
    } else {
        shader.setMat3("normalMatrix", glm::mat3(glm::inverseTranspose(view)));
        uniform1i(program, gps::Shader::location(program, "windowLights"), 0);
        uniform1f(program, gps::Shader::location(program, "ditherKeep"), 1.0f);
        uniform1i(program, gps::Shader::location(program, "ditherInvert"), 0);
        uniform1i(program, gps::Shader::location(program, "surfaceMode"), 0);
        uniform1f(program, gps::Shader::location(program, "time"), frameTime);
    }
    uniform1i(program, gps::Shader::location(program, "instanced"), 1);
    std::sort(instanceBatches.begin(), instanceBatches.end(),
        [](const InstanceBatch& a, const InstanceBatch& b) { return a.model < b.model; });
    for (size_t first = 0; first < instanceBatches.size();) {
        gps::Model3D* model = instanceBatches[first].model;
        size_t last = first, total = 0;
        while (last < instanceBatches.size() && instanceBatches[last].model == model) total += instanceBatches[last++].instances.size();
        GLuint& buffer = instanceBuffers[model];
        if (!buffer) glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        // a new buffer each time (orphaning): the GPU may still be reading the previous pass's instances
        glBufferData(GL_ARRAY_BUFFER, total * sizeof(InstanceData), nullptr, GL_STREAM_DRAW);
        size_t offset = 0;
        for (size_t b = first; b < last; b++) {
            const std::vector<InstanceData>& data = instanceBatches[b].instances;
            glBufferSubData(GL_ARRAY_BUFFER, offset * sizeof(InstanceData), data.size() * sizeof(InstanceData), data.data());
            offset += data.size();
        }
        setWindSway(shader, *model, identity);
        offset = 0;
        for (size_t b = first; b < last; b++) {
            const InstanceBatch& batch = instanceBatches[b];
            model->SetInstanceBuffer(buffer, offset);
            offset += batch.instances.size();
            uniform2f(program, gps::Shader::location(program, "fadeRange"), spotShadowPass ? glm::vec2(0.0f) : batch.fade);
            if (!depthPass) uniform3f(program, gps::Shader::location(program, "emissiveColor"), batch.emissive);
            model->Draw(shader, (GLsizei)batch.instances.size());
        }
        first = last;
    }
    uniform1i(program, gps::Shader::location(program, "instanced"), 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// the vehicles: not drawn far away, their shadows only near the camera
static void queueVehicle(int type, const glm::mat4& m, const glm::vec3& paint, bool lit) {
    float distance = boxDistance(modelBox(vehicleModels[type]), m, passCamera);
    float range = (depthPass ? DETAIL_SHADOW_DISTANCE : VEHICLE_DISTANCE) * drawDistanceScale;
    if (distance > range) return;
    glm::vec2 fade(0.8f * range, range);
    queueInstance(vehicleModels[type], m, VEHICLES[type].painted ? paint : glm::vec3(1.0f), glm::vec3(0.0f), fade);
    if (!depthPass) queueInstance(vehicleLights[type], m, glm::vec3(1.0f), lit ? glm::vec3(1.0f) : glm::vec3(0.0f));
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
    if (include(false)) queueMeshes(terrain, identity);
    if (!depthPass && !reflectionPass) {
        queue(water, identity);
    }
    // the forest: 3D firs and pines near the camera, the billboards of trees.obj farther away; the billboards
    // fade in (reversed range) exactly where the 3D trees fade out, pixel for pixel
    float forestRange = (depthPass ? FOREST_SHADOW_DISTANCE : reflectionPass ? REFLECTION_TREE_DISTANCE : FOREST_DISTANCE)
                        * drawDistanceScale;
    if (grassMaskPass) queue(trees, identity);
    else if (!spotShadowPass && include(false)) queueMeshes(trees, identity, FLT_MAX, glm::vec2(forestRange, 0.8f * forestRange));
    if (!include(shadowTreesDynamic)) return;
    float treeRange = (depthPass ? TREE_SHADOW_DISTANCE : TREE_DISTANCE) * drawDistanceScale;
    if (!grassMaskPass) renderDetails(yardTrees, reflectionPass ? REFLECTION_TREE_DISTANCE : treeRange, !reflectionPass);
    for (const NearTree& tree : nearTrees) {
        float range = tree.forest ? forestRange : treeRange;
        float distance = glm::distance(passCamera, glm::vec3(tree.model[3]));
        if (distance > range) continue;
        queueInstance(treeModels[tree.species], tree.model, glm::vec3(1.0f), glm::vec3(0.0f), glm::vec2(0.8f * range, range));
    }
}

// the landmarks, their lit windows at night and the flags
static void queueLandmarks() {
    glm::mat4 identity(1.0f);
    if (include(false)) {
        queue(satuMare, satuMareMatrix());
        queue(genex, genexMatrix());
        if (windowsLit) {
            queue(genexLights, genexMatrix(), glm::vec3(1.0f));
            queue(romanitaLights, placed(romanitaPlace), glm::vec3(1.0f));
            queue(satuMareLights, satuMareMatrix(), glm::vec3(1.0f));
            queueMeshes(cityLights, identity, FLT_MAX, glm::vec2(0.0f), glm::vec3(1.0f));
        }
        queue(panorama, panoramaMatrix());
        queueLod(motherland, motherlandLod, placed(motherlandPlace));
        queue(romanita, placed(romanitaPlace));
        queueLod(powerPlant, powerPlantLod, placed(powerPlantPlace));
        queueLod(duga, dugaLod, placed(dugaPlace));
        queueLod(pripyatBlocks, pripyatBlocksLod, placed(pripyatPlace));
        queue(ferrisSupport, placed(ferrisPlace));
        for (const Flag& f : flags) {
            if (f.pole) queue(flagpole, flagpoleMatrix(f));
        }
    }
    if (include(true)) {
        queue(genexRestaurant, restaurantMatrix());   // turns
        queue(telefoane, telefoaneMatrix());          // can be moved with the arrow keys
        if (windowsLit) queue(telefoaneLights, telefoaneMatrix(), glm::vec3(1.0f));
        for (const Flag& f : flags) queue(flagModels[f.kind], flagMatrix(f));
    }
}

// the town: blocks, props, parked cars, the ferris wheel, street lamps, floodlights
static void queueTown() {
    glm::mat4 identity(1.0f);
    glm::vec3 bulbGlow = nightMode ? LAMP_GLOW : glm::vec3(0.0f);
    if (include(false)) {
        queueMeshes(cityNorth, identity);
        queueMeshes(citySouth, identity);
        queueMeshes(cityProps, identity);
        for (const CityProp& prop : cityProps_) {
            if (prop.car < 0) {
                if (lampShadowPass) continue;   // a lamp's own post would hide its light
                queueInstance(lampPost, prop.model);
                glm::vec3 light(prop.model * glm::vec4(0.0f, LAMP_LIGHT_HEIGHT, 0.0f, 1.0f));
                queueInstance(lampBulb, prop.model, glm::vec3(1.0f), bulbGlow * lampLevel(light));
            } else {
                queueVehicle(prop.car, prop.model, prop.paint, false);
            }
        }
        for (const glm::vec3& base : LAMP_POSITIONS) {
            glm::mat4 lampModel = glm::translate(identity, base);
            if (lampShadowPass) continue;
            queueInstance(lampPost, lampModel);
            queueInstance(lampBulb, lampModel, glm::vec3(1.0f), bulbGlow);
        }
        // the traffic lights: the pole, then the three lamps; the one that is on glows
        const glm::vec3 LAMP_COLORS[3] = { glm::vec3(1.0f, 0.08f, 0.05f), glm::vec3(1.0f, 0.55f, 0.05f), glm::vec3(0.1f, 1.0f, 0.45f) };
        const float LAMP_HEIGHTS[3] = { 3.17f, 2.9f, 2.63f };
        float maxDistance = DETAIL_DISTANCE * drawDistanceScale;
        for (const TrafficSignal& signal : trafficSignals) {
            if (glm::distance(passCamera, glm::vec3(signal.model[3])) > maxDistance) continue;
            queueInstance(trafficLight, signal.model);
            if (depthPass) continue;
            int on = signalState(signal) == SIGNAL_RED ? 0 : signalState(signal) == SIGNAL_AMBER ? 1 : 2;
            for (int k = 0; k < 3; k++) {
                glm::mat4 lamp = glm::translate(signal.model, glm::vec3(0.405f, LAMP_HEIGHTS[k], 0.0f));
                bool lit = k == on && trafficEnabled;
                queueInstance(trafficLamp, lamp, lit ? LAMP_COLORS[k] : 0.15f * LAMP_COLORS[k],
                              lit ? 1.5f * LAMP_COLORS[k] : glm::vec3(0.0f));
            }
        }
        glm::vec3 lensGlow = floodlightsOn ? LAMP_GLOW : glm::vec3(0.0f);
        for (const SpotLight& spot : SPOT_LIGHTS) {
            if (spotShadowPass) break;
            queueInstance(floodlight, glm::translate(identity, spot.position));
            queueInstance(floodlightLens, glm::translate(identity, spot.position), glm::vec3(1.0f), lensGlow);
        }
    }
    if (include(true)) {
        queue(ferrisWheel, ferrisWheelMatrix());
        for (int i = 0; i < FERRIS_GONDOLAS; i++) queueInstance(ferrisGondola, ferrisGondolaMatrix(i));
    }
}

// the moving cars and the trolleybus wires
static void queueTraffic() {
    if (trafficEnabled && include(true)) {
        for (const Car& car : cars) {
            if (car.out) continue;
            glm::mat4 carModel = carMatrix(car);
            queueVehicle(car.model, carModel, car.paint, nightMode);
            if (car.model == TROLLEYBUS) queue(trolleyPoles, carModel);
        }
    }
    if (include(false)) queueMeshes(trolleyWires, glm::mat4(1.0f));
}

// the pedestrians: in parts, only near the camera
static void queuePedestrians() {
    if (!pedestriansEnabled || !include(true)) return;
    float range = (depthPass ? PEDESTRIAN_SHADOW_DISTANCE : PEDESTRIAN_DISTANCE) * drawDistanceScale;
    for (const Pedestrian& p : pedestrians) {
        if (p.out) continue;
        const Walk& w = walks[p.walk];
        if (glm::distance(passCamera, w.points[0]) > range + w.length + 30.0f) continue;   // + a crossing
        PedestrianPose pose = pedestrianPose(p);
        if (glm::distance(passCamera, glm::vec3(pose.body[3])) > range) continue;
        glm::vec2 fade(0.75f * range, range);
        queueInstance(pedestrianBodies[p.kind], pose.body, p.coat, glm::vec3(0.0f), fade);
        for (int k = 0; k < 2; k++) {
            queueInstance(pedestrianThigh, pose.thighs[k], p.trousers, glm::vec3(0.0f), fade);
            queueInstance(pedestrianShin, pose.shins[k], p.trousers, glm::vec3(0.0f), fade);
            queueInstance(pedestrianArm, pose.arms[k], p.coat, glm::vec3(0.0f), fade);
        }
    }
}

// all the objects of the scene, for every pass (shadow maps, reflection, the camera)
void renderSceneObjects() {
    drawList.clear();
    instanceBatches.clear();
    visibilityPool.clear();
    passCamera = passCameraOverride ? passCameraPosition : cameraPosition();
    mainPass = !depthPass && !reflectionPass && !grassMaskPass;
    if (mainPass) readOcclusionResults();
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
        renderObject(*item.object, item.model, myBasicShader, item.emissive, item.meshes, item.paint, item.fade,
                     item.dither, item.invert);
    }
    renderInstanceBatches();

    if (include(false)) {
        float range = grassMaskPass ? FLT_MAX
                    : depthPass ? DETAIL_SHADOW_DISTANCE * drawDistanceScale
                    : reflectionPass ? REFLECTION_DETAIL_DISTANCE : DETAIL_DISTANCE * drawDistanceScale;
        renderDetails(detailObjects, range, !grassMaskPass && !reflectionPass);
        if (!depthPass && !reflectionPass) {
            renderDetails(detailDecals, DECAL_DISTANCE * drawDistanceScale);
        }
    }
    if (mainPass && occlusionCullingEnabled) testOcclusion();
}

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

// headlights and taillights at night: the cars nearest the camera get real lights (MAX_CAR_LIGHTS in lighting.glsl)
const int MAX_CAR_LIGHTS = 12;
const float CAR_LIGHT_DISTANCE = 180.0f;   // meters: farther cars only glow (their emissive lights)

static void updateFireworkLights() {
    glm::vec3 positions[MAX_FIREWORK_LIGHTS], colors[MAX_FIREWORK_LIGHTS];
    int n = fireworkLights(positions, colors);
    myBasicShader.useShaderProgram();
    myBasicShader.setInt("numFireworkLights", n);
    if (n > 0) {
        myBasicShader.setVec3s("fireworkLightPos", n, positions);
        myBasicShader.setVec3s("fireworkLightColor", n, colors);
    }
}

std::vector<glm::vec3> carHeadPositions, carHeadDirections;

static void updateCarLights() {
    myBasicShader.useShaderProgram();
    carHeadPositions.clear();
    carHeadDirections.clear();
    if (!nightMode || !trafficEnabled) {
        myBasicShader.setInt("numCarLights", 0);
        return;
    }
    glm::vec3 camera = cameraPosition();
    std::vector<std::pair<float, const Car*>> nearest;
    for (const Car& car : cars) {
        if (car.out) continue;
        float d = glm::distance(camera, glm::vec3(carMatrix(car)[3]));
        if (d < CAR_LIGHT_DISTANCE) nearest.push_back({ d, &car });
    }
    std::sort(nearest.begin(), nearest.end(),
        [](const std::pair<float, const Car*>& a, const std::pair<float, const Car*>& b) { return a.first < b.first; });
    if (nearest.size() > (size_t)MAX_CAR_LIGHTS) nearest.resize(MAX_CAR_LIGHTS);
    std::vector<glm::vec3> headPos, headDir, tailPos;
    for (const auto& n : nearest) {
        glm::mat4 m = carMatrix(*n.second);
        const gps::BoundingBox& box = modelBox(vehicleModels[n.second->model]);
        float height = glm::clamp(0.35f * box.max.y, 0.6f, 1.2f);
        headPos.push_back(glm::vec3(m * glm::vec4(box.max.x + 0.2f, height, 0.0f, 1.0f)));
        headDir.push_back(glm::normalize(glm::vec3(m * glm::vec4(1.0f, -0.12f, 0.0f, 0.0f))));   // dipped beams
        tailPos.push_back(glm::vec3(m * glm::vec4(box.min.x - 0.15f, height + 0.1f, 0.0f, 1.0f)));
    }
    carHeadPositions = headPos;
    carHeadDirections = headDir;
    myBasicShader.setInt("numCarLights", (int)nearest.size());
    if (!nearest.empty()) {
        myBasicShader.setVec3s("carHeadPos", (int)headPos.size(), &headPos[0]);
        myBasicShader.setVec3s("carHeadDir", (int)headDir.size(), &headDir[0]);
        myBasicShader.setVec3s("carTailPos", (int)tailPos.size(), &tailPos[0]);
    }
}

// the minimap (Tab): the whole world seen from above at noon, drawn once at the start into a texture
GLuint minimapTexture = 0;
static GLuint minimapFBO = 0, minimapDepthRBO = 0;
const int MINIMAP_SIZE = 1024;

void renderMinimap() {
    if (!minimapFBO) {
        createTarget(minimapFBO, minimapTexture, MINIMAP_SIZE, MINIMAP_SIZE, GL_RGBA8);
        attachDepthBuffer(minimapFBO, minimapDepthRBO, MINIMAP_SIZE, MINIMAP_SIZE);
    }
    glm::mat4 savedView = view, savedProjection = projection;
    float savedHour = timeOfDay;
    timeOfDay = 12.0f;
    updateDayCycle();   // the sun at noon
    view = glm::lookAt(glm::vec3(0.0f, 2000.0f, 0.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f));   // north up
    projection = glm::ortho(-WORLD_HALF_SIZE, WORLD_HALF_SIZE, -WORLD_HALF_SIZE, WORLD_HALF_SIZE, 100.0f, 2600.0f);
    bindShadowMaps();   // the samplers on their units (two kinds of sampler on one unit: nothing is drawn)
    myBasicShader.useShaderProgram();
    myBasicShader.setMat4("view", view);
    myBasicShader.setMat4("projection", projection);
    myBasicShader.setInt("shadowsEnabled", 0);
    myBasicShader.setInt("numSpotShadows", 0);
    myBasicShader.setFloat("fogDensity", 0.0f);
    myBasicShader.setFloat("groundFogDensity", 0.0f);
    myBasicShader.setInt("reflectionsEnabled", 0);
    myBasicShader.setInt("ssrEnabled", 0);
    myBasicShader.setInt("contactShadowsEnabled", 0);
    myBasicShader.setInt("minimapOutput", 1);   // tone mapped and gamma encoded: ImGui shows it as it is
    passCameraOverride = true;
    passCameraPosition = glm::vec3(0.0f);
    bool occlusion = occlusionCullingEnabled, lod = smallDetailLodEnabled;
    occlusionCullingEnabled = smallDetailLodEnabled = false;
    glBindFramebuffer(GL_FRAMEBUFFER, minimapFBO);
    glViewport(0, 0, MINIMAP_SIZE, MINIMAP_SIZE);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glClearColor(0.25f, 0.3f, 0.25f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    bindSkyTexture();
    renderSceneObjects();
    glEnable(GL_FRAMEBUFFER_SRGB);
    occlusionCullingEnabled = occlusion;
    smallDetailLodEnabled = lod;
    passCameraOverride = false;
    myBasicShader.useShaderProgram();
    myBasicShader.setInt("minimapOutput", 0);
    view = savedView;
    projection = savedProjection;
    myBasicShader.setMat4("view", view);
    myBasicShader.setMat4("projection", projection);
    timeOfDay = savedHour;
    updateDayCycle();
    applyFog();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

// this frame's picture, for the next frame's screen-space reflections
static void keepHistory() {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, resolveFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, historyColorFBO);
    glBlitFramebuffer(0, 0, sceneWidth, sceneHeight, 0, 0, glm::max(sceneWidth / 2, 1), glm::max(sceneHeight / 2, 1),
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, historyDepthFBO);
    glBlitFramebuffer(0, 0, sceneWidth, sceneHeight, 0, 0, sceneWidth, sceneHeight, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    historyViewProj = projection * view;
    historyNear = nearPlane;
    historyValid = true;
}

// one frame: shadow maps -> water reflection -> scene (MSAA) -> resolve -> post-processing -> screen
void renderFrame() {
    frameTime = (float)glfwGetTime();
    updateAtmosphere();
    applySeason();
    updateNearPlane();
    updateCarLights();
    updateFireworkLights();
    gpuMark(PASS_SHADOWS);
    renderShadowMap();
    renderSpotShadowMaps();
    renderLampShadowMaps();
    renderShadowPreview();
    gpuMark(PASS_REFLECTION);
    renderReflection();
    bindReflection();
    gpuMark(PASS_SCENE);
    // TAA: the scene through a projection moved by a fraction of a pixel, different each frame
    glm::mat4 steadyProjection = projection;
    glm::vec2 jitter = taaJitter();
    projection[2][0] += jitter.x * 2.0f / sceneWidth;
    projection[2][1] += jitter.y * 2.0f / sceneHeight;
    myBasicShader.useShaderProgram();
    myBasicShader.setMat4("projection", projection);
    glBindFramebuffer(GL_FRAMEBUFFER, msaaFBO);
    renderScene();
    gpuMark(PASS_GRASS);
    renderGrass();
    gpuMark(PASS_SKY_EFFECTS);
    renderSkybox();
    renderBirds();
    renderSmoke();
    renderRain();
    renderFireworks();
    renderLeaves();
    gpuMark(PASS_RESOLVE);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFBO);
    glBlitFramebuffer(0, 0, sceneWidth, sceneHeight, 0, 0, sceneWidth, sceneHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);   // resolve: average the samples of each pixel
    glBlitFramebuffer(0, 0, sceneWidth, sceneHeight, 0, 0, sceneWidth, sceneHeight, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    projection = steadyProjection;
    myBasicShader.useShaderProgram();
    myBasicShader.setMat4("projection", projection);
    if (ssrEnabled || contactShadowsEnabled) keepHistory();   // SSR and contact shadows read it next frame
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
    myBasicShader.setInt("ssrEnabled", 0);   // the previous frame is the camera's view, not the mirrored one
    myBasicShader.setInt("contactShadowsEnabled", 0);
    myBasicShader.setMat4("view", view);
    myBasicShader.setVec4("clipPlane", glm::vec4(0.0f, 1.0f, 0.0f, -(WATER_LEVEL - 0.05f)));
    glEnable(GL_CLIP_DISTANCE0);
    glFrontFace(GL_CW);   // a mirror flips the winding of the triangles

    glBindFramebuffer(GL_FRAMEBUFFER, reflectionFBO);
    glViewport(0, 0, reflectionWidth, reflectionHeight);
    reflectionPass = true;
    renderScene();
    renderSkybox();
    renderFireworks();   // in the lake too
    reflectionPass = false;

    glFrontFace(GL_CCW);
    glDisable(GL_CLIP_DISTANCE0);
    view = cameraView;
    myBasicShader.useShaderProgram();
    myBasicShader.setMat4("view", view);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

bool postProcessActive();   // PostProcess.cpp

void bindReflection() {
    myBasicShader.useShaderProgram();
    myBasicShader.setInt("reflectionsEnabled", reflectionsEnabled);
    myBasicShader.setVec2("screenSize", glm::vec2((float)sceneWidth, (float)sceneHeight));
    glActiveTexture(GL_TEXTURE0 + REFLECTION_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, reflectionTexture);
    myBasicShader.setInt("reflectionTexture", REFLECTION_TEXTURE_UNIT);
    bool ssr = ssrEnabled && historyValid;
    bool contact = contactShadowsEnabled && historyValid && postProcessActive();
    myBasicShader.setInt("ssrEnabled", ssr);
    myBasicShader.setInt("contactShadowsEnabled", contact);
    myBasicShader.setInt("parallaxEnabled", parallaxEnabled);
    myBasicShader.setInt("specularAAEnabled", specularAAEnabled);
    myBasicShader.setInt("translucencyEnabled", translucencyEnabled);
    myBasicShader.setInt("triplanarEnabled", triplanarEnabled);
    myBasicShader.setInt("windowRain", windowRainEnabled);
    myBasicShader.setInt("causticsEnabled", causticsEnabled);
    myBasicShader.setInt("debugView", debugView);
    if (ssr || contact) {
        glActiveTexture(GL_TEXTURE0 + HISTORY_COLOR_TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, historyColorTexture);
        glActiveTexture(GL_TEXTURE0 + HISTORY_DEPTH_TEXTURE_UNIT);
        glBindTexture(GL_TEXTURE_2D, historyDepthTexture);
        myBasicShader.setInt("prevColor", HISTORY_COLOR_TEXTURE_UNIT);
        myBasicShader.setInt("prevDepth", HISTORY_DEPTH_TEXTURE_UNIT);
        myBasicShader.setMat4("prevViewProj", historyViewProj);
        myBasicShader.setFloat("prevNear", historyNear);
        myBasicShader.setFloat("prevFar", FAR_PLANE);
    }
    glActiveTexture(GL_TEXTURE0);
}
