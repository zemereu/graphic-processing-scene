#include "Profiler.hpp"
#include "App.hpp"

const char* GPU_PASS_NAMES[GPU_PASS_COUNT] = {
    "Shadow maps", "Water reflection", "Scene", "Grass", "Sky, birds, smoke, rain", "MSAA resolve",
    "SSAO", "SSGI", "God rays", "Light beams", "Bloom", "Auto exposure", "TAA", "Motion blur", "Tone mapping", "UI"
};

bool profilerEnabled = false;
float gpuPassMs[GPU_PASS_COUNT] = {};
float gpuFrameMs = 0.0f, cpuFrameMs = 0.0f;
int drawCallsLastFrame = 0;

// the results of a query arrive a few frames later: one set of queries per frame in flight,
// read back once the GPU has finished that frame, so the CPU never waits for it
const int FRAMES_IN_FLIGHT = 4;
const int MAX_MARKS = GPU_PASS_COUNT + 1;
const float SMOOTHING = 0.1f;   // weight of the newest frame in the averages

struct FrameQueries {
    GLuint queries[MAX_MARKS] = {};
    int pass[MAX_MARKS] = {};   // the pass that starts at each timestamp; the last one only ends the frame
    int count = 0;
};
static FrameQueries frames[FRAMES_IN_FLIGHT];
static int currentFrame = 0;
static bool queriesCreated = false;
static double cpuStart = 0.0;

static void readFrame(FrameQueries& f) {
    if (f.count < 2) return;
    GLuint available = 0;
    glGetQueryObjectuiv(f.queries[f.count - 1], GL_QUERY_RESULT_AVAILABLE, &available);
    if (!available) return;
    float ms[GPU_PASS_COUNT] = {};
    GLuint64 previous = 0;
    for (int i = 0; i < f.count; i++) {
        GLuint64 stamp = 0;
        glGetQueryObjectui64v(f.queries[i], GL_QUERY_RESULT, &stamp);
        if (i > 0) ms[f.pass[i - 1]] += (float)((stamp - previous) / 1.0e6);
        previous = stamp;
    }
    float total = 0.0f;
    for (int p = 0; p < GPU_PASS_COUNT; p++) {
        gpuPassMs[p] += SMOOTHING * (ms[p] - gpuPassMs[p]);
        total += ms[p];
    }
    gpuFrameMs += SMOOTHING * (total - gpuFrameMs);
    f.count = 0;
}

void profilerBeginFrame() {
    cpuStart = glfwGetTime();
    drawCallsLastFrame = gps::Mesh::drawCalls;
    gps::Mesh::drawCalls = 0;
    if (!profilerEnabled) return;
    if (!queriesCreated) {
        for (FrameQueries& f : frames) glGenQueries(MAX_MARKS, f.queries);
        queriesCreated = true;
    }
    currentFrame = (currentFrame + 1) % FRAMES_IN_FLIGHT;
    readFrame(frames[currentFrame]);   // the oldest frame, FRAMES_IN_FLIGHT - 1 frames ago
    frames[currentFrame].count = 0;
}

// a timestamp when the GPU reaches this point: the pass runs until the next mark
bool profilerPaused = false;

void gpuMark(GpuPass pass) {
    if (!profilerEnabled || !queriesCreated || profilerPaused) return;
    FrameQueries& f = frames[currentFrame];
    if (f.count >= MAX_MARKS - 1) return;
    glQueryCounter(f.queries[f.count], GL_TIMESTAMP);
    f.pass[f.count++] = pass;
}

void profilerEndFrame() {
    if (profilerEnabled && queriesCreated) {
        FrameQueries& f = frames[currentFrame];
        if (f.count > 0) {
            glQueryCounter(f.queries[f.count], GL_TIMESTAMP);
            f.count++;
        }
    }
    float cpu = (float)((glfwGetTime() - cpuStart) * 1000.0);
    cpuFrameMs += SMOOTHING * (cpu - cpuFrameMs);
}
