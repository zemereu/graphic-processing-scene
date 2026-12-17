#include "Fireworks.hpp"
#include "Lighting.hpp"
#include "Collision.hpp"
#include "Renderer.hpp"

#include <random>
#include <algorithm>

bool fireworksEnabled = true;
gps::Shader fireworksShader;
std::vector<glm::vec3> fireworkBursts;

enum ParticleKind { ROCKET, EMBER, STAR, WILLOW, CRACKLE };
enum BurstShape { PEONY, RING, WILLOW_BURST, CRACKLE_BURST, TWO_COLOR, BURST_SHAPES };

struct FireworkParticle {
    glm::vec3 position, velocity;
    glm::vec3 color;       // HDR: brighter than white glows through the bloom
    float life, maxLife;
    float size;            // meters
    float drag;            // per second
    int kind;
    float fuse;            // rockets: seconds until the burst
    int shape;
    glm::vec3 burstColor, secondColor;
};

struct FireworkLight {
    glm::vec3 position, color;
    float age;
};

static std::vector<FireworkParticle> particles;
static std::vector<FireworkLight> lights;
static std::mt19937 rng(2024);
static float nextLaunch = 1.0f;
static GLuint fireworksVAO = 0, fireworksVBO = 0;

const float GRAVITY = 9.81f;
const float LIGHT_TIME = 1.4f;   // seconds a burst lights the town

static float random(float a, float b) {
    return std::uniform_real_distribution<float>(a, b)(rng);
}

// bright, saturated colors (linear, times the brightness the bloom turns into a glow)
static glm::vec3 randomColor() {
    static const glm::vec3 palette[] = {
        { 1.0f, 0.12f, 0.08f }, { 0.15f, 1.0f, 0.25f }, { 0.25f, 0.45f, 1.0f }, { 1.0f, 0.75f, 0.25f },
        { 0.85f, 0.3f, 1.0f }, { 1.0f, 1.0f, 1.0f }, { 0.2f, 0.95f, 1.0f }, { 1.0f, 0.4f, 0.65f } };
    return palette[rng() % (sizeof(palette) / sizeof(palette[0]))];
}

void initFireworks() {
    fireworksShader.loadShader("shaders/fireworks.vert", "shaders/fireworks.frag");
    glGenVertexArrays(1, &fireworksVAO);
    glGenBuffers(1, &fireworksVBO);
    glBindVertexArray(fireworksVAO);
    glBindBuffer(GL_ARRAY_BUFFER, fireworksVBO);
    glBufferData(GL_ARRAY_BUFFER, MAX_FIREWORK_PARTICLES * 7 * sizeof(float), nullptr, GL_STREAM_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);                     // position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(3 * sizeof(float)));   // color, size
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);
    particles.reserve(MAX_FIREWORK_PARTICLES);
}

static void spawn(const FireworkParticle& p) {
    if ((int)particles.size() < MAX_FIREWORK_PARTICLES) particles.push_back(p);
}

static void launchRocket(const glm::vec3& from) {
    FireworkParticle r{};
    r.position = from;
    r.velocity = glm::vec3(random(-3.0f, 3.0f), random(46.0f, 56.0f), random(-3.0f, 3.0f));
    r.color = glm::vec3(1.0f, 0.65f, 0.3f) * 6.0f;
    r.life = r.maxLife = 10.0f;
    r.size = 0.5f;
    r.drag = 0.05f;
    r.kind = ROCKET;
    r.fuse = random(2.1f, 2.9f);
    r.shape = (int)(rng() % BURST_SHAPES);
    r.burstColor = randomColor();
    r.secondColor = randomColor();
    spawn(r);
}

// a random direction on the unit sphere
static glm::vec3 randomDirection() {
    float z = random(-1.0f, 1.0f), a = random(0.0f, glm::two_pi<float>());
    float r = sqrt(glm::max(1.0f - z * z, 0.0f));
    return glm::vec3(r * cos(a), z, r * sin(a));
}

