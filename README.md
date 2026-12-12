# Graphics Processing scene

A brutalist / Soviet-era city and landscape rendered in real time with OpenGL 4.1 and C++: the Administrative Palace of Satu Mare, Genex, Hotel Panorama, Palatul Telefoanelor, Romanița, Motherland Calls, Pripyat and its power plant, with a day/night cycle, weather, traffic, pedestrians and automatic camera tours. Course project for Graphics Processing, Technical University of Cluj-Napoca.

![The Administrative Palace by day](docs/screenshots/palace_day.jpg)

| | |
| --- | --- |
| ![Genex in the evening](docs/screenshots/genex_evening.jpg) | ![The palace at night, floodlights in the fog](docs/screenshots/palace_night.jpg) |
| ![Romanița and Motherland Calls](docs/screenshots/romanita_day.jpg) | |

## Features

- **Lighting:** Blinn-Phong with directional (sun / moon), point (street lamps) and spot lights (floodlights), emissive windows and lamps, normal maps, Fresnel reflections on glass, water and wet ground
- **Shadows:** cascaded shadow maps (3 cascades) for the sun / moon, perspective shadow maps for the floodlights, PCF
- **Sky and time:** cubemap skybox blended between day and night, a sun that moves with the hour, windows that light up group by group in the evening
- **Weather:** rain and snow as GPU particles, wet surfaces and puddles, snow cover, lightning, wind that moves trees, grass, flags, smoke and rain; volumetric clouds (ray marched) that drift with the wind and cast their shadows on the town; three fog modes
- **Post-processing (HDR):** SSAO, god rays, volumetric light in the fog, bloom, auto exposure, ACES tone mapping, MSAA, a "Russian winter" color grade
- **Scene:** instanced grass, flowers and birds (boids), traffic on a lane graph, trolleybuses, walking pedestrians, hierarchical animations (Ferris wheel, revolving restaurant)
- **Performance:** frustum culling per mesh, occlusion culling with hardware queries (the town in 60 m tiles), a static shadow cache (sun cascades and floodlights), instancing for trees, cars, people and lamps, small-detail culling, level of detail with dithered crossfade, near-to-far sorting, quality presets; each can be switched off in the panel and measured in the built-in GPU profiler
- **Camera:** first-person camera with collisions, a Catmull-Rom flight tour and a landmarks tour
- **UI:** an ImGui panel with every setting

## Controls

| Key | Action |
| --- | --- |
| W A S D + mouse | move and look around (Shift: faster) |
| M | show / hide the cursor (to use the panel) |
| H | show / hide the panel |
| 1 / 2 / 3 | solid / wireframe / points |
| 4 | flat / smooth shading |
| N, L | day / night, pause the cycle |
| F, P, K | fog, rain, snow |
| T, Y | flight tour, landmark tour |
| G | quality preset (Low / Medium / High) |
| O, B | shadows, antialiasing |
| C, V | collisions, traffic |
| Arrows, Q / E, Z / X, R | move, rotate, scale, reset Palatul Telefoanelor |
| F2 | screenshot, saved in `screenshots/` |
| F11, Esc | fullscreen, quit |

Settings and the camera position are saved in `settings.ini` next to the exe when the program closes, and restored at the next start; delete the file to go back to the defaults.

## Building

Visual Studio 2022 (toolset v143), configuration **Release x64**.

The project links GLFW and GLEW statically and uses GLM. `Proiect.vcxproj` points to the course's `OpenGL_dev_libs` folder with an absolute path: change **C/C++ → Additional Include Directories** and **Linker → Additional Library Directories** to where those libraries are on your machine.

ImGui, miniaudio, stb_image and tinyobjloader are included in the repository.

## Running

Keep the `models/`, `shaders/` and `sounds/` folders next to `Proiect.exe`: the program loads them by relative paths. The music of the tours (`sounds/kletka.mp3`) is not in the repository; without it the tours run silent.

A ready-to-run Windows build is attached to the [releases](../../releases).

## Project structure

| Module | What it does |
| --- | --- |
| `main.cpp` | creates the window, initializes the modules, runs the frame loop |
| `App` | shared state: window, camera, matrices, frame time, main shader; framebuffer helpers |
| `Scene` | the models, where they stand, the moving landmarks, the town's props and trees |
| `Traffic` | cars, trolleybuses, pedestrians |
| `Lighting` | time of day, lights, fog, skybox, shadow maps |
| `Weather` | rain, snow, wind, lightning |
| `Grass`, `Smoke`, `Birds`, `Sound` | grass and flowers, power plant smoke, flocks, ambient sound |
| `Renderer` | view modes, culling, level of detail, the draw list, the passes, water reflections |
| `PostProcess` | SSAO, god rays, volumetric light, bloom, exposure, tone mapping |
| `Controls`, `Collision`, `Tour`, `UI` | keyboard and mouse, collisions, camera tours, control panel |
| `shaders/` | GLSL 4.1; `basic/` and `common/` are included with `#include` (expanded by `Shader.cpp`) |
| `tools/` | Python scripts that generate the town, the roads, the details and the textures offline |

## Credits

The third-party models and textures are listed, with their licenses, in the `CREDITS.txt` files in `models/`. The folders without one hold models generated by the scripts in `tools/`.