static void burst(const FireworkParticle& rocket) {
    glm::vec3 at = rocket.position;
    fireworkBursts.push_back(at);
    glm::vec3 lightColor = rocket.burstColor;
    int count = 0;
    switch (rocket.shape) {
    case PEONY:
    case TWO_COLOR: {
        count = 170;
        float speed = random(19.0f, 25.0f);
        for (int i = 0; i < count; i++) {
            FireworkParticle s{};
            glm::vec3 d = randomDirection();
            s.position = at;
            s.velocity = rocket.velocity * 0.3f + d * speed * random(0.85f, 1.05f);
            bool second = rocket.shape == TWO_COLOR && d.y > 0.0f;
            s.color = (second ? rocket.secondColor : rocket.burstColor) * 9.0f;
            s.life = s.maxLife = random(1.6f, 2.4f);
            s.size = 0.75f;
            s.drag = 1.1f;
            s.kind = STAR;
            spawn(s);
        }
        if (rocket.shape == TWO_COLOR) lightColor = 0.5f * (rocket.burstColor + rocket.secondColor);
        break;
    }
    case RING: {
        count = 90;
        glm::vec3 axis = glm::normalize(glm::vec3(random(-0.6f, 0.6f), 1.0f, random(-0.6f, 0.6f)));
        glm::vec3 u = glm::normalize(glm::cross(axis, glm::vec3(1.0f, 0.0f, 0.0f)));
        glm::vec3 v = glm::cross(axis, u);
        float speed = random(20.0f, 26.0f);
        for (int i = 0; i < count; i++) {
            float a = glm::two_pi<float>() * i / count;
            FireworkParticle s{};
            s.position = at;
            s.velocity = (u * (float)cos(a) + v * (float)sin(a)) * speed + randomDirection() * 0.8f;
            s.color = rocket.burstColor * 10.0f;
            s.life = s.maxLife = random(1.8f, 2.3f);
            s.size = 0.8f;
            s.drag = 1.0f;
            s.kind = STAR;
            spawn(s);
        }
        // and a small core of white stars
        for (int i = 0; i < 30; i++) {
            FireworkParticle s{};
            s.position = at;
            s.velocity = randomDirection() * random(4.0f, 8.0f);
            s.color = glm::vec3(8.0f);
            s.life = s.maxLife = random(0.8f, 1.3f);
            s.size = 0.6f;
            s.drag = 1.5f;
            s.kind = STAR;
            spawn(s);
        }
        break;
    }
    case WILLOW_BURST: {   // slow golden stars that hang and fall, leaving embers
        count = 140;
        for (int i = 0; i < count; i++) {
            FireworkParticle s{};
            s.position = at;
            s.velocity = randomDirection() * random(13.0f, 18.0f);
            s.color = glm::vec3(1.0f, 0.62f, 0.22f) * 7.0f;
            s.life = s.maxLife = random(3.2f, 4.2f);
            s.size = 0.6f;
            s.drag = 1.8f;
            s.kind = WILLOW;
            spawn(s);
        }
        lightColor = glm::vec3(1.0f, 0.62f, 0.22f);
        break;
    }
    case CRACKLE_BURST: {   // white stars that twinkle on and off
        count = 200;
        for (int i = 0; i < count; i++) {
            FireworkParticle s{};
            s.position = at;
            s.velocity = randomDirection() * random(8.0f, 22.0f);
            s.color = glm::vec3(1.0f, 0.95f, 0.85f) * 9.0f;
            s.life = s.maxLife = random(1.4f, 2.2f);
            s.size = 0.55f;
            s.drag = 1.3f;
            s.kind = CRACKLE;
            s.fuse = random(0.0f, 100.0f);   // the twinkle's phase
            spawn(s);
        }
        lightColor = glm::vec3(1.0f, 0.95f, 0.85f);
        break;
    }
    }
    lights.push_back({ at, lightColor, 0.0f });
}

void updateFireworks() {
    fireworkBursts.clear();
    float dt = glm::min(deltaTime, 0.1f);
    bool night = dayFactor < 0.35f;
    if (fireworksEnabled && night) {
        nextLaunch -= dt;
        if (nextLaunch <= 0.0f) {
            int salvo = random(0.0f, 1.0f) < 0.25f ? 3 + (int)(rng() % 3) : 1;
            glm::vec2 center(FIREWORKS_SITE.x + random(-0.5f, 0.5f) * FIREWORKS_SITE_RADIUS,
                             FIREWORKS_SITE.z + random(-0.5f, 0.5f) * FIREWORKS_SITE_RADIUS);
            for (int i = 0; i < salvo; i++) {
                glm::vec2 p = center + glm::vec2(random(-8.0f, 8.0f), random(-8.0f, 8.0f));
                launchRocket(glm::vec3(p.x, groundHeight(p.x, p.y) + 0.5f, p.y));
            }
            nextLaunch = salvo > 1 ? random(2.5f, 4.0f) : random(0.7f, 2.2f);
        }
    }

    std::vector<FireworkParticle> born;
    for (FireworkParticle& p : particles) {
        p.life -= dt;
        p.velocity.y -= GRAVITY * dt;
        p.velocity *= exp(-p.drag * dt);
        p.position += p.velocity * dt;
        if (p.kind == ROCKET) {
            p.fuse -= dt;
            // the trail: embers that drop behind it and fade
            for (int k = 0; k < 2; k++) {
                FireworkParticle e{};
                e.position = p.position - p.velocity * dt * random(0.0f, 1.0f);
                e.velocity = randomDirection() * 1.5f - p.velocity * 0.05f;
                e.color = glm::vec3(1.0f, 0.55f, 0.2f) * 4.0f;
                e.life = e.maxLife = random(0.4f, 0.8f);
                e.size = 0.3f;
                e.drag = 2.0f;
                e.kind = EMBER;
                born.push_back(e);
            }
            if (p.fuse <= 0.0f || p.velocity.y < 4.0f) {
                burst(p);
                p.life = 0.0f;
            }
        } else if (p.kind == WILLOW && rng() % 6 == 0) {   // willows leave a golden trail as they fall
            FireworkParticle e{};
            e.position = p.position;
            e.velocity = p.velocity * 0.2f;
            e.color = glm::vec3(1.0f, 0.5f, 0.15f) * 2.5f;
            e.life = e.maxLife = random(0.6f, 1.1f);
            e.size = 0.35f;
            e.drag = 2.5f;
            e.kind = EMBER;
            born.push_back(e);
        }
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(),
                                   [](const FireworkParticle& p) { return p.life <= 0.0f; }), particles.end());
    for (const FireworkParticle& e : born) spawn(e);

    for (FireworkLight& l : lights) l.age += dt;
    lights.erase(std::remove_if(lights.begin(), lights.end(),
                                [](const FireworkLight& l) { return l.age > LIGHT_TIME; }), lights.end());
}

int fireworkLights(glm::vec3* positions, glm::vec3* colors) {
    std::vector<std::pair<float, int>> order;
    for (int i = 0; i < (int)lights.size(); i++) {
        float t = 1.0f - lights[i].age / LIGHT_TIME;
        order.push_back({ t * t, i });
    }
    std::sort(order.begin(), order.end(), [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first; });
    int n = glm::min((int)order.size(), MAX_FIREWORK_LIGHTS);
    for (int k = 0; k < n; k++) {
        const FireworkLight& l = lights[order[k].second];
        float flash = order[k].first;   // fades fast after the burst
        positions[k] = l.position;
        colors[k] = l.color * flash * 3000.0f;   // falls off with the square of the distance: the ground is 100 m below
    }
    return n;
}

void renderFireworks() {
    if (particles.empty()) return;
    std::vector<float> data;
    data.reserve(particles.size() * 7);
    float now = (float)glfwGetTime();
    for (const FireworkParticle& p : particles) {
        float t = glm::clamp(p.life / p.maxLife, 0.0f, 1.0f);
        float brightness = p.kind == ROCKET ? 1.0f : pow(t, 1.5f);
        if (p.kind == STAR && t > 0.92f) brightness *= 1.6f;   // the first moment of a burst: a flash
        if (p.kind == CRACKLE) brightness *= (sin(now * 40.0f + p.fuse) > 0.2f ? 1.6f : 0.05f);
        glm::vec3 c = p.color * brightness;
        data.insert(data.end(), { p.position.x, p.position.y, p.position.z, c.r, c.g, c.b, p.size });
    }
    fireworksShader.useShaderProgram();
    fireworksShader.setMat4("view", view);
    fireworksShader.setMat4("projection", projection);
    fireworksShader.setFloat("pixelsPerMeter", (float)sceneHeight / (2.0f * tan(glm::radians(FIELD_OF_VIEW) * 0.5f)));
    glBindVertexArray(fireworksVAO);
    glBindBuffer(GL_ARRAY_BUFFER, fireworksVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, data.size() * sizeof(float), data.data());
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);   // light adds up
    glDepthMask(GL_FALSE);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glDrawArrays(GL_POINTS, 0, (GLsizei)particles.size());
    glDisable(GL_PROGRAM_POINT_SIZE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}
